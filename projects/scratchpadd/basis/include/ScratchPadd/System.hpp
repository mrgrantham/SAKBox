#pragma once

#include <ScratchPadd/MessageStats.hpp>
#include <ScratchPadd/Messages/Message.hpp>
#include <ScratchPadd/PaddAddress.hpp>
#include <ScratchPadd/SharedState.hpp>

#include <string_view>
#include <typeindex>
#include <vector>

namespace ScratchPadd {
class Base;
class System {
public:
  System() {}
  // Virtual, so a system deleted through this interface is destroyed in full
  virtual ~System() = default;
  virtual void instantiate() = 0;
  // Blocks on the calling thread, running every main-thread padd until stop(),
  // then shuts the system down. Native platforms call this from a worker thread.
  virtual void start() = 0;
  // Asks start() to shut the system down; it returns once every padd has
  // finished.
  virtual void stop() = 0;
  // A platform that owns its own event loop (the web's requestAnimationFrame)
  // drives the system instead of the blocking start(): it calls startWorkers()
  // once to prepare and start every worker and run each main-thread padd's
  // starting() once, then pass() each tick to drain their queued work, then
  // stop() and shutdown() to close. The default no-ops are the native
  // platform's: start() blocks, so these are not driven and calling them does
  // nothing. A job that re-queues itself lands on the next pass().
  virtual void startWorkers() {}
  // Drains every main-thread padd's queued work once, in list order, without
  // waiting: one tick of the main-thread loop, which a platform that owns its
  // own loop calls each tick in place of the blocking wait start() does.
  virtual void pass() {}
  // Stops every padd and cleans up, the teardown start() runs after its loop
  // ends. A platform that drove the system calls this on close, in place of
  // the teardown start() runs.
  virtual void shutdown() {}
  // Queues `message` for every padd that handles its type, except `sender`
  virtual void send(Base *sender, Message message) = 0;
  // Queues `message` for every padd that handles its type, `sender` (which
  // may be null, for a message from outside any padd) included
  virtual void sendIncludeSender(Base *sender, Message message) = 0;
  // The padd of class `type`, or an empty address if there isn't one. Works
  // once instantiate() has built the padds.
  virtual PaddAddress paddOfType(std::type_index type) = 0;
  // The padd named `name` (its Base::paddName()), or an empty address
  virtual PaddAddress paddNamed(std::string_view name) = 0;
  // Every padd, in the order the system lists them (none until
  // instantiate())
  virtual std::vector<PaddAddress> padds() { return {}; }
  virtual bool isRunning() = 0;
  // The system's shared state (SharedState.hpp), which padds publish and
  // read through Base::publishState() and currentState()
  SharedStates &sharedStates() { return sharedStates_; }
  // What the system's messages cost (MessageStats.hpp): off until turned on,
  // as MessageStatsPadd does
  MessageStats &messageStats() { return messageStats_; }

private:
  SharedStates sharedStates_;
  MessageStats messageStats_;
};
} // namespace ScratchPadd
