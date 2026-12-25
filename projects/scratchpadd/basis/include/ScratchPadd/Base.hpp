#pragma once

#include <ScratchPadd/EventTimer.hpp>
#include <ScratchPadd/MemoryStats.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <typeindex>
#include <unordered_map>

#include <ScratchPadd/Helper.hpp>
#include <ScratchPadd/Logger.hpp>
#include <ScratchPadd/Messages/Message.hpp>
#include <ScratchPadd/PaddAddress.hpp>
#include <ScratchPadd/SharedState.hpp>
#include <ScratchPadd/StackDepth.hpp>
#include <ScratchPadd/System.hpp>
#include <ScratchPadd/ThreadPriority.hpp>
#include <ScratchPadd/Threads.hpp>
#include <ScratchPadd/WorkQueue.hpp>

namespace ScratchPadd {
using namespace std::chrono_literals;

// The base of every padd: a worker with its own queue of work, run on its
// own thread (or the system's main thread), that talks to other padds only
// by sending them messages.
//
// What's public is safe to call from anywhere: reading a padd's name and
// state, and waiting for it. Everything a padd does (receiving and sending
// messages, its controls, queueing its own work) is protected, so only the
// padd's own code can call it; C++ doesn't let one padd call another's
// protected members, even through a pointer to it. Running the padd is the
// system's job, and private. The methods that change a padd's state also
// check they're on the padd's own thread (assertOnPaddThread()).
class Base : public Logger {
  template <typename... Workers> friend class SystemImplementation;
  friend struct PaddTestAccess;
  friend class PaddAddress; // (howItRuns)

public:
  Base(System *system) : system_(system) {
    // Every padd with controls answers a control request with a snapshot:
    // to the padd that asked, or (from outside any padd) to every panel.
    receive<MessageType::ControlRequest>(
        [this](const MessageType::ControlRequest &, PaddAddress from) {
          if (controlMap_.empty()) {
            return;
          }
          if (from) {
            sendTo(from, generateControlsSnapshot());
          } else {
            sendControlsSnapshot();
          }
        });
    // A change is sent straight to the padd whose control it is. The padd
    // applies it (if valid) and always replies to every panel with a
    // snapshot, so they show the value it actually holds, e.g. after
    // clamping.
    receive<MessageType::ControlChange>([this](const MessageType::ControlChange &change) {
      logger().info("{} control change: {}", name_, change.controlName);
      const auto existing = controlMap_.find(change.controlName);
      const std::optional<ControlTypeVariant> previous =
          existing == controlMap_.end() ? std::nullopt : std::optional(existing->second);
      if (updateControl(change, /*byOwner=*/false) && previous) {
        controlChanged(change.controlName, *previous);
      }
      sendControlsSnapshot();
    });
  }

  virtual ~Base() {
    // spdlog gets torn down before the destructor
    // need cout in order to know about destructors called
    logger().info("Base() Destroying: {}", name_);
  }

  // Reading a padd's state, and waiting for it: safe from any thread.

  bool isRunning() const { return on_; }

  // The name name() gave when the padd was initialized (before that,
  // "Unnamed Padd"). Doesn't call name() again, which for a padd built on
  // __CLASS_NAME__ demangles its class name each time.
  const std::string &paddName() const { return name_; }

  std::ptrdiff_t pendingWorkCount() const { return pendingWork_; }

  // How many times the work loop has drained this padd's queue. An idle padd
  // sleeps, so this only grows when work arrives (tests use it).
  std::uint64_t workLoopPasses() const { return workLoopPasses_; }

  void waitForWorkCompletion() {
    std::unique_lock<std::mutex> lk(workCompletionMutex_);
    workCompletionConditionVariable_.wait_for(lk, 3000ms, [this] {
      logger().info("waitForWorkCompletion in {}: {} jobs left", name_, pendingWork_.load());
      return pendingWork_ == 0;
    });
  }

  void waitForStop() {
    std::unique_lock<std::mutex> lk(scratchPaddMutex_);
    logger().info("Waiting For {} to Stop...", name_);
    scratchPaddConditionVariable_.wait(lk, [this] { return !on_; });
  }

  void waitForStart() {
    std::unique_lock<std::mutex> lk(scratchPaddMutex_);
    logger().info("Waiting For {} to Start...", name_);
    // (or stopped before it started)
    scratchPaddConditionVariable_.wait(lk, [this] { return on_.load() || stopRequested_; });
    logger().info("Wait completed for starting {}...", name_);
  }

protected:
  // The system this padd belongs to (to stop it, for example)
  System *system_;

  // --- Hooks a padd overrides ---

  // Every Padd needs to implement this so their name can be setup for use in
  // the system. It's read once, when the system initializes the padd; use
  // paddName() after that.
  virtual std::string name() = 0;

