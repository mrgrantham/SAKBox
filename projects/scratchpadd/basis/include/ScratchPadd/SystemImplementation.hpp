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

  // start()'s first half, factored out so a platform that drives its own loop
  // (the web's requestAnimationFrame) can run a system off it: remember the main
  // thread, prepare every padd, start the independent-thread padds, and mark the
  // system started. startWorkers() adds the main-thread padds' starting() on top,
  // so a platform calls startWorkers() once, then pass() each tick -- drain only,
  // its cadence in place of the blocking wait -- then shutdown() on close,
  // instead of the blocking runMainThreadPadds() a native loop runs.
  void prepareAndStartWorkers() {
    // (this is the main thread, which the padds' threads are set next to)
    Platform::rememberMainThread();
    // Prepare all workers
    std::apply([](auto const &...worker) { (worker->prepareWrapper(), ...); }, workers_);

    // Start workers on independant threads
    std::apply([](auto const &...worker) { (worker->runIfIndependentThread(), ...); }, workers_);

    // Only report started once every padd thread exists, so a stop() from
    // another thread after waitForStart() sees them all.
    notifyStarted();
  }

  // Runs every main-thread padd's starting() once, before the first pass.
  void startMainThreadPadds() {
    std::apply([](auto const &...worker) { (worker->startingIfMainThread(), ...); }, workers_);
  }

  // Blocks until the next push to any main-thread padd (their queues all notify
  // mainThreadSignal_) or stop(). `seen` is read before the drain, so work a padd
  // queued while draining (often its own) means the wait returns straight away.
  void waitForMoreWork(std::uint64_t seen) {
    mainThreadSignal_.waitForChange(seen, [this] { return stopRequested_.load(); });
  }

  // The main-thread padds share this loop: each pass runs every one's queued
  // work in list order, then sleeps until work is pushed to any of them (their
  // queues all notify mainThreadSignal_) or stop() is called. With no
  // main-thread padds it just waits for stop().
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

    // Each tick: read the generation, drain every main-thread padd's queued
    // work in list order (pass()), then wait for the next push. The generation
    // is read before the drain, so work a padd queued while draining (often its
    // own) returns from the wait straight away.
    while (!stopping()) {
      const std::uint64_t seen = mainThreadSignal_.generation();
      pass();
      waitForMoreWork(seen);
    }
  }

public:
  const std::tuple<std::unique_ptr<Workers>...> &getWorkers() const { return workers_; }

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
  // it down on this thread: startWorkers() prepares and starts every worker,
  // runMainThreadPadds() runs the main-thread loop, and shutdown() stops every
  // padd (background padds run finishing() on their own threads), then
  // finishing() for main-thread padds, then cleanup() for every padd.
  void start() override {
    logger().info("Starting system");
    startWorkers();
    runMainThreadPadds();
    shutdown();
  }

  // Asks start() to shut the system down and returns immediately; start()
  // returns once every padd has finished. Safe to call from any thread,
  // including from inside a padd.
  void stop() override {
    stopRequested_ = true;
    mainThreadSignal_.notify(); // wakes the main-thread loop to shut down
  }

  // The platform-driven half of start(): prepare and start every worker, then
  // run every main-thread padd's starting() once. start() calls this first,
  // then the blocking runMainThreadPadds(); a platform that owns its own loop
  // (the web's requestAnimationFrame) calls it once, then pass() each tick.
  void startWorkers() override {
    prepareAndStartWorkers();
    startMainThreadPadds();
  }

  // One tick of the main-thread loop, drain only: run every main-thread padd's
  // queued work in list order, without waiting. start()'s blocking loop calls
  // this then waitForMoreWork(); a platform that owns its own loop calls it
  // each tick, its cadence in place of the blocking wait.
  void pass() override {
    std::apply([](auto const &...worker) { (worker->runIfMainThread(), ...); }, workers_);
  }

  // The teardown start() runs after its loop ends (a platform that drove the
  // system calls it on close): stops every padd, joining background threads
  // after their finishing(), then runs finishing() for main-thread padds and
  // cleanup() for every padd, and marks the system stopped so waitForStop()
  // returns.
  void shutdown() override {
    // Ends each padd's repeat timer and work loop. A background padd runs
    // finishing() on its own thread before stop() joins it.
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

  // For testing only. We assume that the work will settle
  // on its own.
  // TODO: Update to ensure that all lambda's have been completed
  void waitForWorkCompletion() {
    int pendingWorkCount = 0;
    do {
      pendingWorkCount = std::apply(
          [](auto const &...worker) { return (worker->pendingWorkCount() + ...); }, workers_);
      // logger().info("pendingWorkCount: {}",pendingWorkCount);
    } while (pendingWorkCount);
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
// concrete type (waitForStart(), getWorkers()...) or as a
// std::unique_ptr<System>, the interface, which it converts to
template <typename... Padds> std::unique_ptr<SystemImplementation<Padds...>> SystemBuilder() {
  return std::make_unique<SystemImplementation<Padds...>>();
}
} // namespace ScratchPadd
