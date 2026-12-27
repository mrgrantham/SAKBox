// Sockets.hpp - TCP and UDP sockets the same on every platform ScratchPadd
// networks on: POSIX (macOS, Linux), Winsock (Windows) and the 3DS's soc.
// Not on a DS (a DS Lite can't join a WPA2 network). Plain C++, for
// NetworkPadd's I/O loop and anyone else.
//
//   std::string error;
//   if (!Network::start(error)) ...                  // the 3DS's soc, Winsock
//   Network::Socket server = Network::Socket::listenTcp(5006, error);
//   Network::Socket client = Network::Socket::connectTcp("192.168.4.25", 5006, error);
//   Network::Socket beacon = Network::Socket::udp(5008, error);  // (broadcasts heard, and sent)
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// No sockets on a DS (a DS Lite can't join a WPA2 network), or on the web
// (emscripten has no POSIX sockets; the log's network serve and the remote
// controls are off there, as on a DS).
#if defined(__NDS__) || defined(__EMSCRIPTEN__)
#define SCRATCHPADD_HAS_NETWORK 0
#else
#define SCRATCHPADD_HAS_NETWORK 1
#endif

namespace ScratchPadd::Network {

// Starts the platform's network, once for the app's life (the 3DS's soc,
// which takes a buffer of its own; Winsock). False, with `error`, if there's
// no network (Wi-Fi off, or a DS).
bool start(std::string &error);

// This device's address on its network ("192.168.4.25"), as others nearby
// reach it: the Wi-Fi's or LAN's, not a VPN's (nearbyAddress); "127.0.0.1"
// if it has no other
std::string deviceAddress();

// One of this device's networks: its address and netmask (host order),
// and its broadcast address, if it has one (a Wi-Fi or a LAN; a VPN's
// tunnel has none)
struct LocalNetwork {
  std::uint32_t address = 0, netmask = 0;
  std::optional<std::uint32_t> broadcast;
};

// deviceAddress()'s choice, of the address this device sends to the
// outside from (`routed`, if it knows one) and its networks: `routed` if
// it's on a network with a broadcast address; else the first such
// network's own (a VPN takes the outside's route, but nobody nearby
// reaches its address, while broadcasts go out on the Wi-Fi or LAN); else
// `routed`; else "127.0.0.1"
std::string nearbyAddress(std::optional<std::uint32_t> routed,
                          const std::vector<LocalNetwork> &networks);

// This device's networks, a line each for a log: address, netmask and
// broadcast address (a 3DS's one as soc's SOCU_GetIPInfo gives it, or what
// it returned instead); on Windows, none
std::vector<std::string> describeNetworks();

// Where a broadcast to every device on this device's networks goes: each
// network's own broadcast address ("192.168.4.255"), from its address and
// netmask (a Mac or Linux: every network that's up; a 3DS: its one, from
// soc's SOCU_GetIPInfo, as its soc may not send to 255.255.255.255); on
// Windows, or where none is found, 255.255.255.255. Empty without a network
std::vector<std::string> broadcastAddresses();

// Whether `host` is a dotted address ("192.168.4.25"), so there's no name to
// look up
bool isAddress(const std::string &host);
// The dotted address of `host`, a name or a dotted address already; "", with
// `error`, if there's none. It waits for the system's answer, which can take
// half a minute for a name nobody answers to
std::string lookUp(const std::string &host, std::string &error);

// Why a port can't be listened on, for an app to say in words of its own (the
// error's are the system's)
enum class ListenProblem : std::uint8_t {
  None,
  PortInUse, // something else listens on it
  NoNetwork, // this device has none (a 3DS's Wi-Fi off)
  Other,     // (the error says)
};

class Socket {
public:
#if defined(_WIN32)
  using Handle = std::uintptr_t; // (Winsock's SOCKET)
#else
  using Handle = int;
#endif
  static constexpr Handle kNone = static_cast<Handle>(-1);

