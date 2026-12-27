#include <ScratchPadd/Network/Loop.hpp>

#if SCRATCHPADD_HAS_NETWORK

#include <algorithm>
#include <array>
#include <system_error>
#include <utility>

using namespace std::chrono_literals;

namespace ScratchPadd::Network {

// A connection and its socket
struct Loop::Open {
  Socket socket;
  Connection connection;
};

// A name being looked up. Its thread holds on to it too, as a lookup can't be
// cut short: it may finish when the loop, or the service, has gone
struct Loop::Lookup {
  std::string address, error; // what it found, once it's done
  std::atomic<bool> done = false;
};

// A service the loop runs: its listening socket or outgoing connection, its
// connections, and what it's done
struct Loop::Attached {
  Service *service;
  Service::Endpoint endpoint;
  Socket listening;                                 // (listening services)
  std::shared_ptr<Lookup> lookup;                   // (connecting services: its host's name)
  Socket connecting;                                // (connecting services: on its way)
  std::vector<std::unique_ptr<Open>> open;          // its connections
  std::chrono::steady_clock::time_point retryAt{};  // (the next try, after one that failed)
  std::chrono::steady_clock::time_point acceptAt{}; // (none accepted before: the last try failed)
  std::string state;
  std::uint64_t sent = 0, received = 0;
  bool listens() const { return endpoint.host.empty(); }
  // Neither listening, connected nor on its way to it: to be tried again
  bool down() const {
    return listens() ? !listening.valid() : open.empty() && !connecting.valid() && !lookup;
  }
  void notConnected(const std::string &why) {
    state = "not connected: " + why;
    retryAt = std::chrono::steady_clock::now() + kRetry;
  }
  // Whether its listening socket is asked for connections now
  bool accepts(std::chrono::steady_clock::time_point now) const {
    return listening.valid() && now >= acceptAt;
  }
};

Loop::Loop(bool wakeSocket, LookUp lookUp, OnAThread onAThread)
    : wakeSocket_(wakeSocket), lookUp_(lookUp ? std::move(lookUp) : Network::lookUp),
      onAThread_(onAThread ? std::move(onAThread) : [](const std::function<void()> &look) {
        std::thread(look).detach();
      }) {}
Loop::~Loop() { stop(); }

bool Loop::start(std::string &error) {
  if (running())
    return true;
  if (!Network::start(error))
    return false;
  // (without a wake socket it still runs, looking for work every
  // kWithoutWaker instead of being woken)
  std::string why;
  std::lock_guard lock(mutex_);
  if (wakeSocket_)
    waker_ = Socket::wakeUdp(why);
  else
    why = "none asked for";
  wakerProblem_ = waker_.valid() ? "" : why;
  stopping_ = stopped_ = false;
  thread_ = std::thread([this] { run(); });
  loopThread_ = thread_.get_id();
  return true;
}

void Loop::stop() {
  if (!running())
    return;
  stopping_ = true;
  wake();
  thread_.join();
  std::lock_guard lock(mutex_); // (attach() and detach() may be ringing it)
  waker_.close();
}

void Loop::attach(Service *service) {
  std::lock_guard lock(mutex_);
  std::erase(toDetach_, service);
  toAttach_.push_back(service);
  wake();
}

void Loop::detach(Service *service) {
  std::unique_lock lock(mutex_);
  std::erase(toAttach_, service);
  if (stopped_)
    return; // (it has let go of them all)
  toDetach_.push_back(service);
  if (std::this_thread::get_id() == loopThread_)
    return; // (in a callback: it lets go when the callback returns)
  wake();
  letGo_.wait(lock,
              [&] { return stopped_ || std::ranges::find(toDetach_, service) == toDetach_.end(); });
}

std::vector<Loop::ServiceState> Loop::states() const {
  std::lock_guard lock(mutex_);
  return states_;
}

void Loop::wake() const {
  if (waker_.valid())
    waker_.poke();
}

void Loop::open(Attached &attached) {
  std::string error;
  if (attached.listens()) {
    // (a port in use may be let go: another app's, quit since)
    ListenProblem why = ListenProblem::None;
    attached.listening = Socket::listenTcp(attached.endpoint.port, error, &why);
    const bool open = attached.listening.valid();
    if (!open)
      attached.retryAt = std::chrono::steady_clock::now() + kRetry;
    if (const std::string state = open ? "listening" : error; state != attached.state) {
      attached.state = state;
      attached.service->listening(why, open ? "" : error);
    }
    return;
  }
  // An outgoing connection: a dotted address at once, a name once it's found
  if (isAddress(attached.endpoint.host))
    connect(attached, attached.endpoint.host);
  else
    lookUp(attached);
}

// Looks up an attached service's host on a thread of its own: the loop has
// others to serve, and a name nobody answers to can take half a minute
void Loop::lookUp(Attached &attached) {
  const std::string &name = attached.endpoint.host;
  attached.state = "looking up " + name;
  attached.lookup = std::make_shared<Lookup>();
  const auto look = [found = attached.lookup, host = name, lookUp = lookUp_] {
    found->address = lookUp(host, found->error);
    found->done = true;
  };
#if defined(__3DS__)
  look(); // (here: a thread left behind as the app ends would still be using its soc)
#else
  try {
    onAThread_(look);
  } catch (const std::system_error &none) { // (as many threads as the system allows)
    attached.lookup = nullptr;
    attached.notConnected("can't look up " + name + ": " + none.what());
  }
#endif
}

// What a lookup found
void Loop::lookedUp(Attached &attached) {
  const std::shared_ptr<Lookup> found = std::exchange(attached.lookup, nullptr);
  if (found->address.empty())
    attached.notConnected(found->error);
  else
    connect(attached, found->address);
}

// Started now, waited for with the other sockets (connected()), and tried
// again kRetry after it fails (the other side may not be there yet)
void Loop::connect(Attached &attached, const std::string &address) {
  std::string error;
  bool pending = false;
  Socket socket = Socket::connectTcp(address, attached.endpoint.port, error, &pending);
  if (!socket.valid()) {
    attached.notConnected(error);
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
    detach = toDetach_; // (they stay there until they're let go of)
  }
  for (Service *service : detach) {
    auto found = std::ranges::find_if(
        attached_, [&](const auto &attached) { return attached->service == service; });
    if (found != attached_.end()) {
      letGo(**found);
      attached_.erase(found);
    }
  }
  if (!detach.empty()) {
    std::lock_guard lock(mutex_);
    std::erase_if(toDetach_, [&](Service *service) {
      return std::ranges::find(detach, service) != detach.end();
    });
    letGo_.notify_all();
  }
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

void Loop::run() {
  std::array<char, 4096> chunk;
  while (!stopping_) {
    applyRequests();
    const auto now = std::chrono::steady_clock::now();
    for (auto &attached : attached_) {
      if (attached->lookup && attached->lookup->done)
        lookedUp(*attached);
      else if (attached->down() && now >= attached->retryAt)
        open(*attached); // (again)
      for (auto &open : attached->open)
        attached->service->pump(open->connection); // anything new to send
    }

    // Every socket: the waker first, then each service's listening socket
    // and connections
    // (the waker first, if there is one)
    std::vector<Socket::Handle> sockets;
    std::vector<bool> wantWrite;
    // A second at most (outgoing connections are retried, and the states
    // kept up to date); without a waker, kWithoutWaker, to see new work
    std::chrono::milliseconds wait = waker_.valid() ? 1000ms : kWithoutWaker;
    if (waker_.valid()) {
      sockets.push_back(waker_.handle());
      wantWrite.push_back(false);
    }
    for (auto &attached : attached_) {
      if (now < attached->acceptAt) // (its port left alone for a little)
        wait = std::min(wait, kAcceptRest);
      if (attached->lookup) // (nothing wakes the loop for it: its thread may outlive it)
        wait = std::min(wait, kWithoutWaker);
      if (attached->accepts(now)) {
        sockets.push_back(attached->listening.handle());
        wantWrite.push_back(false);
      }
      if (attached->connecting.valid()) { // (writable once made, or failed)
        sockets.push_back(attached->connecting.handle());
        wantWrite.push_back(true);
      }
      for (auto &open : attached->open) {
        sockets.push_back(open->socket.handle());
        wantWrite.push_back(!open->connection.unsent().empty());
      }
    }
    std::vector<bool> readable, writable;
    if (sockets.empty()) {
      std::this_thread::sleep_for(wait); // (WSAPoll takes no empty list)
      continue;
    }
    if (!waitForAny(sockets, wantWrite, static_cast<int>(wait.count()), readable, writable))
      continue;
    std::size_t at = 0;
    if (waker_.valid() && readable[at++])
      while (waker_.receive(chunk) > 0) {
      } // (the pokes drained)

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
            attached->notConnected(error);
          }
        }
      }
      if (attached->accepts(now)) {
        if (readable[at++]) {
          for (Socket socket = attached->listening.accept(); socket.valid();
               socket = attached->listening.accept()) {
            if (attached->open.size() >= Service::kMostConnections)
              continue; // (closed as it goes)
            auto open =
                std::make_unique<Open>(Open{std::move(socket), Connection(nextConnection_++)});
            service.connected(open->connection);
            service.pump(open->connection);
            attached->open.push_back(std::move(open));
          }
          // (out of handles, say: Linux keeps whoever's waiting, so asking
          // again at once would only fail again, round and round)
          if (!Socket::wouldBlock())
            attached->acceptAt = std::chrono::steady_clock::now() + kAcceptRest;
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
            if (!open->connection.closing_)
              service.received(open->connection,
                               std::string_view(chunk.data(), static_cast<std::size_t>(got)));
            service.pump(open->connection);
          } else if (got == 0 || !Socket::wouldBlock()) {
            gone = true;
          }
        }
        Connection &connection = open->connection;
        while (!gone && !connection.unsent().empty()) {
          const long sent = open->socket.send(connection.unsent());
          if (sent < 0)
            gone = true;
          else if (sent == 0)
            break; // (full: when it's writable again)
          else {
            attached->sent += static_cast<std::uint64_t>(sent);
            connection.sent(static_cast<std::size_t>(sent));
          }
        }
        // (or its other side has stopped reading)
        gone = gone || connection.unsent().size() > Connection::kMostUnsent;
        if (gone || (connection.closing_ && connection.unsent().empty())) {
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
  for (auto &attached : attached_)
    letGo(*attached);
  attached_.clear();
  std::lock_guard lock(mutex_);
  toDetach_.clear();
  stopped_ = true;
  letGo_.notify_all();
}

} // namespace ScratchPadd::Network

#else // a DS or the web: no network, a loop that does nothing

namespace ScratchPadd::Network {
struct Loop::Attached {};
Loop::Loop(bool wakeSocket, LookUp lookUp, OnAThread onAThread)
    : wakeSocket_(wakeSocket), lookUp_(std::move(lookUp)), onAThread_(std::move(onAThread)) {}
Loop::~Loop() = default;
bool Loop::start(std::string &error) {
  error = "no network on a DS or the web";
  return false;
}
void Loop::stop() {}
void Loop::attach(Service *) {}
void Loop::detach(Service *) {}
std::vector<Loop::ServiceState> Loop::states() const { return {}; }
} // namespace ScratchPadd::Network

#endif // SCRATCHPADD_HAS_NETWORK