  // How this padd's work runs (see Runs in Threads.hpp). Read once, by
  // initialize().
  //   Runs::OnMainThread: in the thread that called System::start(),
  //     shared with the other main-thread padds. Override to return it for
  //     work that must run there, such as a window on macOS.
  //   Runs::Urgently, Steadily, WhenIdle: a thread of its own, ahead of the
  //     main thread, just behind it, or only when nothing else has work.
  //     Only exist where there are threads (SCRATCHPADD_HAS_THREADS);
  //     without them, returning one doesn't compile.
  // By default (kDefaultRuns) Steadily where there are threads, and on the
  // main thread where there aren't, so a padd that doesn't override this
  // builds everywhere.
  virtual Runs runs() { return kDefaultRuns; }

  // Overriding this to return a std::chrono::duration interval will setup
  // the padd to call the repeat() virtual method repeatedly on the interval
  // provided
  virtual std::optional<std::chrono::duration<double>> repeatInterval() { return std::nullopt; }

  // The controls this padd starts with: values a control panel (such as
  // DisplayPadd's) shows and lets the user edit. Read once, by initialize();
  // to change them while the padd runs, use setControl(), addControl() and
  // removeControl(). Return {} for none.
  virtual ScratchPadd::ControlValueMap generateControls() = 0;

  // Called on the padd's thread after a ControlChange to control `name` has
  // been applied: `previous` is its value before (its new one is
  // controlValue(name)). Override to react to edits from a control panel.
  virtual void controlChanged(const std::string &name, const ControlTypeVariant &previous) {}

  // Any setup where order of for Padds may be necessary
  // Called from primary thread used by System instance before start
  // Padd thread (if applicable)
  virtual void prepare() {}

  // Any setup where order of for Padds may be necessary
  // Called from primary thread used by System instance after stopping
  // the Padd thread (if applicable)
  virtual void cleanup() {}

  // Any setup that is necessary in the Padd thread should
  // be added by overriding this method
  virtual void starting() {}

  // Any cleanup that is necessary in the Padd thread should
  // be added by overriding this method
  virtual void finishing() {}

  // Whether every message sent to this padd is handled, however soon the
  // system stops: those still waiting when it does, and those the other padds
  // send as they finish, which are otherwise dropped. The last are handled
  // once every padd has finished, just before this one's cleanup(), on the
  // thread shutting the system down (so after this padd's own finishing(),
  // and closing the app waits for them). For a padd others trust with
  // something to keep, as StoragePadd is. Read once, by initialize().
  virtual bool finishesMessages() { return false; }

  virtual void repeat() {
    logger().info("Base::repeat() called. Padd set a repeat interval of {}ms with "
                  "no method override",
                  repeatIntervalMilliseconds());
  }

  // --- Messages ---

  // Registers `onMessage` for messages of type T, replacing any earlier
  // handler for T. It runs on this padd's thread and gets the contents as a
  // const reference (the message is shared with other padds), and if it
  // takes a second argument, the address of the padd that sent it (empty
  // for a message from outside any padd), to reply to with sendTo():
  //
  //   receive<Ping>([this](const Ping &ping) { ... });
  //   receive<Ping>([this](const Ping &ping, PaddAddress from) { sendTo(from, Pong{}); });
  //
  // Usually called from the constructor or prepare(), but a running padd can
  // call it too (typically from its own thread, e.g. in a handler or
  // repeat()). The system only queues a message for padds that handle its
  // type when it's sent, so messages sent before the handler was registered
  // never arrive.
  template <typename T, typename OnMessage> void receive(OnMessage onMessage) {
    constexpr bool kTakesSender = std::is_invocable_v<const OnMessage &, const T &, PaddAddress>;
    static_assert(kTakesSender || std::is_invocable_v<const OnMessage &, const T &>,
                  "a handler for T takes (const T &) or (const T &, PaddAddress from)");
    auto handler = std::make_shared<const Handler>(
        [onMessage = std::move(onMessage)](const MessageBase &message, PaddAddress from) {
          const T &contents = static_cast<const MessageOf<T> &>(message).value;
          if constexpr (kTakesSender) {
            onMessage(contents, from);
          } else {
            onMessage(contents);
          }
        });
    std::unique_lock lock(handlersMutex_);
    handlers_.insert_or_assign(std::type_index(typeid(T)), std::move(handler));
  }

  // Removes this padd's handler for messages of type T, so they stop being
  // sent to it. Messages of type T already queued are dropped when their turn
  // comes. Can be called while the padd runs, like receive(). Returns false
  // if there was no handler for T.
  template <typename T> bool stopReceiving() {
    std::unique_lock lock(handlersMutex_);
    return handlers_.erase(std::type_index(typeid(T))) != 0;
  }

