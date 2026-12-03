// The web's loop, in place of the threaded one's (Loop.cpp). The web's main
// thread is the page's, and it can't spawn a thread the loop blocks in (a
// worker can't own the page's sockets or the GPU) -- so the loop is
// cooperative: start() doesn't start a thread, and pumpOnce() -- the page's
// requestAnimationFrame loop calls it each frame -- does one non-blocking pass:
// apply the pending requests, poll the sockets (the proxy's poll), and drain
// whatever's ready. The browser's event loop is the loop's "thread": the
// cleanest web abstraction, no worker and no blocking poll. It's the native
// loop's run() body, made single-pass.
//
// The native loop's wake socket (a loopback UDP poke on 127.0.0.1, the loop's
// "there's work" bell) is the one thing the proxy can't bridge, so the web loop
// has none: the frame loop that pumps it is the wake, and wakerProblem() says so.
//
// On a smoke run the proxy isn't up, so a pass polls nothing and finds no peers
// -- the loop runs, and the surface (start/stop/attach/detach/states/pumpOnce)
// is the proof. With the proxy up, the same pass drains real connections.
#include <ScratchPadd/Network/Loop.hpp>

#include <ScratchPadd/Network/Sockets.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ScratchPadd::Network {

// A connection and its socket
struct Loop::Open {
  Socket socket;
  Connection connection;
};

// A service the loop runs: its listening socket or outgoing connection, its
// connections, and what it's done
struct Loop::Attached {
  Service *service;
  Service::Endpoint endpoint;
  Socket listening;                                // (listening services)
  Socket connecting;                               // (connecting services: on its way)
  std::vector<std::unique_ptr<Open>> open;         // its connections
  std::chrono::steady_clock::time_point retryAt{}; // (connecting services)
  std::string state;
  std::uint64_t sent = 0, received = 0;
  bool listens() const { return endpoint.host.empty(); }
};

Loop::Loop(bool wakeSocket) : wakeSocket_(wakeSocket) {}
Loop::~Loop() { stop(); }

bool Loop::start(std::string &error) {
  if (running())
    return true;
  if (!Network::start(error))
    return false;
  // (without a wake socket it still runs, looking for work every
  // kWithoutWaker instead of being woken)
  std::string why;
  if (wakeSocket_)
    waker_ = Socket::wakeUdp(why);
  else
    why = "none asked for";
  wakerProblem_ = waker_.valid() ? "" : why;
  // No thread on the web: the page's frame loop pumps us (pumpOnce), so the
  // loop's "running" from here until stop()
  running_ = true;
  return true;
}

void Loop::stop() {
  if (!running())
    return;
  // No thread to join (the web's loop is the frame loop's): let go of every
  // service and close the waker, all on the calling thread
  for (auto &attached : attached_)
    letGo(*attached);
  attached_.clear();
  waker_.close();
  running_ = false;
}

void Loop::attach(Service *service) {
  {
    std::lock_guard lock(mutex_);
    std::erase(toDetach_, service);
    toAttach_.push_back(service);
  }
  // No wake on the web: the frame loop pumps us next frame, so the request's
  // applied then
}

void Loop::detach(Service *service) {
  std::lock_guard lock(mutex_);
  std::erase(toAttach_, service);
  toDetach_.push_back(service);
  // No "let go" wait on the web (no thread to wait for it): the frame loop's
  // next pump lets go of it
}

std::vector<Loop::ServiceState> Loop::states() const {
  std::lock_guard lock(mutex_);
  return states_;
}

void Loop::wake() const {
  // No wake socket on the web (see start()), so there's nothing to poke: the
  // frame loop pumps regardless
  if (waker_.valid())
    waker_.poke();
}

void Loop::open(Attached &attached) {
  std::string error;
  if (attached.listens()) {
    attached.listening = Socket::listenTcp(attached.endpoint.port, error);
    attached.state = attached.listening.valid() ? "listening" : error;
    return;
  }
  // An outgoing connection: started now, waited for with the other sockets
  // (connected()), and tried again kRetry after it fails (the other side
  // may not be there yet)
  bool pending = false;
  Socket socket =
      Socket::connectTcp(attached.endpoint.host, attached.endpoint.port, error, &pending);
  if (!socket.valid()) {
    attached.state = "not connected: " + error;
    attached.retryAt = std::chrono::steady_clock::now() + kRetry;
    return;
  }
  if (pending) {
    attached.state = "connecting";
    attached.connecting = std::move(socket);
    return;
  }
  connected(attached, std::move(socket));
}

void Loop::connected(Attached &attached, Socket socket) {
  attached.state = "connected";
  auto open = std::make_unique<Open>(Open{std::move(socket), Connection(nextConnection_++)});
  attached.service->connected(open->connection);
  attached.open.push_back(std::move(open));
}

void Loop::letGo(Attached &attached) {
  for (auto &open : attached.open)
    attached.service->disconnected(open->connection);
  attached.open.clear();
  attached.listening.close();
  attached.connecting.close();
  attached.service->detach();
}

