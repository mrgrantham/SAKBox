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
  // Runs the system on the calling thread until stop(), then shuts it down:
  // startWorkers(), the main-thread padds' loop, then shutdown(). Every
  // platform calls it on its main thread today, except the web.
  virtual void start() = 0;
  // Asks start() to shut the system down; it returns once every padd has
  // finished. Safe from any thread.
  virtual void stop() = 0;
  // A platform that owns its loop (the web's requestAnimationFrame) drives
  // the system instead of calling start(): startWorkers() once, pass() each
  // tick, then shutdown(), all from the thread that called startWorkers().
  // Never together with start(), which runs them itself.
  //
  // Prepares and starts every padd, running each main-thread padd's
  // starting() on this thread.
  virtual void startWorkers() = 0;
  // Runs every main-thread padd's queued work once, without waiting
  virtual void pass() = 0;
  // Stops every padd and cleans up (stop() included)
  virtual void shutdown() = 0;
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