  // Sends `message` to every other padd that handles its type.
  void send(Message message) {
    logger().debug("send({}) from {}", message->typeName(), name_);
    countSent(*message);
    system_->send(this, std::move(message));
  }

  // Sends `contents` (any copyable struct) to every other padd that handles
  // its type.
  template <typename T> void send(T contents) { send(makeMessage(std::move(contents))); }
  // Sends a T made by `make` (a function returning it) in the message
  // itself, never copied onto this thread's stack: for big contents
  // (makeMessageBy)
  template <typename T, typename Make> void sendMade(Make make) {
    send(makeMessageBy<T>(std::move(make)));
  }

  // Sends `message` to every padd that handles its type, including this one.
  void sendIncludeSender(Message message) {
    countSent(*message);
    system_->sendIncludeSender(this, std::move(message));
  }

  // Sends `contents` to every padd that handles its type, including this one.
  template <typename T> void sendIncludeSender(T contents) {
    sendIncludeSender(makeMessage(std::move(contents)));
  }

  // Sends `message` to the one padd `to` names (this one included), and no
  // other. Returns false, sending nothing, if `to` is empty, that padd has no
  // handler for the message's type, or it finishes its messages
  // (finishesMessages()) and has handled its last; each is logged as an
  // error.
  bool sendTo(PaddAddress to, const Message &message) {
    countSent(*message);
    if (!to) {
      logger().error("{}: sendTo({}) to no padd", name_, message->typeName());
      return false;
    }
    if (!to.padd_->enqueue(message, address())) {
      logger().error("{}: sendTo({}): {} {}", name_, message->typeName(), to.name(),
                     to.padd_->handles(message->type()) ? "has stopped, so it's lost"
                                                        : "has no handler for it");
      return false;
    }
    return true;
  }

  // Sends `contents` to the one padd `to` names.
  template <typename T> bool sendTo(PaddAddress to, T contents) {
    return sendTo(to, makeMessage(std::move(contents)));
  }

  // Answers `to` (usually a handler's `from`) with `contents`, if `to` is a
  // padd that handles T. Unlike sendTo(), a padd that doesn't listen for the
  // answer isn't an error: whether to hear it is up to the asker. Returns
  // whether it was sent.
  template <typename T> bool reply(PaddAddress to, T contents) {
    if (!to)
      return false;
    Message message = makeMessage(std::move(contents));
    countSent(*message);
    return to.padd_->enqueue(message, address());
  }

  // Sends `contents` to the padd of class Padd (each class appears once in a
  // system), e.g. sendTo<DisplayPadd>(Text{"hello"}).
  template <typename Padd, typename T> bool sendTo(T contents) {
    return sendTo(addressOf<Padd>(), std::move(contents));
  }

  // This padd's own address
  PaddAddress address() { return PaddAddress(this); }

  // The address of the padd of class Padd, or an empty address if the
  // system has none. Works once the system has built its padds (from
  // prepare() on, not in a constructor).
  template <typename Padd> PaddAddress addressOf() const {
    return system_->paddOfType(std::type_index(typeid(Padd)));
  }

  // The address of the padd named `name`, or an empty address. Look an
  // address up once and keep it, rather than by name for every message.
  PaddAddress addressOf(std::string_view name) const { return system_->paddNamed(name); }

  // Queues `job` to run on this padd's thread and wakes it, e.g. to queue
  // the next frame of drawing. Safe from any thread. (Protected: a padd can
  // queue work for itself, not for another.)
  void push(std::function<void()> job) { queue(std::move(job), JobKind::Pushed); }

  // --- Controls ---

  // This method takes the controlMap which has references to the actual
  // variables and create a snapshot which is just all the same info but has a
  // copy by value of the control values at that point in time
  ScratchPadd::MessageType::ControlSnapshot generateControlsSnapshot() const {
    assertOnPaddThread("generateControlsSnapshot");
    return ScratchPadd::MessageType::ControlSnapshot{.paddName = name_, .controlMap = controlMap_};
  }
  // To every panel, this padd's own included: a padd that shows panels
  // (a handheld's screen, say) shows its own controls too, and with send()
  // it never heard when they changed
  void sendControlsSnapshot() { sendIncludeSender(generateControlsSnapshot()); }

  // This padd's control `name`, as control type C (e.g.
  // control<ControlType::Double>("speed").value). Throws std::out_of_range for
  // an unknown name and std::bad_variant_access for the wrong type. Call from
  // the padd's own thread, where changes are applied.
  template <typename C> const C &control(const std::string &name) const {
    assertOnPaddThread("control");
    return std::get<C>(controlMap_.at(name));
  }
  // The same, whatever its type (to compare with controlChanged()'s
  // `previous`, say)
  const ControlTypeVariant &controlValue(const std::string &name) const {
    assertOnPaddThread("controlValue");
    return controlMap_.at(name);
  }

