// Loop.hpp - NetworkPadd's I/O loop: one thread that waits on every
// socket at once (each service's listening socket or outgoing connection,
// every connection, and a wake socket a service's wake() pokes), and does
// the accepting, receiving and sending for the services attached to it.
// Plain C++ (no padds), so it's tested on its own. Not on a DS.
#pragma once

#include <ScratchPadd/Network/Service.hpp>
#include <ScratchPadd/Network/Sockets.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ScratchPadd::Network {

class Loop {
public:
  // What each service is doing, for NetworkPadd's tab
  struct ServiceState {
    std::string name;
    std::string where; // "port 5005", "192.168.4.25:5006"
    std::uint16_t port =
        0;             // the port it listens on (the one it got, if asked for any) or connects to
    std::string state; // "listening", "connecting", "connected", or why not
    unsigned connections = 0;
    std::uint64_t sent = 0, received = 0; // bytes
  };
  // How long an outgoing connection waits before trying again
  static constexpr std::chrono::seconds kRetry{2};
  // How often it looks for work without a wake socket to be woken by
  static constexpr std::chrono::milliseconds kWithoutWaker{50};

  // `wakeSocket` false: none, as where one can't be made (tests)
  explicit Loop(bool wakeSocket = true);
  ~Loop(); // stop()
  Loop(const Loop &) = delete;
  Loop &operator=(const Loop &) = delete;

  // Starts the network and the loop's thread; false, with `error`, if it
  // can't (no network)
  bool start(std::string &error);
  // Lets go of every service (each connection's disconnected()) and joins
  void stop();
#if defined(SCRATCHPADD_WEB_NETWORK)
  // The web's loop runs on the main thread (a worker can't be spawned, and the
  // page's requestAnimationFrame loop owns the sockets): start() doesn't start a
  // thread, and pumpOnce() -- the page's frame loop calls it each frame -- does
  // one non-blocking pass: applies the pending requests, checks the sockets for
  // anything ready, and drains it. "Running" is then the time between start()
  // and stop()
  bool running() const { return running_; }
  void pumpOnce();
#else
  bool running() const { return thread_.joinable(); }
#endif

  // From any thread. attach() returns at once; detach() returns once the
  // loop has let go of `service` (its connections closed), so it can go.
  void attach(Service *service);
  void detach(Service *service);

  std::vector<ServiceState> states() const;
  // Why it has no wake socket ("" if it has one): then it looks for work
  // every kWithoutWaker instead of being woken
  const std::string &wakerProblem() const { return wakerProblem_; }

private:
  struct Attached;
  struct Open;
  void run();
  void wake() const;
  void applyRequests();
  void open(Attached &attached);
  void connected(Attached &attached, Socket socket);
  void letGo(Attached &attached);

  bool wakeSocket_;
  Socket waker_;
  std::string wakerProblem_;
  std::uint32_t nextConnection_ = 1;

  mutable std::mutex mutex_; // the requests, and the states
  std::vector<Service *> toAttach_, toDetach_;
  std::vector<std::unique_ptr<Attached>> attached_; // (the loop's thread only)
  std::vector<ServiceState> states_;
#if !defined(SCRATCHPADD_WEB_NETWORK)
  std::thread thread_;            // (the native loop's thread; the web has none)
  std::atomic<bool> stopping_{false};
  std::condition_variable letGo_; // (detach()'s "let go" signal)
  std::vector<Service *> detached_; // let go since asked
#else
  bool running_ = false; // (the web's loop: true between start() and stop())
#endif
};

} // namespace ScratchPadd::Network
