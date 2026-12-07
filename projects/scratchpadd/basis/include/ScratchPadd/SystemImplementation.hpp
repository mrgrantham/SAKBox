#pragma once
#include <ScratchPadd/Base.hpp>
#include <ScratchPadd/Logger.hpp>
#include <ScratchPadd/System.hpp>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <mutex>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace ScratchPadd {

// NOTE: When using new clang upgrade to use
// std::enable_shared_from_this<System<Workers...>> instead of passing the
// sender as a raw pointer
template <typename... Workers> class SystemImplementation : public System, public Logger {

private:
  std::tuple<std::unique_ptr<Workers>...> workers_;
  std::condition_variable scratchPaddSystemConditionVariable_;
  std::mutex scratchPaddSystemMutex_;
  // Read by the main-thread run loop and written by stop() from any thread.
  std::atomic<bool> on_{false};
  // Set by stop(); start() then shuts the system down on its own thread.
  std::atomic<bool> stopRequested_{false};
  // Where the system is in its life, so misuse fails an assert: start() and
  // startWorkers() once and not both, pass() only while driven, shutdown()
  // once. Asserts are compiled out of release builds, so it costs nothing there.
  enum class Lifecycle { Built, Started, Driven, ShutDown };
  std::atomic<Lifecycle> lifecycle_{Lifecycle::Built};
  // Shared by the main-thread padds' queues: a push to any of them, or
  // stop(), wakes the main-thread loop.
  WakeSignal mainThreadSignal_;
  // Each padd by its class and by its name, for sending to one padd. Built
  // by instantiate() and never changed after, so any thread may read them.
  std::unordered_map<std::type_index, Base *> paddsByType_;
  std::map<std::string, Base *, std::less<>> paddsByName_;
  // The types of broadcasts no padd handled (see unhandledMessageTypes()).
  // Touched only when a broadcast reaches nobody, from any sender's thread.
  std::mutex unhandledMutex_;
  std::set<std::type_index> unhandledTypes_;
  std::vector<std::string> unhandledTypeNames_;

  // A broadcast reached no padd: warn, the first time for its type. Only
  // once, because some broadcasts are routinely unheard (a padd's control
  // snapshots when no panel is open, say).
  void noteUnhandled(Base *sender, const MessageBase &message) {
    std::lock_guard<std::mutex> lk(unhandledMutex_);
    if (!unhandledTypes_.insert(message.type()).second) {
      return;
    }
    unhandledTypeNames_.push_back(message.typeName());
    logger().warn("No padd handles {} (sent by {}), so it was dropped. Such messages are dropped "
                  "without a further warning.",
                  message.typeName(),
                  sender ? sender->paddName() : std::string("outside any padd"));
  }

  // Blocks until the next push to any main-thread padd (their queues all notify
  // mainThreadSignal_) or stop(). `seen` is read before the drain, so work a padd
  // queued while draining (often its own) means the wait returns straight away.
  // Without threads, no timer thread pushes a repeat(), so it also returns
  // when the next is due.
  void waitForMoreWork(std::uint64_t seen) {
    const auto stopping = [this] { return stopRequested_.load(); };
    if constexpr (kHasThreads) {
      mainThreadSignal_.waitForChange(seen, stopping);
    } else {
      const auto due = std::apply(
          [](auto const &...worker) { return std::min({worker->nextRepeatDue()...}); }, workers_);
      if (due == WorkQueue::Clock::time_point::max()) {
        mainThreadSignal_.waitForChange(seen, stopping);
      } else {
        mainThreadSignal_.waitForChangeUntil(seen, due, stopping);
      }
    }
  }

  // Runs every main-thread padd's queued work once, in list order
  void drainMainThreadPadds() {
    std::apply([](auto const &...worker) { (worker->runIfMainThread(), ...); }, workers_);
  }

  // start()'s loop, which the main-thread padds share: drain, then sleep until
  // work is pushed to any of them or stop() is called. With no main-thread
  // padds it just waits for stop().
  void runMainThreadPadds() {
    const auto stopping = [this] { return stopRequested_.load(); };
    const bool anyMainThreadPadds = std::apply(
        [](auto const &...worker) { return (worker->usesMainThread() || ...); }, workers_);
    if (!anyMainThreadPadds) {
      while (!stopping()) {
        mainThreadSignal_.waitForChange(mainThreadSignal_.generation(), stopping);
      }
      return;
    }

    while (!stopping()) {
      const std::uint64_t seen = mainThreadSignal_.generation();
      drainMainThreadPadds();
      waitForMoreWork(seen);
    }
  }

public:
  // Every padd, by its class: std::get<std::unique_ptr<Padd>>(system.workers())
  const std::tuple<std::unique_ptr<Workers>...> &workers() const { return workers_; }

  // Check that all workers are implemented with unique strings used for their
  // names, as these are used to send messages to specific padds or avoid
  // others.
  bool workerNamesUnique() {
    std::vector<std::string> workerNamesVector;
    std::apply(
        [&](auto const &...worker) { (workerNamesVector.push_back(worker->paddName()), ...); },
        workers_);

    std::set<std::string> workerNamesSet(workerNamesVector.begin(), workerNamesVector.end());
    return workerNamesSet.size() == workerNamesVector.size();
  }

  void instantiate() override {
    createLoggerIfNeeded("scratchpadd");
    ((std::get<std::unique_ptr<Workers>>(workers_) = std::make_unique<Workers>(this)), ...);
    std::apply([](auto const &...worker) { (worker->initialize(), ...); }, workers_);
    assert(workerNamesUnique());
    (paddsByType_.emplace(std::type_index(typeid(Workers)),
                          std::get<std::unique_ptr<Workers>>(workers_).get()),
     ...);
    std::apply(
        [this](auto const &...worker) {
          (paddsByName_.emplace(worker->paddName(), worker.get()), ...);
        },
        workers_);
    // Main-thread padds share one loop, so they share its wake-up signal.
    std::apply(
        [this](auto const &...worker) {
          ((worker->usesMainThread() ? worker->useWakeSignal(mainThreadSignal_) : void()), ...);
        },
        workers_);
  }

  // Runs the system on the calling thread until stop() is called, then shuts
  // it down on this thread: startWorkers(), then the main-thread padds' loop,
  // then shutdown().
  void start() override {
    assert(lifecycle_ == Lifecycle::Built && "start() runs a system once, and not one driven");
    logger().info("Starting system");
    startWorkers();
    lifecycle_ = Lifecycle::Started;
    runMainThreadPadds();
    shutdown();
  }

  // Asks the system to shut down and returns immediately: start() then
  // returns once every padd has finished. Safe to call from any thread,
  // including from inside a padd, and more than once.
  void stop() override {
    stopRequested_ = true;
    mainThreadSignal_.notify(); // wakes the main-thread loop to shut down
  }

  // Prepares every padd, starts the ones with threads of their own, then runs
  // each main-thread padd's starting(). This thread becomes the main thread.
  void startWorkers() override {
    assert(lifecycle_ == Lifecycle::Built && "startWorkers() runs once, and not after start()");
    lifecycle_ = Lifecycle::Driven;
    Platform::rememberMainThread();
    std::apply([](auto const &...worker) { (worker->prepareWrapper(), ...); }, workers_);
    std::apply([](auto const &...worker) { (worker->runIfIndependentThread(), ...); }, workers_);
    // Started once every padd thread exists, so a stop() from another thread
    // after waitForStart() sees them all
    notifyStarted();
    std::apply([](auto const &...worker) { (worker->startingIfMainThread(), ...); }, workers_);
  }

  // Runs every main-thread padd's queued work once, without waiting. Work
  // queued meanwhile (a job re-queuing itself) runs on the next pass().
  void pass() override {
    assert(lifecycle_ == Lifecycle::Driven && "pass() drives a system after startWorkers()");
    drainMainThreadPadds();
  }

  // Stops every padd (a padd with its own thread runs finishing() there
  // before it's joined), runs finishing() for main-thread padds and cleanup()
  // for every padd, and marks the system stopped so waitForStop() returns.
  void shutdown() override {
    assert((lifecycle_ == Lifecycle::Driven || lifecycle_ == Lifecycle::Started) &&
           "shutdown() once, after startWorkers()");
    lifecycle_ = Lifecycle::ShutDown;
    stop();
    std::apply([](auto const &...worker) { (worker->stop(), ...); }, workers_);
    std::apply([](auto const &...worker) { (worker->finishingIfMainThread(), ...); }, workers_);
    std::apply([](auto const &...worker) { (worker->cleanupWrapper(), ...); }, workers_);
    notifyStopped();
  }

  // Waits until start() has finished shutting the system down.
  void waitForStop() {
    std::unique_lock<std::mutex> lk(scratchPaddSystemMutex_);
    logger().info("Waiting For Stop...");
    scratchPaddSystemConditionVariable_.wait(lk, [this] { return !on_; });
  }

  // Waits until start() has launched every padd and each one is running.
  void waitForStart() {
    {
      std::unique_lock<std::mutex> lk(scratchPaddSystemMutex_);
      scratchPaddSystemConditionVariable_.wait(lk, [this] { return on_.load(); });
    }
    std::apply([](auto const &...worker) { (worker->waitForStart(), ...); }, workers_);
  }

  // Waits until no padd has work queued or running, for tests. Work a padd
  // queues for another while this waits is waited for too.
  void waitForWorkCompletion() {
    const auto pendingWork = [this] {
      return std::apply([](auto const &...worker) { return (worker->pendingWorkCount() + ...); },
                        workers_);
    };
    while (pendingWork() != 0) {
      std::apply([](auto const &...worker) { (worker->waitForWorkCompletion(), ...); }, workers_);
    }
  }

  bool isRunning() override { return on_; }

  // on_ is changed while holding scratchPaddSystemMutex_ so waitForStop()
  // can't check it and then miss the notify.
  void notifyStopped() {
    {
      std::lock_guard<std::mutex> lk(scratchPaddSystemMutex_);
      on_ = false;
    }
    scratchPaddSystemConditionVariable_.notify_all();
  }
  void notifyStarted() {
    {
      std::lock_guard<std::mutex> lk(scratchPaddSystemMutex_);
      on_ = true;
    }
    scratchPaddSystemConditionVariable_.notify_all();
  }
  // Queues `message` (from `sender`) for `receiver` if it has a handler for
  // the message's type; padds that don't handle it never see it.
  // Returns whether it was queued.
  bool sendWork(Base *sender, Base *receiver, const Message &message) {
    if (!receiver->enqueue(message, PaddAddress(sender))) {
      return false;
    }
    logger().debug("sendWork() to {}", receiver->paddName());
    return true;
  }

  // Send to receiver if they are not the same as the sender
  bool sendIfUnmatched(Base *sender, Base *possibleReceiver, const Message &message) {
    return sender != possibleReceiver && sendWork(sender, possibleReceiver, message);
  }
  void send(Base *sender, Message message) override {
    logger().debug("sending from {}", sender->paddName());
    // How many padds it was queued for (every padd is offered it)
    const int receivers =
        (static_cast<int>(
             sendIfUnmatched(sender, std::get<std::unique_ptr<Workers>>(workers_).get(), message)) +
         ...);
    if (receivers == 0) {
      noteUnhandled(sender, *message);
    }
  }
  void sendIncludeSender(Base *sender, Message message) override {
    const int receivers =
        (static_cast<int>(
             sendWork(sender, std::get<std::unique_ptr<Workers>>(workers_).get(), message)) +
         ...);
    if (receivers == 0) {
      noteUnhandled(sender, *message);
    }
  }

  // The types of the broadcasts no padd has handled so far, in the order
  // first seen. Each is logged as a warning once, the first time.
  std::vector<std::string> unhandledMessageTypes() {
    std::lock_guard<std::mutex> lk(unhandledMutex_);
    return unhandledTypeNames_;
  }

  PaddAddress paddOfType(std::type_index type) override {
    auto found = paddsByType_.find(type);
    return found == paddsByType_.end() ? PaddAddress() : PaddAddress(found->second);
  }

  std::vector<PaddAddress> padds() override {
    std::vector<PaddAddress> all;
    std::apply([&](auto const &...worker) { (all.push_back(PaddAddress(worker.get())), ...); },
               workers_);
    return all;
  }

  PaddAddress paddNamed(std::string_view name) override {
    auto found = paddsByName_.find(name);
    return found == paddsByName_.end() ? PaddAddress() : PaddAddress(found->second);
  }
};

// A system of the padds `Padds`, owned by the caller: keep it as the
// concrete type (waitForStart(), workers()...) or as a
// std::unique_ptr<System>, the interface, which it converts to
template <typename... Padds> std::unique_ptr<SystemImplementation<Padds...>> SystemBuilder() {
  return std::make_unique<SystemImplementation<Padds...>>();
}
} // namespace ScratchPadd