  // Applies the value in `controlChange` to this padd's control, enforcing
  // the control's own rules: numbers are clamped to its range, strings must
  // be one of its allowed values, and the type must match. Only the value is
  // copied, so a change can't alter a control's range. Returns true if the
  // change was applied.
  // `byOwner` is false for a change sent from a panel, which can't change
  // an Info or Graph control (only its padd writes them).
  bool updateControl(const ScratchPadd::MessageType::ControlChange &controlChange,
                     bool byOwner = true) {
    assertOnPaddThread("updateControl");
    auto control = controlMap_.find(controlChange.controlName);
    if (control == controlMap_.end()) {
      logger().error("No control named {}", controlChange.controlName);
      return false;
    }
    if (!byOwner && (std::holds_alternative<ControlType::Info>(control->second) ||
                     std::holds_alternative<ControlType::Graph>(control->second))) {
      logger().warn("In {}, {} is information, not to be changed from a panel", name_,
                    controlChange.controlName);
      return false;
    }
    if (!VariantsHoldSameType(controlChange.controlTypeValue, control->second)) {
      logger().error("In {}, ControlChange holds different value type than "
                     "ControlMap for {}",
                     name_, controlChange.controlName);
      return false;
    }
    const auto &incoming = controlChange.controlTypeValue;
    return std::visit(
        VariantHandler{
            [&](ControlType::Double &current) {
              double value = std::get<ControlType::Double>(incoming).value;
              if (std::isnan(value)) {
                return false;
              }
              if (current.enforcableRange) {
                value = std::clamp(value, current.enforcableRange->first,
                                   current.enforcableRange->second);
              }
              current.value = value;
              return true;
            },
            [&](ControlType::Integer &current) {
              int32_t value = std::get<ControlType::Integer>(incoming).value;
              if (current.enforcableRange) {
                value = std::clamp(value, current.enforcableRange->first,
                                   current.enforcableRange->second);
              }
              current.value = value;
              return true;
            },
            [&](ControlType::Boolean &current) {
              current.value = std::get<ControlType::Boolean>(incoming).value;
              return true;
            },
            [&](ControlType::Info &current) {
              current.value = std::get<ControlType::Info>(incoming).value;
              return true;
            },
            [&](ControlType::Graph &current) {
              // (its values; its length, style, scale and unit stay)
              current.values = std::get<ControlType::Graph>(incoming).values;
              current.keepLatest();
              return true;
            },
            [&](ControlType::String &current) {
              const std::string &value = std::get<ControlType::String>(incoming).value;
              if (current.enforcableRange &&
                  std::find(current.enforcableRange->begin(), current.enforcableRange->end(),
                            value) == current.enforcableRange->end()) {
                logger().error("In {}, \"{}\" is not an allowed value for {}", name_, value,
                               controlChange.controlName);
                return false;
              }
              current.value = value;
              return true;
            },
        },
        control->second);
  }

  // Changes this padd makes to its own controls while it runs. Call them on
  // the padd's own thread, like control<C>(). Each sends a fresh snapshot,
  // so control panels show the change straight away. None calls
  // controlChanged(), which reports edits made from a panel.

  // Sets control `name` to the value in `value`, under the same rules as an
  // edit from a panel (clamped to its range, an allowed string, the same
  // type; only the value is taken). Returns false, changing nothing and
  // sending nothing, if it isn't allowed.
  bool setControl(const std::string &name, ControlTypeVariant value) {
    if (!updateControl(MessageType::ControlChange{.controlName = name,
                                                  .controlTypeValue = std::move(value)})) {
      return false;
    }
    sendControlsSnapshot();
    return true;
  }

  // Adds `value` to Graph control `name` as its newest (dropping its oldest
  // beyond its length), and sends the snapshot, so panels draw it. Returns
  // false if there's no Graph control of that name.
  bool addToGraph(const std::string &name, float value) {
    assertOnPaddThread("addToGraph");
    if (!appendToGraph(name, value))
      return false;
    sendControlsSnapshot();
    return true;
  }
  // The same for several graphs at once (each name with its value), sending
  // one snapshot for them all. Returns false if any isn't a Graph control
  // (the others are still added).
  bool addToGraphs(const std::vector<std::pair<std::string, float>> &values) {
    assertOnPaddThread("addToGraphs");
    bool all = true;
    for (const auto &[name, value] : values)
      all = appendToGraph(name, value) && all;
    sendControlsSnapshot();
    return all;
  }

