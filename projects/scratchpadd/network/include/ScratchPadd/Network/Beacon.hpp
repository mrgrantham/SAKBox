// Beacon.hpp - finding each other on the local network, with no address
// typed: a device that takes connections (a game's host) announces itself
// by UDP broadcast every second or so, and a device looking for one (a
// join screen) lists those it hears, each by the address its announcement
// came from, until it stops hearing it. Plain C++ (no padds, no thread: an
// owner calls pass() often, as BeaconPadd does); not on a DS or the web.
//
//   Beacon beacon("CosmicHex");                     // (an app's own: others' ignored)
//   beacon.announce(5007, details);                 // the host: who it is, in the app's bytes
//   beacon.listen(true);                            // a joiner
//   if (beacon.pass(now)) for (const Heard &h : beacon.heard().all()) ...  // h.address, h.port
//
// An announcement on the wire: "SPB", the format's version byte, the app's
// name, an id the announcer makes up (the same table heard twice, from two
// of a computer's networks, is one), the port it takes connections on, and
// the app's own details. At most kMostBytes; anything else heard (another
// version, another app, too long, cut short, bytes left over) is ignored.
// The address isn't in it: a joiner connects to where it came from.
#pragma once

#include <ScratchPadd/Network/Sockets.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ScratchPadd::Network {

using BeaconClock = std::chrono::steady_clock;

// What a device says of itself
struct Announcement {
  std::string app;        // whose: "CosmicHex" (1 to kLongestApp bytes)
  std::uint32_t id = 0;   // made up by the announcer as it starts
  std::uint16_t port = 0; // where it takes connections (never 0)
  std::string details;    // the app's own (at most kMostDetails bytes)
  bool operator==(const Announcement &) const = default;
};

inline constexpr unsigned char kBeaconFormat = 1;
inline constexpr std::size_t kLongestApp = 32;
// (a datagram well under any network's smallest MTU, never split)
inline constexpr std::size_t kMostBytes = 512;
inline constexpr std::size_t kMostDetails = 400;

// Its bytes on the wire (an app or details too long: cut to fit)
std::string encodeAnnouncement(const Announcement &announcement);
// The announcement in `bytes`, if they're a whole one of this format
// (and, given `app`, that app's); nothing otherwise
std::optional<Announcement> decodeAnnouncement(std::string_view bytes, std::string_view app = {});

// The announcers heard lately, in the order first heard, each kept until
// it's been silent for `forgetAfter`; at most `most` (one more heard is
// left out until another's forgotten), so a crowded network can't fill a
// console's memory
class Nearby {
public:
  struct Heard {
    std::string address; // where its announcement came from
    Announcement announcement;
    BeaconClock::time_point first, last;
  };
  static constexpr std::size_t kMost = 16;

  explicit Nearby(std::chrono::milliseconds forgetAfter = std::chrono::seconds(4),
                  std::size_t most = kMost)
      : forgetAfter_(forgetAfter), most_(most) {}

  // An announcement heard from `address`: true if the list changed (a new
  // one, or one whose port or details are new). One heard again keeps the
  // address it was first heard from
  bool heard(const std::string &address, const Announcement &announcement,
             BeaconClock::time_point now);
  // Those silent too long dropped: true if any were
  bool forget(BeaconClock::time_point now);
  void clear() { all_.clear(); }
  const std::vector<Heard> &all() const { return all_; }

private:
  std::chrono::milliseconds forgetAfter_;
  std::size_t most_;
  std::vector<Heard> all_;
};

// How often a beacon announces, and how long one silent is kept
struct BeaconTiming {
  std::chrono::milliseconds every{1000};       // an announcement this often
  std::chrono::milliseconds forgetAfter{4000}; // one silent this long goes
};

// Announcing and listening over UDP, on one port for an app's announcements
class Beacon {
public:
  static constexpr std::uint16_t kPort = 5008; // (the bridge's 5007, plus one)
  using Timing = BeaconTiming;

  explicit Beacon(std::string app, std::uint16_t port = kPort, Timing timing = {});

  // Announcing who it is, from the next pass on, until quiet()
  void announce(std::uint16_t servicePort, std::string details);
  void quiet();
  bool announcing() const { return announcing_; }
  // Also announced straight to these addresses, beside the broadcast (a
  // test's 127.0.0.1, where a sandbox lets no broadcast through)
  void alsoTo(std::vector<std::string> addresses) { alsoTo_ = std::move(addresses); }

  // Listening (on: what's heard from then; off: forgotten)
  void listen(bool on);
  bool listening() const { return listener_.valid(); }

  // Each pass: an announcement sent if one's due; whatever's arrived heard;
  // the silent forgotten. True if what's heard changed
  bool pass(BeaconClock::time_point now);
  const Nearby &heard() const { return nearby_; }

  // Where it last announced to (those it could), and why it couldn't
  // announce or listen ("" if it could)
  const std::vector<std::string> &announcedTo() const { return announcedTo_; }
  const std::string &problem() const { return problem_; }
  std::uint16_t port() const { return port_; }

  // What it's done since it was made, for a log
  struct Counts {
    std::size_t sent = 0, unsent = 0; // announcements sent to an address, and not
    std::size_t read = 0;             // datagrams read
    std::size_t heard = 0;            // ...whole announcements of its app's, others'
    std::size_t emptyReads = 0;       // reads that found nothing there
    // (the longest a read took: one that waits for a datagram, as a socket
    // that isn't non-blocking would, takes until one comes)
    BeaconClock::duration longestRead{};
  };
  const Counts &counts() const { return counts_; }

private:
  void send(BeaconClock::time_point now);
  bool receive(BeaconClock::time_point now);

  std::string app_;
  std::uint16_t port_;
  Timing timing_;
  std::uint32_t id_;
  bool announcing_ = false;
  std::string bytes_; // (what's announced)
  std::optional<BeaconClock::time_point> nextAt_;
  std::vector<std::string> alsoTo_, announcedTo_;
  Socket sender_, listener_;
  Nearby nearby_;
  std::string problem_;
  Counts counts_;
};

// What this device's network allows a beacon on `port`, a line each, for
// its log (BeaconPadd's, as it first announces or listens): what only the
// device itself can say, a 3DS's above all. Its networks; whether the port
// can be listened on, and shared with a second socket (SO_REUSEADDR, and
// SO_REUSEPORT where there is one); whether a read with nothing there
// returns at once; where a broadcast goes, and whether a socket with no
// port of its own sends there; and whether that broadcast comes back to
// both listeners within `wait`. What it sends is no app's announcement
std::vector<std::string>
checkNetwork(std::uint16_t port, std::chrono::milliseconds wait = std::chrono::milliseconds(200));

// A duration for a log: "0.042 ms"
std::string inMilliseconds(BeaconClock::duration duration);

} // namespace ScratchPadd::Network