void Loop::applyRequests() {
  std::vector<Service *> attach, detach;
  {
    std::lock_guard lock(mutex_);
    attach.swap(toAttach_);
    detach.swap(toDetach_);
  }
  for (Service *service : detach) {
    auto found = std::ranges::find_if(
        attached_, [&](const auto &attached) { return attached->service == service; });
    if (found != attached_.end()) {
      letGo(**found);
      attached_.erase(found);
    }
  }
  // No "let go" signal on the web (no thread waiting for it): the frame loop's
  // next pump sees a detached service is gone from attached_
  for (Service *service : attach) {
    if (std::ranges::any_of(attached_, [&](const auto &a) { return a->service == service; }))
      continue;
    auto attached = std::make_unique<Attached>();
    attached->service = service;
    attached->endpoint = service->endpoint();
    service->attach([this] { wake(); });
    open(*attached);
    attached_.push_back(std::move(attached));
  }
}

// One non-blocking pass: the native loop's run() body, single-pass. The frame
// loop calls it each frame; on a smoke run it polls nothing (no proxy, no
// peers) and returns at once -- the loop's "running" proof.
void Loop::pumpOnce() {
  std::array<char, 4096> chunk;
  applyRequests();
  const auto now = std::chrono::steady_clock::now();
  for (auto &attached : attached_) {
    if (!attached->listens() && attached->open.empty() && !attached->connecting.valid() &&
        now >= attached->retryAt)
      open(*attached); // (connecting again)
    for (auto &open : attached->open)
      attached->service->pump(open->connection); // anything new to send
  }

  // Every socket: the waker first (none on the web), then each service's
  // listening socket and connections
  std::vector<Socket::Handle> sockets;
  std::vector<bool> wantWrite;
  if (waker_.valid()) {
    sockets.push_back(waker_.handle());
    wantWrite.push_back(false);
  }
  for (auto &attached : attached_) {
    if (attached->listening.valid()) {
      sockets.push_back(attached->listening.handle());
      wantWrite.push_back(false);
    }
    if (attached->connecting.valid()) { // (writable once made, or failed)
      sockets.push_back(attached->connecting.handle());
      wantWrite.push_back(true);
    }
    for (auto &open : attached->open) {
      sockets.push_back(open->socket.handle());
      wantWrite.push_back(!open->connection.outbox_.empty());
    }
  }
  std::vector<bool> readable, writable;
  // No peers to poll, and the frame loop pumps again next frame: nothing to do
  if (sockets.empty())
    return;
  // Non-blocking on the web (the frame loop never blocks a frame on the network)
  if (!waitForAny(sockets, wantWrite, -1, readable, writable))
    return;
  std::size_t at = 0;
  if (waker_.valid() && readable[at++])
    while (waker_.receive(chunk) > 0) {
    } // (the pokes drained; none on the web)

  for (auto &attached : attached_) {
    Service &service = *attached->service;
    // (those accepted below weren't polled: they're read from next pass)
    const std::size_t polled = attached->open.size();
    if (attached->connecting.valid()) {
      const std::size_t index = at++;
      if (readable[index] || writable[index]) {
        std::string error;
        Socket socket = std::move(attached->connecting);
        if (socket.finishConnecting(error)) {
          connected(*attached, std::move(socket));
        } else {
          attached->state = "not connected: " + error;
          attached->retryAt = std::chrono::steady_clock::now() + kRetry;
        }
      }
    }
    if (attached->listening.valid()) {
      if (readable[at++]) {
        for (Socket socket = attached->listening.accept(); socket.valid();
             socket = attached->listening.accept()) {
          auto open =
              std::make_unique<Open>(Open{std::move(socket), Connection(nextConnection_++)});
          service.connected(open->connection);
          service.pump(open->connection);
          attached->open.push_back(std::move(open));
        }
      }
    }
    for (std::size_t o = 0; o < polled; ++o) {
      auto &open = attached->open[o];
      const std::size_t index = at++;
      bool gone = false;
      if (readable[index]) {
        const long got = open->socket.receive(chunk);
        if (got > 0) {
          attached->received += static_cast<std::uint64_t>(got);
          service.received(open->connection,
                           std::string_view(chunk.data(), static_cast<std::size_t>(got)));
          service.pump(open->connection);
        } else if (got == 0 || !Socket::wouldBlock()) {
          gone = true;
        }
      }
      std::string &outbox = open->connection.outbox_;
      while (!gone && !outbox.empty()) {
        const long sent = open->socket.send(outbox);
        if (sent < 0)
          gone = true;
        else if (sent == 0)
          break; // (full: when it's writable again)
        else {
          attached->sent += static_cast<std::uint64_t>(sent);
          outbox.erase(0, static_cast<std::size_t>(sent));
        }
      }
      if (gone || (open->connection.closing_ && outbox.empty())) {
        service.disconnected(open->connection);
        open->socket.close();
      }
    }
    const auto before = attached->open.size();
    std::erase_if(attached->open, [](const auto &open) { return !open->socket.valid(); });
    if (!attached->listens() && before > 0 && attached->open.empty()) {
      attached->state = "disconnected";
      attached->retryAt = std::chrono::steady_clock::now() + kRetry;
    }
  }

  std::vector<ServiceState> states;
  for (const auto &attached : attached_) {
    const auto &e = attached->endpoint;
    const std::uint16_t port = attached->listening.valid() ? attached->listening.port() : e.port;
    states.push_back({.name = attached->service->name(),
                      .where = e.host.empty() ? "port " + std::to_string(port)
                                              : e.host + ":" + std::to_string(port),
                      .port = port,
                      .state = attached->state,
                      .connections = static_cast<unsigned>(attached->open.size()),
                      .sent = attached->sent,
                      .received = attached->received});
  }
  std::lock_guard lock(mutex_);
  states_ = std::move(states);
}

} // namespace ScratchPadd::Network
