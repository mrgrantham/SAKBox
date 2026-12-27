#include <ScratchPadd/Network/Sockets.hpp>

#if SCRATCHPADD_HAS_NETWORK

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <utility>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#if defined(__3DS__)
#include <3ds.h>

#include <malloc.h>
#elif !defined(_WIN32)
#include <ifaddrs.h>
#include <net/if.h>
#endif

namespace ScratchPadd::Network {

namespace {

#if defined(_WIN32)
using Length = int;
int lastError() { return WSAGetLastError(); }
void closeHandle(Socket::Handle handle) { ::closesocket(static_cast<SOCKET>(handle)); }
#else
using Length = socklen_t;
int lastError() { return errno; }
void closeHandle(Socket::Handle handle) { ::close(handle); }
#endif

std::string describeError(int code) {
#if defined(_WIN32)
  return "socket error " + std::to_string(code);
#else
  return std::strerror(code);
#endif
}

// What an error means to someone listening on a port. (Windows' WSAEACCES isn't
// taken for one in use: it's given for a port Windows keeps back, too)
ListenProblem listenProblemOf(int code) {
#if defined(_WIN32)
  constexpr int kInUse = WSAEADDRINUSE, kNetworkDown = WSAENETDOWN;
#else
  constexpr int kInUse = EADDRINUSE, kNetworkDown = ENETDOWN;
#endif
  if (code == kInUse)
    return ListenProblem::PortInUse;
  return code == kNetworkDown ? ListenProblem::NoNetwork : ListenProblem::Other;
}

// (Winsock's SOCKET, or a file descriptor, as the platform's call takes it)
auto native(Socket::Handle handle) {
#if defined(_WIN32)
  return static_cast<SOCKET>(handle);
#else
  return handle;
#endif
}

// A TCP connection, accepted or made: a closed reader is an error, not a
// signal (SO_NOSIGPIPE, where there is one); and each small write goes at
// once (TCP_NODELAY), not held back while earlier bytes are unacknowledged
// (Nagle's algorithm, up to half a second: a move, then the dealer's draw
// straight after it). The loop already sends all a pass has for a
// connection in one write, so holding back gathers nothing more. Every
// platform has it; the 3DS's soc too (libctru's netinet/tcp.h, at SOL_TCP,
// which is IPPROTO_TCP's 6).
void prepareConnection(Socket::Handle handle) {
  int yes = 1;
#if defined(SO_NOSIGPIPE)
  ::setsockopt(native(handle), SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
  ::setsockopt(native(handle), IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&yes),
               sizeof yes);
}

sockaddr_in addressOf(std::uint32_t hostOrder, std::uint16_t port) {
  sockaddr_in at{};
  at.sin_family = AF_INET;
  at.sin_port = htons(port);
  at.sin_addr.s_addr = htonl(hostOrder);
  return at;
}

// An address as text, "192.168.4.25" (written here: the 3DS's soc has no
// inet_ntop)
std::string dotted(std::uint32_t host) {
  return std::to_string(host >> 24) + "." + std::to_string((host >> 16) & 0xFF) + "." +
         std::to_string((host >> 8) & 0xFF) + "." + std::to_string(host & 0xFF);
}
std::string dotted(in_addr address) { return dotted(ntohl(address.s_addr)); }

#if !defined(__3DS__) && !defined(_WIN32)
// Each network that's up, the loopback left out (a Mac's or Linux's)
std::vector<LocalNetwork> localNetworks() {
  std::vector<LocalNetwork> found;
  ifaddrs *networks = nullptr;
  if (::getifaddrs(&networks) != 0)
    return found;
  const auto hostOrder = [](const sockaddr *at) {
    return ntohl(reinterpret_cast<const sockaddr_in *>(at)->sin_addr.s_addr);
  };
  for (const ifaddrs *network = networks; network; network = network->ifa_next) {
    const unsigned flags = network->ifa_flags;
    if (!network->ifa_addr || network->ifa_addr->sa_family != AF_INET || (flags & IFF_UP) == 0 ||
        (flags & IFF_LOOPBACK) != 0)
      continue;
    LocalNetwork one{.address = hostOrder(network->ifa_addr),
                     .netmask = network->ifa_netmask ? hostOrder(network->ifa_netmask) : 0};
    if ((flags & IFF_BROADCAST) != 0 && network->ifa_broadaddr)
      one.broadcast = hostOrder(network->ifa_broadaddr);
    found.push_back(one);
  }
  ::freeifaddrs(networks);
  return found;
}
#endif

} // namespace

bool start(std::string &error) {
#if defined(__3DS__)
  // soc needs a buffer of its own, page-aligned, for the app's life
  static const Result started = [] {
    constexpr std::size_t kSize = 0x100000;
    void *buffer = memalign(0x1000, kSize);
    return buffer ? socInit(static_cast<u32 *>(buffer), kSize) : -1;
  }();
  if (R_FAILED(started))
    error = "no network (Wi-Fi off?)";
  return R_SUCCEEDED(started);
#elif defined(_WIN32)
  static const int started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data);
  }();
  if (started != 0)
    error = "Winsock didn't start (" + std::to_string(started) + ")";
  return started == 0;