  // Whether this padd has control `name` (controls come and go: addControl,
  // removeControl)
  bool hasControl(const std::string &name) const {
    assertOnPaddThread("hasControl");
    return controlMap_.contains(name);
  }

  // Adds control `name`, or replaces the one with that name (its range
  // too), and gives it a panel if it's this padd's first.
  void addControl(const std::string &name, ControlTypeVariant control) {
    assertOnPaddThread("addControl");
    controlMap_.insert_or_assign(name, std::move(control));
    sendControlsSnapshot();
  }

  // Adds several controls (or replaces those with the same names), sending
  // one snapshot for them all.
  void addControls(const ControlValueMap &controls) {
    assertOnPaddThread("addControls");
    for (const auto &[name, control] : controls)
      controlMap_.insert_or_assign(name, control);
    sendControlsSnapshot();
  }

  // Removes control `name`. Removing the last one sends an empty snapshot,
  // which takes this padd's panel away. Returns false if there was none.
  bool removeControl(const std::string &name) {
    assertOnPaddThread("removeControl");
    if (controlMap_.erase(name) == 0) {
      return false;
    }
    sendControlsSnapshot();
    return true;
  }

  // --- Shared state (SharedState.hpp) ---

  // Publishes `value` as the current T (the one named `name`, if an app
  // shares several of one type), for any padd to read with currentState().
  // One padd publishes each: the first to. Another's publish is refused,
  // logged the first time, and returns false. Call on the padd's own thread.
  template <Shareable T> bool publishState(const T &value, std::string_view name = {}) {
    assertOnPaddThread("publishState");
    StateSlot &found = stateSlot<T>(name);
    if (found.publishing == StateSlot::Publishing::Unasked) {
      found.publishing =
          found.slot->claimFor(this) ? StateSlot::Publishing::Yes : StateSlot::Publishing::Refused;
      if (found.publishing == StateSlot::Publishing::Refused)
        logger().error("{}: publishState({}{}{}) refused: another padd publishes it", name_,
                       typeName<T>(), name.empty() ? "" : ", ", name);
    }
    if (found.publishing == StateSlot::Publishing::Refused)
      return false;
    static_cast<SharedStateSlot<T> &>(*found.slot).write(value);
    return true;
  }

  // The current T (named `name`), as last published, with its version (0:
  // never published, so a default T) and when it was published. A copy:
  // keep it as long as you like.
  // Call on the padd's own thread.
  template <Shareable T> State<T> currentState(std::string_view name = {}) {
    assertOnPaddThread("currentState");
    return static_cast<SharedStateSlot<T> &>(*stateSlot<T>(name).slot).read();
  }

  // Throws std::logic_error unless called on this padd's own thread (or
  // before it starts, or after it finishes). The methods that change or read
  // a padd's state call it; a padd's own methods that do the same can too.
  // Another thread wanting something from a padd should send it a message.
  // Without exceptions (the web's Emscripten build has none) the guard can't
  // throw, so it degrades to a no-op -- the web runs one thread anyway.
  void assertOnPaddThread(const char *method) const {
#if defined(__cpp_exceptions)
    const std::thread::id owner = ownerThread_.load();
    if (owner != std::thread::id() && owner != std::this_thread::get_id()) {
      throw std::logic_error(name_ + ": " + method +
                             "() called from another thread. A padd's state is only touched on "
                             "its own thread; send it a message instead.");
    }
#else
    (void)method;
#endif
  }

private:
  using Handler = std::function<void(const MessageBase &, PaddAddress from)>;

  // A shared state slot this padd has used, kept so later calls skip the
  // system's lookup (and its lock); touched only on the padd's own thread
  struct StateSlot {
    SharedStateSlotBase *slot = nullptr;
    enum class Publishing : std::uint8_t { Unasked, Yes, Refused } publishing = Publishing::Unasked;
  };
  SharedStates::Map<StateSlot> stateSlots_;

  template <Shareable T> StateSlot &stateSlot(std::string_view name) {
    auto found = stateSlots_.find(SharedStates::KeyView{typeid(T), name});
    if (found == stateSlots_.end())
      found = stateSlots_
                  .emplace(SharedStates::Key{typeid(T), std::string(name)},
                           StateSlot{.slot = &system_->sharedStates().slot<T>(name)})
                  .first;
    return found->second;
  }

