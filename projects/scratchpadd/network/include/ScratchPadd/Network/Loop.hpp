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
#include <functional>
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
    std::string state; // "listening", "looking up a.name", "connecting", "connected", or why not
    unsigned connections = 0;
    std::uint64_t sent = 0, received = 0; // bytes
  };
  // How long an outgoing connection, or a port that couldn't be opened, waits
  // before trying again
  static constexpr std::chrono::seconds kRetry{2};
  // How long a port is left alone after a connection that couldn't be accepted
  // (no file handles left, say)
  static constexpr std::chrono::milliseconds kAcceptRest{100};
  // How often it looks for work without a wake socket to be woken by
  static constexpr std::chrono::milliseconds kWithoutWaker{50};

  // The dotted address of a host given by name, or "" with `error`. It may
  // take its time: it's called on a thread of its own (but on a 3DS), which
  // nothing waits for, so it may still run once the loop has gone
  using LookUp = std::function<std::string(const std::string &host, std::string &error)>;
  // Runs `look` on a thread of its own, waiting for nothing; throws, as
  // std::thread does, if there's none to be had
  using OnAThread = std::function<void(const std::function<void()> &look)>;

  // For tests: `wakeSocket` false: none, as where one can't be made; and
  // `lookUp` and `onAThread`, instead of the system's (Network::lookUp, and a
  // std::thread)
  explicit Loop(bool wakeSocket = true, LookUp lookUp = {}, OnAThread onAThread = {});
  ~Loop(); // stop()
  Loop(const Loop &) = delete;
  Loop &operator=(const Loop &) = delete;

  // Starts the network and the loop's thread; false, with `error`, if it
  // can't (no network)
  bool start(std::string &error);
  // Lets go of every service (each connection's disconnected()) and joins
  void stop();
  bool running() const { return thread_.joinable(); }

  // From any thread. attach() returns at once; detach() returns once the
  // loop has let go of `service` (its connections closed), so it can go; at
  // once if the loop has stopped, as it let go of them all.
  void attach(Service *service);
  void detach(Service *service);

  std::vector<ServiceState> states() const;
  // Why it has no wake socket ("" if it has one): then it looks for work
  // every kWithoutWaker instead of being woken
  const std::string &wakerProblem() const { return wakerProblem_; }

private:
  struct Attached;
  struct Open;
  struct Lookup;
  void run();
  void wake() const;
  void applyRequests();
  void open(Attached &attached);
  void lookUp(Attached &attached);
  void lookedUp(Attached &attached);
  void connect(Attached &attached, const std::string &address);
  void connected(Attached &attached, Socket socket);
  void letGo(Attached &attached);

  bool wakeSocket_;
  LookUp lookUp_;
  OnAThread onAThread_;
  Socket waker_;
  std::string wakerProblem_;
  std::thread thread_;
  std::atomic<bool> stopping_{false};
  std::uint32_t nextConnection_ = 1;

  mutable std::mutex mutex_; // the requests, and the states
  std::condition_variable letGo_;
  // (a service asked to go stays in toDetach_ until the loop has let go of it)
  std::vector<Service *> toAttach_, toDetach_;
  bool stopped_ = true; // the loop has let go of every service (or never ran)
  std::thread::id loopThread_;
  std::vector<std::unique_ptr<Attached>> attached_; // (the loop's thread only)
  std::vector<ServiceState> states_;
};

} // namespace ScratchPadd::Network