#else
  (void)error;
  return true;
#endif
}

std::string deviceAddress() {
#if defined(__3DS__)
  in_addr ip{};
  ip.s_addr = static_cast<in_addr_t>(gethostid()); // (the 3DS's, in network order)
  return inet_ntoa(ip);
#else
  // The address this device would send to the outside from: a UDP socket
  // "connected" to an outside address (nothing is sent) knows it. With a
  // VPN on, that's the VPN's, so the networks have their say
  std::string error;
  if (!start(error))
    return "127.0.0.1";
  std::optional<std::uint32_t> routed;
  const auto handle = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (handle < 0)
    return "127.0.0.1"; // (no socket: the loopback, as when there's no network)
  sockaddr_in outside = addressOf(0x08080808, 53); // (8.8.8.8: any outside address)
  if (::connect(handle, reinterpret_cast<sockaddr *>(&outside), sizeof outside) == 0) {
    sockaddr_in local{};
    Length size = sizeof local;
    if (::getsockname(handle, reinterpret_cast<sockaddr *>(&local), &size) == 0)
      routed = ntohl(local.sin_addr.s_addr);
  }
  closeHandle(static_cast<Socket::Handle>(handle));
#if defined(_WIN32)
  return nearbyAddress(routed, {}); // (its networks not listed: the route's)
#else
  return nearbyAddress(routed, localNetworks());
#endif
#endif
}

std::string nearbyAddress(std::optional<std::uint32_t> routed,
                          const std::vector<LocalNetwork> &networks) {
  const auto on = [](const LocalNetwork &network, std::uint32_t address) {
    return network.netmask != 0 &&
           (network.address & network.netmask) == (address & network.netmask);
  };
  if (routed && std::ranges::any_of(networks, [&](const LocalNetwork &network) {
        return network.broadcast && on(network, *routed);
      }))
    return dotted(*routed);
  const auto broadcasting = std::ranges::find_if(
      networks, [](const LocalNetwork &network) { return network.broadcast.has_value(); });
  if (broadcasting != networks.end())
    return dotted(broadcasting->address);
  return routed ? dotted(*routed) : "127.0.0.1";
}

std::vector<std::string> describeNetworks() {
  std::string error;
  if (!start(error))
    return {error};
  std::vector<std::string> lines;
#if defined(__3DS__)
  in_addr ip{}, netmask{}, broadcast{};
  const int result = SOCU_GetIPInfo(&ip, &netmask, &broadcast);
  if (result != 0)
    lines.push_back("SOCU_GetIPInfo returned " + std::to_string(result));
  else
    lines.push_back("SOCU_GetIPInfo: " + dotted(ip) + ", netmask " + dotted(netmask) +
                    ", broadcast " + dotted(broadcast));
  in_addr host{};
  host.s_addr = static_cast<in_addr_t>(gethostid());
  lines.push_back("gethostid: " + dotted(host));
#elif !defined(_WIN32)
  for (const LocalNetwork &network : localNetworks())
    lines.push_back(dotted(network.address) + ", netmask " + dotted(network.netmask) +
                    (network.broadcast ? ", broadcast " + dotted(*network.broadcast)
                                       : std::string(", no broadcast")));
#endif
  return lines;
}