  // Read by the work loop and written from other threads (e.g. stop()).
  std::atomic<bool> on_{false};
  // Set once by stop(), under scratchPaddMutex_: a padd stopped while it was
  // still starting (another padd stopped the system from its starting(),
  // say) doesn't then start its timer or turn on_ back on
  bool stopRequested_{false};
  // The thread the padd runs on while it runs (its own, or the system's
  // main thread), for assertOnPaddThread(); empty before and after
  std::atomic<std::thread::id> ownerThread_;
  std::thread workerThread_;
  EventTimer repeatingTimer_;
  // Without threads there's no timer thread: when the next repeat() is due,
  // which the main-thread loop checks (queueRepeatIfDue)
  WorkQueue::Clock::time_point nextRepeat_ = WorkQueue::Clock::time_point::max();
  // Wakes this padd's own thread when work arrives. Main-thread padds are
  // switched to the system's shared signal instead (useWakeSignal).
  WakeSignal ownSignal_;
  WorkQueue workQueue_{&ownSignal_};
  std::atomic<std::ptrdiff_t> pendingWork_{0};
  std::atomic<std::uint64_t> workLoopPasses_{0};
  // Whether a repeat() is queued and not yet started (startRepeater)
  std::atomic<bool> repeatWaiting_{false};
  std::condition_variable workCompletionConditionVariable_;
  std::mutex workCompletionMutex_;
  std::condition_variable scratchPaddConditionVariable_;
  std::unordered_map<std::string, ControlTypeVariant> controlMap_;
  std::optional<std::chrono::duration<double>> repeatInterval_{std::nullopt};
  int memorySlot_ = -1; // (MemoryStats: whose allocations its jobs are; given out on its first job)
  // The repeat interval in milliseconds, for logs (0 if none)
  double repeatIntervalMilliseconds() const {
    return repeatInterval_ ? std::chrono::duration<double, std::milli>(*repeatInterval_).count()
                           : 0.0;
  }
  std::string name_{"Unnamed Padd"};
  // runs() and finishesMessages() as read by initialize()
  Runs runs_{kDefaultRuns};
  bool finishesMessages_{false};
  std::mutex scratchPaddMutex_;
  // Message handlers by message type. Senders read this from their own
  // threads (handles()) while the padd may change it (receive(),
  // stopReceiving()), so it's guarded by handlersMutex_. Each handler is held
  // by shared_ptr so deliver() can run it after unlocking, even if the
  // handler replaces or removes itself.
  std::unordered_map<std::type_index, std::shared_ptr<const Handler>> handlers_;
  mutable std::shared_mutex handlersMutex_;

  // --- Run by the system ---

  // Initialize all compoments that require virtual methods implemented
  // in child class
  void initialize() {
    name_ = name();
    createLoggerIfNeeded(name_);
    repeatInterval_ = repeatInterval();
    runs_ = runs();
    finishesMessages_ = finishesMessages();
    controlMap_ = generateControls();
  }

  // on_ is changed while holding scratchPaddMutex_ so a thread in
  // waitForStart()/waitForStop() can't check it and then miss the notify.
  void notifyStart() {
    {
      std::lock_guard<std::mutex> lk(scratchPaddMutex_);
      on_ = true;
    }
    scratchPaddConditionVariable_.notify_all();
  }

  void notifyStop() {
    {
      std::lock_guard<std::mutex> lk(scratchPaddMutex_);
      on_ = false;
    }
    scratchPaddConditionVariable_.notify_all();
  }

  // The end of starting: the repeat timer, then on_ (as notifyStart), unless
  // stop() came first, checked under the lock stop() takes to say so
  void startUnlessStopRequested() {
    {
      std::lock_guard<std::mutex> lk(scratchPaddMutex_);
      if (stopRequested_) {
        return;
      }
      startRepeater();
      on_ = true;
    }
    scratchPaddConditionVariable_.notify_all();
  }

  // These wrappers will allow tracking calls and adding metrics
  // as well as handling any eventual additional internal setup
  // associated with Padd lifecycle
  void prepareWrapper() { prepare(); }

  // (every padd has finished by now, so a padd that finishes its messages has
  // them all: any sent after these is refused)
  void cleanupWrapper() {
    if (finishesMessages_) {
      workQueue_.close();
      processWork();
    }
    cleanup();
  }

  // Runs on the padd's thread, which from here until finishing() is the
  // only one allowed to touch its state
  void startingWrapper() {
    logger().info("Starting {}", name_);
    ownerThread_ = std::this_thread::get_id();
    starting();
    startUnlessStopRequested();
  }

  void finishingWrapper() {
    logger().info("Finishing {}", name_);
    finishing();
    ownerThread_ = std::thread::id();
  }

  void runIfIndependentThread() {
    if (!usesMainThread()) {
      workerThread_ = std::thread(&Base::run, this);
    }
  }

