#include <ScratchPadd/Network/Beacon.hpp>

#include <algorithm>
#include <array>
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
    if (sender_.sendTo(address, port_, bytes_, error))
      announcedTo_.push_back(address);
    else
      why = error;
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
    const long got = listener_.receiveFrom(buffer, from);
    if (got < 0)
      break;
    const std::optional<Announcement> announcement =
        decodeAnnouncement(std::string_view(buffer.data(), static_cast<std::size_t>(got)), app_);
    if (announcement && announcement->id != id_) // (never its own)
      changed = nearby_.heard(from, *announcement, now) || changed;
  }
  return changed;
}

#else // a DS or the web: no network, nothing heard or sent

void Beacon::listen(bool on) {
  if (on)
    problem_ = "no network on a DS or the web";
}
bool Beacon::pass(BeaconClock::time_point) { return false; }
void Beacon::send(BeaconClock::time_point) {}
bool Beacon::receive(BeaconClock::time_point) { return false; }

#endif // SCRATCHPADD_HAS_NETWORK

} // namespace ScratchPadd::Network