std::vector<std::string> broadcastAddresses() {
  std::string error;
  if (!start(error))
    return {};
  std::vector<std::string> addresses;
#if defined(__3DS__)
  // Its one network's, from its address and netmask (soc may refuse
  // 255.255.255.255)
  in_addr ip{}, netmask{}, broadcast{};
  if (SOCU_GetIPInfo(&ip, &netmask, &broadcast) == 0 && broadcast.s_addr != 0)
    addresses.push_back(dotted(broadcast));
#elif !defined(_WIN32)
  // Each network that's up and can broadcast, the loopback left out: a Mac
  // won't send to 255.255.255.255 from a socket on every address ("Can't
  // assign requested address"), and on a Mac with several networks (a
  // virtual machine's too), each is reached
  for (const LocalNetwork &network : localNetworks()) {
    if (!network.broadcast)
      continue;
    const std::string address = dotted(*network.broadcast);
    if (std::ranges::find(addresses, address) == addresses.end())
      addresses.push_back(address);
  }
#endif
  if (addresses.empty())
    addresses.push_back("255.255.255.255");
  return addresses;
}

Socket::~Socket() { close(); }

bool isAddress(const std::string &host) {
  in_addr at{};
  return ::inet_pton(AF_INET, host.c_str(), &at) == 1;
}

std::string lookUp(const std::string &host, std::string &error) {
  if (isAddress(host))
    return host;
  if (!start(error))
    return {};
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo *found = nullptr;
  if (::getaddrinfo(host.c_str(), nullptr, &hints, &found) != 0 || !found) {
    error = "can't find " + host;
    return {};
  }
  const std::string address = dotted(reinterpret_cast<sockaddr_in *>(found->ai_addr)->sin_addr);
  ::freeaddrinfo(found);
  return address;
}

Socket::Socket(Socket &&other) noexcept : handle_(std::exchange(other.handle_, kNone)) {}

Socket &Socket::operator=(Socket &&other) noexcept {
  if (this != &other) {
    close();
    handle_ = std::exchange(other.handle_, kNone);
  }
  return *this;
}

void Socket::close() {
  if (handle_ != kNone)
    closeHandle(std::exchange(handle_, kNone));
}

Socket Socket::listenTcp(std::uint16_t port, std::string &error, ListenProblem *why) {
  const auto say = [why](ListenProblem problem) {
    if (why)
      *why = problem;
  };
  if (!start(error)) {
    say(ListenProblem::NoNetwork);
    return {};
  }
  Socket socket(static_cast<Handle>(::socket(AF_INET, SOCK_STREAM, 0)));
  if (!socket.valid()) {
    const int code = lastError();
    error = "no socket: " + describeError(code);
    say(listenProblemOf(code));
    return {};
  }
  int yes = 1;
#if defined(_WIN32)
  // On Windows SO_REUSEADDR would let this take a port another socket is
  // already listening on; SO_EXCLUSIVEADDRUSE refuses that (and Windows
  // reuses a port whose last connection is still closing anyway)
  ::setsockopt(native(socket.handle_), SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
               reinterpret_cast<const char *>(&yes), sizeof yes);
#else
  // Reuse a port whose last connection is still closing (TIME_WAIT); a
  // port another socket listens on is still refused
  ::setsockopt(native(socket.handle_), SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char *>(&yes), sizeof yes);
#endif
#if defined(SO_NOSIGPIPE)
  ::setsockopt(socket.handle_, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
  sockaddr_in at = addressOf(INADDR_ANY, port);
  if (::bind(native(socket.handle_), reinterpret_cast<sockaddr *>(&at), sizeof at) != 0 ||
      ::listen(native(socket.handle_), 4) != 0) {
    const int code = lastError();
    error = "port " + std::to_string(port) + ": " + describeError(code);
    say(listenProblemOf(code));
    return {};
  }
  say(ListenProblem::None);
  socket.setNonBlocking();
  return socket;
}

Socket Socket::connectTcp(const std::string &host, std::uint16_t port, std::string &error,
                          bool *pending) {
  if (!start(error))
    return {};
  const std::string address = lookUp(host, error);
  if (address.empty())
    return {};
  sockaddr_in at = addressOf(0, port);
  ::inet_pton(AF_INET, address.c_str(), &at.sin_addr);
  Socket socket(static_cast<Handle>(::socket(AF_INET, SOCK_STREAM, 0)));
  if (!socket.valid()) {
    error = "no socket: " + describeError(lastError());
    return {};
  }
  prepareConnection(socket.handle_);
  // Started without waiting (a refused connection takes Windows 2 s to give
  // up on, an unreachable address longer, and the loop mustn't wait), then
  // waited for here only if the caller wants that
  socket.setNonBlocking();
  const std::string where = host + ":" + std::to_string(port);
  if (::connect(native(socket.handle_), reinterpret_cast<sockaddr *>(&at), sizeof at) == 0) {
    if (pending)
      *pending = false;
    return socket;
  }
#if defined(_WIN32)
  const bool started = lastError() == WSAEWOULDBLOCK;
#else
  const bool started = lastError() == EINPROGRESS;
#endif
  if (!started) {
    error = where + ": " + describeError(lastError());
    return {};
  }
  if (pending) {
    *pending = true;
    return socket;
  }
  std::vector<bool> readable, writable;
  if (!waitForAny({socket.handle_}, {true}, kConnectWait, readable, writable) ||
      !(readable[0] || writable[0])) {
    error = where + ": no answer";
    return {};
  }
  std::string why;
  if (!socket.finishConnecting(why)) {
    error = where + ": " + why;
    return {};
  }
  return socket;
}

bool Socket::finishConnecting(std::string &error) const {
  int failure = 0;
  Length size = sizeof failure;
  if (::getsockopt(native(handle_), SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&failure),
                   &size) != 0)
    failure = lastError();
  if (failure != 0)
    error = describeError(failure);
  return failure == 0;
}