  // Whether runs(), as read by initialize(), is the main thread; the system
  // uses this to decide which padds run in its main-thread loop.
  bool usesMainThread() const { return runs_ == Runs::OnMainThread; }

#if SCRATCHPADD_HAS_THREADS
  // Sets this padd's thread to its priority (runs_), and logs what it got
  void takeThreadPriority() {
    const auto priority = runs_ == Runs::Urgently   ? Platform::ThreadPriority::High
                          : runs_ == Runs::WhenIdle ? Platform::ThreadPriority::Low
                                                    : Platform::ThreadPriority::Normal;
    const bool set = Platform::setThisThreadPriority(priority);
    logger().info("{} has its own thread and runs {}: {}{}", name_, describe(runs_),
                  Platform::describeThisThreadPriority(),
                  set ? "" : " (the platform didn't allow the priority it asked for)");
  }
#endif

  // Makes pushes to this padd wake `signal` instead of the padd's own. The
  // system calls this for main-thread padds, so that a push to any of them
  // wakes their shared loop. Only valid before the padd starts.
  void useWakeSignal(WakeSignal &signal) { workQueue_.setSignal(&signal); }

  // Called by the system's main-thread loop, which does the waiting.
  void runIfMainThread() {
    if (usesMainThread() && on_) {
      queueRepeatIfDue();
      processWork();
    }
  }

  // When the next repeat() is due, where the main-thread loop times them
  // (without threads); max() where a timer thread does, or there's none
  WorkQueue::Clock::time_point nextRepeatDue() const { return nextRepeat_; }

  void startingIfMainThread() {
    if (usesMainThread()) {
      startingWrapper();
    }
  }

  void finishingIfMainThread() {
    if (usesMainThread()) {
      finishingWrapper();
    }
  }

  // The work loop of a padd with its own thread: run whatever is queued,
  // then sleep until more work arrives or the padd is stopped.
  void run() {
#if defined(SAKBOX_DEBUG)
    // (a debug build on a DS: how deep this thread's stack goes, measured)
    StackDepth::paintThisThread(name_.c_str());
#endif
#if SCRATCHPADD_HAS_THREADS
    takeThreadPriority();
#endif
    startingWrapper();
    WakeSignal &signal = workQueue_.signal();
    while (on_) {
      // Read before draining: work pushed while draining changes the
      // generation, so the wait below returns straight away for it.
      const std::uint64_t seen = signal.generation();
      processWork();
      signal.waitForChange(seen, [this] { return !on_; });
    }
    finishingWrapper();
  }

  // Queues a job of `kind`, noting when, while MessageStats is counting.
  // False if the padd takes no more (cleanupWrapper)
  bool queue(std::function<void()> job, JobKind kind) {
    pendingWork_++;
    const bool counting = system_ && system_->messageStats().counting();
    const bool queued = workQueue_.push(
        {std::move(job), kind,
         counting ? MessageStats::Clock::now() : MessageStats::Clock::time_point{}});
    if (!queued)
      pendingWork_--;
    return queued;
  }

  // Runs every job queued so far, oldest first. Jobs taken after the padd
  // has been stopped are discarded rather than run, but for the messages of
  // a padd that finishes them.
  void processWork() {
    std::vector<WorkQueue::Job> jobs = workQueue_.takeAll();
    for (WorkQueue::Job &job : jobs) {
      if (on_ || (finishesMessages_ && job.kind == JobKind::Message)) {
        runJob(job);
      }
      pendingWork_--;
    }
    workQueue_.giveBack(std::move(jobs));
    ++workLoopPasses_;
    // (the lock, so a waitForWorkCompletion() between checking and waiting
    // can't miss this)
    {
      std::lock_guard<std::mutex> lk(workCompletionMutex_);
    }
    workCompletionConditionVariable_.notify_all();
  }

  // Adds `value` to Graph control `name`, without sending a snapshot
  bool appendToGraph(const std::string &name, float value) {
    auto found = controlMap_.find(name);
    auto *graph =
        found == controlMap_.end() ? nullptr : std::get_if<ControlType::Graph>(&found->second);
    if (!graph) {
      logger().error("In {}, no graph named {}", name_, name);
      return false;
    }
    graph->add(value);
    return true;
  }

  // Runs one job, timing it while MessageStats is counting: how long it
  // took, and how long it waited since it was queued
  void runJob(WorkQueue::Job &job) {
    // (this padd's, any memory the job allocates: MemoryStats.hpp)
    if (memorySlot_ < 0)
      memorySlot_ = MemoryStats::slotFor(name_); // (the name as read once: name_)
    const MemoryStats::Owner owner(memorySlot_);
    MessageStats *stats =
        system_ && system_->messageStats().counting() ? &system_->messageStats() : nullptr;
    if (!stats) {
      job.run();
      return;
    }
    const MessageStats::Clock::time_point began = MessageStats::Clock::now();
    job.run();
    const MessageStats::Clock::duration waited = job.queuedAt == MessageStats::Clock::time_point{}
                                                     ? MessageStats::Clock::duration{}
                                                     : began - job.queuedAt;
    stats->ran(name_, job.kind, MessageStats::Clock::now() - began, waited);
  }

