// The web's sockets, in place of the POSIX one's (Sockets.cpp). Emscripten has
// no POSIX sockets of its own -- but its WebSocket proxy (the build's
// --proxy-to-server; docs/research/web-scratchpad.md) bridges the whole POSIX
// socket API to a real server on the host: a socket call crosses to the proxy
// over the page's WebSocket, so the same Sockets.cpp surface the desktops use
// (Network::start, Socket, waitForAny) would run on the web with the proxy up.
//
// The proxy is a *runtime* server, though: a smoke run (the test harness, no
// proxy up) has no network to bridge to. So this surface is non-blocking and
// degrades to "no peers" -- the loop (LoopWeb.cpp) starts and pumps on the web
// with nothing to connect to, exactly as a desktop's loop does before its first
// connection -- and with the proxy up, the same calls would drain real
// connections. The cleanest web abstraction is the browser's own: a single
// thread, driven by the page's requestAnimationFrame loop (the pump), not a
// worker thread the loop blocks in. That's why LoopWeb.cpp pumps, and why there
// are no blocking calls here.
//
// A UDP wake socket (the native loop's self-pipe, a poke on 127.0.0.1) is the
// one thing the proxy can't bridge -- a loopback to the proxy host's 127.0.0.1
// is not the device's own -- so the web loop has no waker: the frame loop that
// pumps it is the wake, and wakerProblem() says so. deviceAddress() is the
// loopback: the device's own address on the proxy network is a proxy-side
// mapping, out of scope here (the doc's recorded open question).

#include <ScratchPadd/Network/Sockets.hpp>

#include <string>
#include <utility>

namespace ScratchPadd::Network {

// The web's network is the proxy: it's "up" when the page runs through the
// proxy server, and the loop can start without it (to pump a no-peer pass).
bool start(std::string &error) {
  return true;
}

// The loopback: on the web, this device is reached through the proxy, whose
// address is a proxy-side mapping not in scope here.
std::string deviceAddress() {
  return "127.0.0.1";
}

// A socket is a handle the proxy would own; on a smoke run there are none, so a
// socket is invalid and its operations find nothing (the "no peers" a desktop's
// loop runs until its first connection)
Socket::~Socket() {}
Socket::Socket(Socket &&other) noexcept : handle_(std::exchange(other.handle_, kNone)) {}
Socket &Socket::operator=(Socket &&other) noexcept {
  if (this != &other)
    handle_ = std::exchange(other.handle_, kNone);
  return *this;
}

// No listening socket on a smoke run: the proxy isn't up, so the loop runs with
// nothing to accept on -- its "not listening" state, reported as the error
Socket Socket::listenTcp(std::uint16_t, std::string &error) {
  error = "the web's network proxy isn't up";
  return {};
}

// No outgoing connection on a smoke run: nothing to connect to
Socket Socket::connectTcp(const std::string &, std::uint16_t, std::string &error, bool *pending) {
  error = "the web's network proxy isn't up";
  if (pending)
    *pending = false;
  return {};
}

// A started connection can't be finished on a smoke run (there was nothing to
// connect to)
bool Socket::finishConnecting(std::string &error) const {
  error = "no connection to finish";
  return false;
}

// No UDP wake socket on the web: a poke on 127.0.0.1 isn't the proxy's, so the
// loop has no waker -- the frame loop that pumps it is the wake instead
Socket Socket::wakeUdp(std::string &error) {
  error = "no wake socket on the web (the frame loop is the wake)";
  return {};
}

std::uint16_t Socket::port() const {
  return 0;
}

// No connection to accept, on a smoke run
Socket Socket::accept() const {
  return {};
}

// The proxy's sends go all at once (a WebSocket frame is a whole message)
bool Socket::sendsAtOnce() const {
  return true;
}

// Nothing's sent: there's no connection to send on (the proxy isn't up)
long Socket::send(std::span<const char>) const {
  return 0;
}

// Nothing's received: nothing's on the wire on a smoke run
long Socket::receive(std::span<char>) const {
  return 0;
}

// receive() returned 0 (nothing there), so the loop's "gone or would-block?"
// test reads would-block -- the connection's idle, not closed
bool Socket::wouldBlock() {
  return true;
}

// A wake poke: nothing to poke (no wake socket)
void Socket::poke() const {}

// A no-op on the web: the proxy's sockets are non-blocking to start with
void Socket::setNonBlocking() const {}

void Socket::close() {
  handle_ = kNone;
}

// Waits no time at all: the web's loop pumps it from the frame loop, so it
// never blocks (the proxy bridges a real poll() to the host only when it's up)
bool waitForAny(const std::vector<Socket::Handle> &, const std::vector<bool> &, int,
                std::vector<bool> &readable, std::vector<bool> &writable) {
  return false;
}

} // namespace ScratchPadd::Network