Socket Socket::wakeUdp(std::string &error) {
  if (!start(error))
    return {};
  Socket socket(static_cast<Handle>(::socket(AF_INET, SOCK_DGRAM, 0)));
  if (!socket.valid()) {
    error = "no wake socket: " + describeError(lastError());
    return {};
  }
#if defined(__3DS__)
  // Its own address (it has no loopback), and a port of its own choosing
  // (it may not pick one)
  bool bound = false;
  for (std::uint16_t port = kWakePorts; port < kWakePorts + 100 && !bound; ++port) {
    sockaddr_in at = addressOf(INADDR_ANY, port);
    bound = ::bind(native(socket.handle_), reinterpret_cast<sockaddr *>(&at), sizeof at) == 0;
  }
#else
  sockaddr_in at = addressOf(INADDR_LOOPBACK, 0);
  const bool bound =
      ::bind(native(socket.handle_), reinterpret_cast<sockaddr *>(&at), sizeof at) == 0;
#endif
  if (!bound) {
    error = "no wake socket: " + describeError(lastError());
    return {};
  }
  socket.setNonBlocking();
  return socket;
}

Socket Socket::udp(std::optional<std::uint16_t> port, std::string &error) {
  if (!start(error))
    return {};
  Socket socket(static_cast<Handle>(::socket(AF_INET, SOCK_DGRAM, 0)));
  if (!socket.valid()) {
    error = "no UDP socket: " + describeError(lastError());
    return {};
  }
  int yes = 1;
  const auto option = [&](int name) {
    ::setsockopt(native(socket.handle_), SOL_SOCKET, name, reinterpret_cast<const char *>(&yes),
                 sizeof yes);
  };
#if !defined(__3DS__)
  option(SO_BROADCAST); // (libctru's is 0: "unrequired")
#endif
  if (port) {
    // Shared with this device's other listeners for the same broadcasts
    // (each gets every one)
    option(SO_REUSEADDR);
#if defined(SO_REUSEPORT)
    option(SO_REUSEPORT);
#endif
    sockaddr_in at = addressOf(INADDR_ANY, *port);
    if (::bind(native(socket.handle_), reinterpret_cast<sockaddr *>(&at), sizeof at) != 0) {
      error = "UDP port " + std::to_string(*port) + ": " + describeError(lastError());
      return {};
    }
  }
  socket.setNonBlocking();
  return socket;
}

bool Socket::sendTo(const std::string &address, std::uint16_t port, std::span<const char> bytes,
                    std::string &error) const {
  sockaddr_in at = addressOf(0, port);
  if (::inet_pton(AF_INET, address.c_str(), &at.sin_addr) != 1) {
    error = "not an address: " + address;
    return false;
  }
  const auto sent = ::sendto(native(handle_), bytes.data(), static_cast<int>(bytes.size()), 0,
                             reinterpret_cast<sockaddr *>(&at), sizeof at);
  if (sent < 0) {
    error = address + ": " + describeError(lastError());
    return false;
  }
  return true;
}

long Socket::receiveFrom(std::span<char> into, std::string &from) const {
  sockaddr_in at{};
  Length size = sizeof at;
  const auto got = ::recvfrom(native(handle_), into.data(), static_cast<int>(into.size()), 0,
                              reinterpret_cast<sockaddr *>(&at), &size);
  if (got < 0) {
#if defined(_WIN32)
    // (Windows: a datagram longer than `into`, cut to fit, is an error)
    if (WSAGetLastError() == WSAEMSGSIZE) {
      from = dotted(at.sin_addr);
      return static_cast<long>(into.size());
    }
#endif
    return -1;
  }
  from = dotted(at.sin_addr);
  return static_cast<long>(got);
}