  // If you want some method to repeat at a regular interval, you
  // can implement the repeat() method and set a repeat interval.
  // A lambda for the repeating work will be added to the work queue
  // and processed immediately.
  //
  // At most one repeat() waits in the queue: a tick while one is waiting is
  // dropped. A padd whose repeat() takes longer than its interval then
  // repeats as often as it can, instead of piling up ticks that the
  // messages sent to it wait behind (more of them the longer it runs). The
  // flag is cleared as the repeat() starts, so a tick during it queues the
  // next one.
  //
  // Without threads there's no timer thread: the main-thread loop queues
  // each repeat() when it's due instead (queueRepeatIfDue), on each pass().
  void startRepeater() {
    if (!repeatInterval_) {
      logger().info("No repeat() interval set for: {}", name_);
      return;
    }
    logger().info("repeat() interval set to {}ms for {}", repeatIntervalMilliseconds(), name_);
    if constexpr (kHasThreads) {
      repeatingTimer_.startRepeatingEvent([this] { queueRepeat(); }, repeatInterval_.value());
    } else {
      nextRepeat_ = WorkQueue::Clock::now() + ticksOf(repeatInterval_.value());
    }
  }

  // A tick of the repeat timer: queues a repeat() unless one is waiting
  void queueRepeat() {
    if (!repeatWaiting_.exchange(true)) {
      queue(
          [this] {
            repeatWaiting_ = false;
            repeat();
          },
          JobKind::Repeat);
    }
  }

  // Without threads, the timer: queues a repeat() if it's due, on the same
  // fixed timeline as EventTimer's, skipping the ticks it missed
  // (no interval: never due, as startRepeater left nextRepeat_ at its end)
  void queueRepeatIfDue() {
    const auto now = WorkQueue::Clock::now();
    if (!repeatInterval_ || now < nextRepeat_) {
      return;
    }
    const WorkQueue::Clock::duration step = ticksOf(*repeatInterval_);
    queueRepeat();
    while (nextRepeat_ <= now) {
      nextRepeat_ += step;
    }
  }

  // A repeat interval in the clock's ticks (at least one)
  static WorkQueue::Clock::duration ticksOf(std::chrono::duration<double> interval) {
    return std::max<WorkQueue::Clock::duration>(
        std::chrono::ceil<WorkQueue::Clock::duration>(interval), WorkQueue::Clock::duration{1});
  }

  void stop() {
    logger().info("Stopping: {}", name_);
    {
      std::lock_guard<std::mutex> lk(scratchPaddMutex_);
      stopRequested_ = true; // (first, so a padd still starting won't start its timer)
    }
    repeatingTimer_.stop(); // might need to flush the queue
    notifyStop();
    workQueue_.signal().notify(); // wake the work loop so it sees on_ is false
    if (workerThread_.joinable()) {
      workerThread_.join();
    }
  }

  // Whether this padd has a handler for messages of `type`. Safe from any
  // thread; the system calls it from the sender's.
  bool handles(std::type_index type) const {
    std::shared_lock lock(handlersMutex_);
    return handlers_.contains(type);
  }

  // Queues `message` (from `from`) for this padd's handler, if it has one
  // for the message's type and still takes work; returns false if not. Safe
  // from any thread.
  bool enqueue(const Message &message, PaddAddress from) {
    if (!handles(message->type())) {
      return false;
    }
    if (!queue([this, message, from] { deliver(message, from); }, JobKind::Message)) {
      return false;
    }
    if (system_ && system_->messageStats().counting())
      system_->messageStats().queued(message->type(), message->typeName(), name_,
                                     pendingWork_.load());
    return true;
  }

  // Runs this padd's current handler for `message`, if it still has one.
  // Called on the padd's thread by the work queue (which times it).
  void deliver(const Message &message, PaddAddress from) {
    std::shared_ptr<const Handler> handler;
    {
      std::shared_lock lock(handlersMutex_);
      auto found = handlers_.find(message->type());
      if (found == handlers_.end()) {
        return;
      }
      handler = found->second;
    }
    (*handler)(*message, from);
  }

  // Counts a message sent, while the system's MessageStats is on
  void countSent(const MessageBase &message) {
    if (system_ && system_->messageStats().counting())
      system_->messageStats().sent(message.type(), message.typeName(), message.size(),
                                   message.triviallyCopyable());
  }
};

inline const std::string &PaddAddress::name() const {
  static const std::string kNone = "(no padd)";
  return padd_ ? padd_->paddName() : kNone;
}

inline Runs PaddAddress::howItRuns() const { return padd_ ? padd_->runs_ : kDefaultRuns; }

} // namespace ScratchPadd