  Socket() = default;
  ~Socket();
  Socket(Socket &&other) noexcept;
  Socket &operator=(Socket &&other) noexcept;
  Socket(const Socket &) = delete;
  Socket &operator=(const Socket &) = delete;

  // A TCP socket listening on `port` (0: any free one, port() says which),
  // on every address; or an invalid one, with `error` (and `why`, which a
  // listening one has as None)
  static Socket listenTcp(std::uint16_t port, std::string &error, ListenProblem *why = nullptr);
  // A TCP connection to `host` (a dotted address or a name) on `port`. With
  // `pending`, it doesn't wait: the connection is started, and *pending says
  // whether it's still on its way (the socket becomes writable when it's
  // made or has failed: then finishConnecting()). Without, it waits for it
  // (up to kConnectWait).
  static Socket connectTcp(const std::string &host, std::uint16_t port, std::string &error,
                           bool *pending = nullptr);
  static constexpr int kConnectWait = 5000; // ms
  // A started connection that's become writable: whether it was made, or
  // `error` why not
  bool finishConnecting(std::string &error) const;
  // A UDP socket this device can send to itself, to wake a poll() with
  // (poke()): on 127.0.0.1 where there's a loopback, any free port; on a
  // 3DS, which has none (binding 127.0.0.1 is "Invalid argument" there), on
  // its own address, the first free port from kWakePorts
  static Socket wakeUdp(std::string &error);
  static constexpr std::uint16_t kWakePorts = 5100; // (to 5199)
  // A UDP socket for broadcasts, that doesn't wait: on `port` on every
  // address, shared with other sockets on this device that ask for the
  // same (several apps on one computer hearing the same broadcasts:
  // SO_REUSEADDR, and SO_REUSEPORT where there is one); or with no port,
  // for sending only (the system picks one as it sends). Allowed to send
  // to a broadcast address (SO_BROADCAST; a 3DS's soc needs none)
  static Socket udp(std::optional<std::uint16_t> port, std::string &error);

  bool valid() const { return handle_ != kNone; }
  Handle handle() const { return handle_; }
  // The port it's bound to
  std::uint16_t port() const;

  // The next connection waiting on a listening socket (invalid if none).
  // A connection, accepted or made, sends each small write at once
  // (TCP_NODELAY: Nagle's algorithm off), as sendsAtOnce() says
  Socket accept() const;
  bool sendsAtOnce() const;
  // Sends what it can of `bytes` without waiting: how many went, 0 if it
  // would have waited, -1 if the connection's gone
  long send(std::span<const char> bytes) const;
  // Receives what's there into `into`: how many came, 0 if the other side
  // closed, -1 if nothing's there (it would have waited) or it failed
  // (wouldBlock() says which)
  long receive(std::span<char> into) const;
  static bool wouldBlock();
  // A UDP socket's: sends `bytes` as one datagram to address:port (a
  // dotted address), false with `error` if it can't
  bool sendTo(const std::string &address, std::uint16_t port, std::span<const char> bytes,
              std::string &error) const;
  // Receives one datagram into `into` (one longer is cut to fit), and the
  // dotted address it came from: how many bytes came, -1 if none is there
  long receiveFrom(std::span<char> into, std::string &from) const;
  // Sends a byte to its own port (a wake socket's poke)
  void poke() const;
  // Doesn't wait: send and receive return at once
  void setNonBlocking() const;
  // Whether it doesn't wait, as the system says (nothing on Windows, which
  // can't say)
  std::optional<bool> nonBlocking() const;
  void close();

private:
  explicit Socket(Handle handle) : handle_(handle) {}
  Handle handle_ = kNone;
};

// Waits up to `milliseconds` (-1: as long as it takes) for any of `sockets`
// to be readable, or writable where `wantWrite` says so; `readable` and
// `writable` say which are (each as long as `sockets`). False on failure.
bool waitForAny(const std::vector<Socket::Handle> &sockets, const std::vector<bool> &wantWrite,
                int milliseconds, std::vector<bool> &readable, std::vector<bool> &writable);

} // namespace ScratchPadd::Network