std::uint16_t Socket::port() const {
  sockaddr_in at{};
  Length size = sizeof at;
  if (!valid() || ::getsockname(native(handle_), reinterpret_cast<sockaddr *>(&at), &size) != 0)
    return 0;
  return ntohs(at.sin_port);
}

Socket Socket::accept() const {
  Socket connection(static_cast<Handle>(::accept(native(handle_), nullptr, nullptr)));
  if (connection.valid()) {
    prepareConnection(connection.handle_);
    connection.setNonBlocking();
  }
  return connection;
}

bool Socket::sendsAtOnce() const {
  int on = 0;
  Length size = sizeof on;
  return valid() &&
         ::getsockopt(native(handle_), IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<char *>(&on),
                      &size) == 0 &&
         on != 0;
}

long Socket::send(std::span<const char> bytes) const {
#if defined(MSG_NOSIGNAL)
  constexpr int kFlags = MSG_NOSIGNAL; // (a closed reader is an error, not a signal)
#else
  constexpr int kFlags = 0;
#endif
  const auto sent = ::send(native(handle_), bytes.data(), static_cast<int>(bytes.size()), kFlags);
  if (sent >= 0)
    return static_cast<long>(sent);
  return wouldBlock() ? 0 : -1;
}

long Socket::receive(std::span<char> into) const {
  return static_cast<long>(::recv(native(handle_), into.data(), static_cast<int>(into.size()), 0));
}

bool Socket::wouldBlock() {
#if defined(_WIN32)
  return WSAGetLastError() == WSAEWOULDBLOCK;
#else
  return errno == EWOULDBLOCK || errno == EAGAIN;
#endif
}

void Socket::poke() const {
  if (!valid())
    return;
#if defined(__3DS__)
  sockaddr_in at = addressOf(0, port());
  at.sin_addr.s_addr = static_cast<in_addr_t>(gethostid()); // (its own, in network order)
#else
  sockaddr_in at = addressOf(INADDR_LOOPBACK, port());
#endif
  const char byte = 1;
  ::sendto(native(handle_), &byte, 1, 0, reinterpret_cast<sockaddr *>(&at), sizeof at);
}

void Socket::setNonBlocking() const {
#if defined(_WIN32)
  u_long yes = 1;
  ::ioctlsocket(native(handle_), FIONBIO, &yes);
#else
  ::fcntl(handle_, F_SETFL, ::fcntl(handle_, F_GETFL, 0) | O_NONBLOCK);
#endif
}

std::optional<bool> Socket::nonBlocking() const {
#if defined(_WIN32)
  return std::nullopt;
#else
  const int flags = ::fcntl(handle_, F_GETFL, 0);
  if (flags < 0)
    return std::nullopt;
  return (flags & O_NONBLOCK) != 0;
#endif
}

bool waitForAny(const std::vector<Socket::Handle> &sockets, const std::vector<bool> &wantWrite,
                int milliseconds, std::vector<bool> &readable, std::vector<bool> &writable) {
  std::vector<pollfd> waiting(sockets.size());
  for (std::size_t i = 0; i < sockets.size(); ++i) {
    waiting[i].fd = native(sockets[i]);
    waiting[i].events = static_cast<short>(POLLIN | (wantWrite[i] ? POLLOUT : 0));
  }
#if defined(_WIN32)
  const int ready = ::WSAPoll(waiting.data(), static_cast<ULONG>(waiting.size()), milliseconds);
#else
  const int ready = ::poll(waiting.data(), static_cast<nfds_t>(waiting.size()), milliseconds);
#endif
  readable.assign(sockets.size(), false);
  writable.assign(sockets.size(), false);
  if (ready < 0)
    return false;
  for (std::size_t i = 0; i < sockets.size(); ++i) {
    // (a closed or failed connection counts as readable: reading says so)
    readable[i] = (waiting[i].revents & (POLLIN | POLLHUP | POLLERR)) != 0;
    writable[i] = (waiting[i].revents & POLLOUT) != 0;
  }
  return true;
}

} // namespace ScratchPadd::Network

#endif // SCRATCHPADD_HAS_NETWORK
