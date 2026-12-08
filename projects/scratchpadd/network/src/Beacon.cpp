#include <ScratchPadd/Network/Beacon.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <random>
#include <utility>

namespace ScratchPadd::Network {

namespace {
constexpr std::string_view kMagic = "SPB";
// The magic, the format, the app's length; the id, the port, the details'
// length
constexpr std::size_t kHead = 5, kFixed = 8;

void putNumber(std::string &bytes, std::uint32_t value, int size) {
  for (int shift = 8 * (size - 1); shift >= 0; shift -= 8)
    bytes += static_cast<char>((value >> shift) & 0xFF);
}
std::uint32_t numberAt(std::string_view bytes, std::size_t at, int size) {
  std::uint32_t value = 0;
  for (int i = 0; i < size; ++i)
    value = (value << 8) | static_cast<unsigned char>(bytes[at + static_cast<std::size_t>(i)]);
  return value;
}
} // namespace

std::string encodeAnnouncement(const Announcement &announcement) {
  const std::string_view app = std::string_view(announcement.app).substr(0, kLongestApp);
  const std::string_view details = std::string_view(announcement.details).substr(0, kMostDetails);
  std::string bytes(kMagic);
  bytes += static_cast<char>(kBeaconFormat);
  bytes += static_cast<char>(app.size());
  bytes += app;
  putNumber(bytes, announcement.id, 4);
  putNumber(bytes, announcement.port, 2);
  putNumber(bytes, static_cast<std::uint32_t>(details.size()), 2);
  bytes += details;
  return bytes;
}

std::optional<Announcement> decodeAnnouncement(std::string_view bytes, std::string_view app) {
  if (bytes.size() < kHead || bytes.size() > kMostBytes || bytes.substr(0, 3) != kMagic ||
      static_cast<unsigned char>(bytes[3]) != kBeaconFormat)
    return std::nullopt;
  const std::size_t appSize = static_cast<unsigned char>(bytes[4]);
  if (appSize == 0 || appSize > kLongestApp || bytes.size() < kHead + appSize + kFixed)
    return std::nullopt;
  Announcement announcement;
  announcement.app = std::string(bytes.substr(kHead, appSize));
  if (!app.empty() && announcement.app != app)
    return std::nullopt;
  std::size_t at = kHead + appSize;
  announcement.id = numberAt(bytes, at, 4);
  announcement.port = static_cast<std::uint16_t>(numberAt(bytes, at + 4, 2));
  const std::size_t detailsSize = numberAt(bytes, at + 6, 2);
  at += kFixed;
  if (announcement.port == 0 || detailsSize > kMostDetails ||
      bytes.size() != at + detailsSize) // (cut short, or bytes left over)
    return std::nullopt;
  announcement.details = std::string(bytes.substr(at, detailsSize));
  return announcement;
}

bool Nearby::heard(const std::string &address, const Announcement &announcement,
                   BeaconClock::time_point now) {
  const auto same = std::ranges::find_if(all_, [&](const Heard &heard) {
    return heard.announcement.id == announcement.id && heard.announcement.app == announcement.app;
  });
  if (same == all_.end()) {
    if (all_.size() >= most_)
      return false; // (full: until one's forgotten)
    all_.push_back({.address = address, .announcement = announcement, .first = now, .last = now});
    return true;
  }
  // (the same announcer heard from another of a computer's networks, or
  // something posing as it from elsewhere: only where it was first heard counts)
  if (same->address != address)
    return false;
  same->last = now;
  if (same->announcement == announcement)
    return false;
  same->announcement = announcement;
  return true;
}

bool Nearby::forget(BeaconClock::time_point now) {
  return std::erase_if(all_, [&](const Heard &heard) { return now - heard.last >= forgetAfter_; }) >
         0;
}

std::string inMilliseconds(BeaconClock::duration duration) {
  char text[32];
  std::snprintf(text, sizeof text, "%.3f ms",
                std::chrono::duration<double, std::milli>(duration).count());
  return text;
}

Beacon::Beacon(std::string app, std::uint16_t port, Timing timing)
    : app_(std::move(app)), port_(port), timing_(timing), nearby_(timing.forgetAfter) {
  std::random_device device;
  id_ = static_cast<std::uint32_t>(device()) ^
        static_cast<std::uint32_t>(BeaconClock::now().time_since_epoch().count());
}

void Beacon::announce(std::uint16_t servicePort, std::string details) {
  const std::string bytes = encodeAnnouncement(
      {.app = app_, .id = id_, .port = servicePort, .details = std::move(details)});
  if (announcing_ && bytes == bytes_)
    return;
  bytes_ = bytes;
  announcing_ = true;
  nextAt_.reset(); // (what's new goes at once)
}

void Beacon::quiet() {
  announcing_ = false;
  announcedTo_.clear();
  sender_.close();
}

#if SCRATCHPADD_HAS_NETWORK

void Beacon::listen(bool on) {
  if (!on) {
    listener_.close();
    nearby_.clear();
    return;
  }
  if (listener_.valid())
    return;
  std::string error;
  listener_ = Socket::udp(port_, error);
  problem_ = listener_.valid() ? "" : error;
}

bool Beacon::pass(BeaconClock::time_point now) {
  if (announcing_ && (!nextAt_ || now >= *nextAt_)) {
    send(now);
    nextAt_ = now + timing_.every;
  }
  bool changed = listener_.valid() && receive(now);
  changed = nearby_.forget(now) || changed;
  return changed;
}

void Beacon::send(BeaconClock::time_point) {
  std::string error;
  if (!sender_.valid())
    sender_ = Socket::udp(std::nullopt, error);
  if (!sender_.valid()) {
    problem_ = error;
    return;
  }
  // (each time: a network may have come or gone)
  std::vector<std::string> to = broadcastAddresses();
  to.insert(to.end(), alsoTo_.begin(), alsoTo_.end());
  announcedTo_.clear();
  std::string why;
  for (const std::string &address : to) {
    if (sender_.sendTo(address, port_, bytes_, error)) {
      announcedTo_.push_back(address);
      ++counts_.sent;
    } else {
      why = error;
      ++counts_.unsent;
    }
  }
  problem_ = announcedTo_.empty() ? "can't announce: " + why : "";
}

bool Beacon::receive(BeaconClock::time_point now) {
  // (a datagram one byte longer than the longest is too long; a pass reads
  // a bounded number, so a flood can't hold its padd)
  std::array<char, kMostBytes + 1> buffer;
  bool changed = false;
  std::string from;
  for (int read = 0; read < 64; ++read) {
    const BeaconClock::time_point before = BeaconClock::now();
    const long got = listener_.receiveFrom(buffer, from);
    counts_.longestRead = std::max(counts_.longestRead, BeaconClock::now() - before);
    if (got < 0) {
      ++counts_.emptyReads;
      break;
    }
    ++counts_.read;
    const std::optional<Announcement> announcement =
        decodeAnnouncement(std::string_view(buffer.data(), static_cast<std::size_t>(got)), app_);
    if (announcement && announcement->id != id_) { // (never its own)
      ++counts_.heard;
      changed = nearby_.heard(from, *announcement, now) || changed;
    }
  }
  return changed;
}

std::vector<std::string> checkNetwork(std::uint16_t port, std::chrono::milliseconds wait) {
  std::string error;
  if (!start(error))
    return {"no network: " + error};
  std::vector<std::string> lines;
  for (const std::string &network : describeNetworks())
    lines.push_back("network: " + network);
  lines.push_back("this device's address: " + deviceAddress());
  // Two listeners sharing the port, as two apps on one computer would
  const std::string onPort = "UDP port " + std::to_string(port);
  Socket listener = Socket::udp(port, error);
  lines.push_back("listening on " + onPort + ": " + (listener.valid() ? "yes" : error));
  Socket second;
  if (listener.valid()) {
    second = Socket::udp(port, error);
    lines.push_back("a second socket sharing it: " + (second.valid() ? "yes" : error));
  }
  // A read with nothing there, which should return at once (not tried on a
  // socket that says it waits: it would wait for a datagram)
  std::array<char, kMostBytes + 1> buffer;
  std::string from;
  if (listener.valid()) {
    const std::optional<bool> nonBlocking = listener.nonBlocking();
    std::string line = std::string("non-blocking: ") + (!nonBlocking   ? "can't say"
                                                        : *nonBlocking ? "yes"
                                                                       : "no");
    if (nonBlocking.value_or(true)) {
      const BeaconClock::time_point before = BeaconClock::now();
      const long got = listener.receiveFrom(buffer, from);
      line += std::string(got < 0 ? "; a read with nothing there" : "; a read (one was there)") +
              " took " + inMilliseconds(BeaconClock::now() - before);
    }
    lines.push_back(line);
  }
  // A broadcast, from a socket with no port of its own, as the beacon sends
  Socket sender = Socket::udp(std::nullopt, error);
  if (!sender.valid()) {
    lines.push_back("no socket to send from: " + error);
    return lines;
  }
  std::random_device device;
  const std::string probe = encodeAnnouncement(
      {.app = "ScratchPadd check", .id = static_cast<std::uint32_t>(device()), .port = port});
  for (const std::string &address : broadcastAddresses())
    lines.push_back("sent to " + address + " from a socket with no port: " +
                    (sender.sendTo(address, port, probe, error) ? "yes" : error));
  if (!listener.valid())
    return lines;
  // ...and heard back, by each listener
  std::vector<Socket *> listeners{&listener};
  if (second.valid())
    listeners.push_back(&second);
  std::vector<std::string> heardFrom(listeners.size());
  const BeaconClock::time_point until = BeaconClock::now() + wait;
  std::vector<bool> readable, writable;
  while (std::ranges::any_of(heardFrom, [](const std::string &h) { return h.empty(); })) {
    const auto left =
        std::chrono::duration_cast<std::chrono::milliseconds>(until - BeaconClock::now());
    std::vector<Socket::Handle> handles;
    for (const Socket *socket : listeners)
      handles.push_back(socket->handle());
    if (left.count() <= 0 || !waitForAny(handles, std::vector<bool>(handles.size(), false),
                                         static_cast<int>(left.count()), readable, writable))
      break;
    for (std::size_t i = 0; i < listeners.size(); ++i)
      for (int read = 0; readable[i] && read < 64; ++read) {
        const long got = listeners[i]->receiveFrom(buffer, from);
        if (got < 0)
          break;
        if (std::string_view(buffer.data(), static_cast<std::size_t>(got)) == probe)
          heardFrom[i] = from;
      }
  }
  std::string heard = "its own broadcast heard back on " + onPort + ": ";
  for (std::size_t i = 0; i < heardFrom.size(); ++i)
    heard += std::string(i ? "; by the second: " : "") +
             (heardFrom[i].empty() ? "no" : "yes, from " + heardFrom[i]);
  lines.push_back(heard + " (within " + std::to_string(wait.count()) + " ms)");
  return lines;
}

#else // a DS or the web: no network, nothing heard or sent

std::vector<std::string> checkNetwork(std::uint16_t, std::chrono::milliseconds) {
  return {"no network on a DS or the web"};
}

void Beacon::listen(bool on) {
  if (on)
    problem_ = "no network on a DS or the web";
}
bool Beacon::pass(BeaconClock::time_point) { return false; }
void Beacon::send(BeaconClock::time_point) {}
bool Beacon::receive(BeaconClock::time_point) { return false; }

#endif // SCRATCHPADD_HAS_NETWORK

} // namespace ScratchPadd::Network
