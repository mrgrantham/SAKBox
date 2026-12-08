// Finding each other on the local network (Beacon.hpp, BeaconPadd.hpp): an
// announcement's bytes and back, and what's ignored (another format or
// app, cut short, too long, bytes left over, no port); the list of those
// heard (added in the order heard, refreshed, changed, forgotten when
// silent, never more than its most, one announcer heard from two
// networks listed once); and over real UDP on this computer, an announcer
// heard by two listeners at once (straight to 127.0.0.1, which every
// sandbox allows, and by broadcast where it's let through), and the padd
// telling its padds what it hears; and a device's check of what its
// network allows a beacon.
#include <ScratchPadd/Network/Beacon.hpp>
#include <ScratchPadd/Network/BeaconPadd.hpp>

#include <RunningSystems.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace ScratchPadd::Network;
using namespace std::chrono_literals;
using ScratchPadd::Testing::eventually;

namespace {

const Announcement kTable{.app = "CosmicHex", .id = 0x12345678, .port = 5007, .details = "Lee 2/4"};

// A UDP port nothing on this computer has now
std::uint16_t freshUdpPort() {
  std::string error;
  return Socket::udp(std::uint16_t{0}, error).port();
}

// Passes `beacons` until `done` comes true (or `within` goes by)
template <typename Done>
bool passUntil(std::vector<Beacon *> beacons, Done done,
               std::chrono::milliseconds within = 3000ms) {
  return eventually(
      [&] {
        for (Beacon *beacon : beacons)
          beacon->pass(BeaconClock::now());
        return done();
      },
      within);
}

} // namespace

TEST(BeaconTest, AnAnnouncementAndBack) {
  const std::string bytes = encodeAnnouncement(kTable);
  EXPECT_EQ(bytes.substr(0, 4), std::string("SPB\x01"));
  EXPECT_EQ(decodeAnnouncement(bytes), kTable);
  EXPECT_EQ(decodeAnnouncement(bytes, "CosmicHex"), kTable);
  // (no details at all, and the most there can be)
  Announcement bare = kTable;
  bare.details.clear();
  EXPECT_EQ(decodeAnnouncement(encodeAnnouncement(bare)), bare);
  Announcement full = kTable;
  full.app = std::string(kLongestApp, 'a');
  full.details = std::string(kMostDetails, '\xff');
  const std::string fullBytes = encodeAnnouncement(full);
  EXPECT_LE(fullBytes.size(), kMostBytes);
  EXPECT_EQ(decodeAnnouncement(fullBytes), full);
  // (too long to send: cut to fit)
  Announcement over = full;
  over.app += "b";
  over.details += "c";
  EXPECT_EQ(decodeAnnouncement(encodeAnnouncement(over)), full);
}

TEST(BeaconTest, WhatIsNotAnAnnouncementIsIgnored) {
  const std::string bytes = encodeAnnouncement(kTable);
  // Cut short anywhere, or with a byte more
  for (std::size_t size = 0; size < bytes.size(); ++size)
    EXPECT_FALSE(decodeAnnouncement(bytes.substr(0, size))) << size;
  EXPECT_FALSE(decodeAnnouncement(bytes + "x"));
  // Another app's, another format's, not ours at all
  EXPECT_FALSE(decodeAnnouncement(bytes, "Cyclone"));
  std::string other = bytes;
  other[3] = 2;
  EXPECT_FALSE(decodeAnnouncement(other));
  other = bytes;
  other[0] = 'X';
  EXPECT_FALSE(decodeAnnouncement(other));
  // No app, an app's length past what's there or the longest
  other = bytes;
  other[4] = 0;
  EXPECT_FALSE(decodeAnnouncement(other));
  other[4] = static_cast<char>(kLongestApp + 1);
  EXPECT_FALSE(decodeAnnouncement(other));
  // No port
  Announcement noPort = kTable;
  noPort.port = 0;
  EXPECT_FALSE(decodeAnnouncement(encodeAnnouncement(noPort)));
  // The details' length saying more than there is, or less
  const std::size_t lengthAt = bytes.size() - kTable.details.size() - 2;
  other = bytes;
  other[lengthAt + 1] = static_cast<char>(kTable.details.size() + 1);
  EXPECT_FALSE(decodeAnnouncement(other));
  other[lengthAt + 1] = static_cast<char>(kTable.details.size() - 1);
  EXPECT_FALSE(decodeAnnouncement(other));
  // Longer than any announcement
  EXPECT_FALSE(decodeAnnouncement(bytes + std::string(kMostBytes, '\0')));
  // Bytes from nowhere, every first byte
  for (int first = 0; first < 256; ++first)
    EXPECT_FALSE(decodeAnnouncement(std::string(1, static_cast<char>(first)) + "garbage"));
}

TEST(NearbyTest, HeardRefreshedChangedAndForgotten) {
  const auto start = BeaconClock::now();
  Nearby nearby(4000ms);
  Announcement second = kTable;
  second.id = 2;
  EXPECT_TRUE(nearby.heard("192.168.4.20", kTable, start));
  EXPECT_TRUE(nearby.heard("192.168.4.30", second, start + 100ms));
  ASSERT_EQ(nearby.all().size(), 2u);
  EXPECT_EQ(nearby.all()[0].address, "192.168.4.20"); // (in the order heard)
  // The same again: kept, nothing new to tell
  EXPECT_FALSE(nearby.heard("192.168.4.20", kTable, start + 3000ms));
  // Something new in it: told
  Announcement fuller = kTable;
  fuller.details = "Lee 3/4";
  EXPECT_TRUE(nearby.heard("192.168.4.20", fuller, start + 3500ms));
  EXPECT_EQ(nearby.all()[0].announcement.details, "Lee 3/4");
  // The second silent for 4 s goes; the first, heard since, stays
  EXPECT_FALSE(nearby.forget(start + 4000ms));
  EXPECT_TRUE(nearby.forget(start + 4100ms));
  ASSERT_EQ(nearby.all().size(), 1u);
  EXPECT_EQ(nearby.all()[0].announcement.id, kTable.id);
  EXPECT_TRUE(nearby.forget(start + 7500ms));
  EXPECT_TRUE(nearby.all().empty());
}

// One announcer heard from two of a computer's networks is listed once, by
// the address first heard; the other's copies (or one posing as it) change
// nothing and don't keep it alive
TEST(NearbyTest, OneAnnouncerFromTwoAddressesIsOne) {
  const auto start = BeaconClock::now();
  Nearby nearby(4000ms);
  EXPECT_TRUE(nearby.heard("192.168.4.20", kTable, start));
  Announcement changed = kTable;
  changed.details = "Mallory";
  EXPECT_FALSE(nearby.heard("10.211.55.2", changed, start + 3000ms));
  ASSERT_EQ(nearby.all().size(), 1u);
  EXPECT_EQ(nearby.all()[0].address, "192.168.4.20");
  EXPECT_EQ(nearby.all()[0].announcement.details, kTable.details);
  EXPECT_TRUE(nearby.forget(start + 4000ms));
  // Another app with the same id is another announcer
  Announcement otherApp = kTable;
  otherApp.app = "Cyclone";
  EXPECT_TRUE(nearby.heard("192.168.4.20", kTable, start));
  EXPECT_TRUE(nearby.heard("192.168.4.20", otherApp, start));
  EXPECT_EQ(nearby.all().size(), 2u);
}

// A crowded network: the most it lists, the rest left out until one goes
TEST(NearbyTest, NeverMoreThanItsMost) {
  const auto start = BeaconClock::now();
  Nearby nearby(4000ms, 3);
  for (std::uint32_t id = 1; id <= 5; ++id) {
    Announcement one = kTable;
    one.id = id;
    EXPECT_EQ(nearby.heard("10.0.0." + std::to_string(id), one, start), id <= 3);
  }
  EXPECT_EQ(nearby.all().size(), 3u);
  Announcement fourth = kTable;
  fourth.id = 4;
  nearby.heard("10.0.0.2", {.app = "CosmicHex", .id = 2, .port = 5007}, start + 2000ms);
  nearby.heard("10.0.0.3", {.app = "CosmicHex", .id = 3, .port = 5007}, start + 2000ms);
  EXPECT_TRUE(nearby.forget(start + 4000ms)); // (the first, silent)
  EXPECT_TRUE(nearby.heard("10.0.0.4", fourth, start + 4000ms));
  EXPECT_EQ(nearby.all().size(), 3u);
}

// Over UDP on this computer, straight to 127.0.0.1 (as any sandbox
// allows): an announcer heard, its changes heard; another app's
// announcements and its own not listed; quiet, it's forgotten
TEST(BeaconTest, HeardOverUdpOnThisComputer) {
  const std::uint16_t port = freshUdpPort();
  ASSERT_NE(port, 0);
  const Beacon::Timing quick{.every = 100ms, .forgetAfter = 600ms};
  Beacon host("CosmicHex", port, quick), one("CosmicHex", port, quick),
      other("Cyclone", port, quick);
  // (one listener: a datagram straight to an address reaches one of the
  // sockets sharing its port, where a broadcast reaches them all)
  one.listen(true);
  ASSERT_TRUE(one.listening()) << one.problem();
  host.alsoTo({"127.0.0.1"});
  host.announce(5007, "Lee 1/4");
  other.alsoTo({"127.0.0.1"});
  other.announce(6000, "not a table");
  const auto hears = [](const Beacon &beacon, const std::string &details) {
    return beacon.heard().all().size() == 1 &&
           beacon.heard().all()[0].announcement.details == details;
  };
  ASSERT_TRUE(passUntil({&host, &other, &one}, [&] { return hears(one, "Lee 1/4"); }))
      << host.problem();
  const Nearby::Heard &heard = one.heard().all()[0];
  EXPECT_EQ(heard.announcement.port, 5007);
  EXPECT_FALSE(heard.address.empty());
  host.announce(5007, "Lee 2/4");
  EXPECT_TRUE(passUntil({&host, &other, &one}, [&] { return hears(one, "Lee 2/4"); }));
  host.quiet();
  EXPECT_TRUE(passUntil({&host, &other, &one}, [&] { return one.heard().all().empty(); }));
  // Listening to itself: its own never listed
  host.listen(true);
  host.announce(5007, "Lee 1/4");
  EXPECT_FALSE(passUntil({&host}, [&] { return !host.heard().all().empty(); }, 500ms));
}

// By broadcast alone, as between devices: two listeners on this computer
// hear it at once. Where broadcasts can't be sent (no network; a sandbox
// that refuses them) it's skipped, saying why: the test above has the
// same code heard straight
TEST(BeaconTest, HeardByBroadcast) {
  const std::uint16_t port = freshUdpPort();
  const Beacon::Timing quick{.every = 100ms, .forgetAfter = 600ms};
  Beacon host("CosmicHex", port, quick), one("CosmicHex", port, quick),
      two("CosmicHex", port, quick);
  one.listen(true);
  two.listen(true);
  host.announce(5007, "Lee 1/4");
  host.pass(BeaconClock::now());
  if (host.announcedTo().empty())
    GTEST_SKIP() << "no broadcast sent from here: " << host.problem();
  std::string to;
  for (const std::string &address : host.announcedTo())
    to += address + " ";
  const bool heard = passUntil({&host, &one, &two}, [&] {
    return one.heard().all().size() == 1 && two.heard().all().size() == 1;
  });
  if (!heard && one.heard().all().empty() && two.heard().all().empty())
    GTEST_SKIP() << "broadcast sent to " << to << "but nothing came back to this computer "
                 << "(a firewall or sandbox keeping broadcasts from it)";
  EXPECT_TRUE(heard) << "sent to " << to;
}

// What a device's network allows a beacon, as its log says it: on this
// computer the port is listened on and shared, and a read with nothing
// there returns at once (that its own broadcast comes back is said, not
// required: a sandbox may stop it)
TEST(BeaconTest, ANetworkCheck) {
  const std::uint16_t port = freshUdpPort();
  const std::vector<std::string> lines = checkNetwork(port);
  const auto said = [&](std::string_view start) {
    return std::ranges::find_if(lines, [&](const std::string &line) {
             return line.starts_with(start);
           }) != lines.end();
  };
  const std::string onPort = "UDP port " + std::to_string(port);
  EXPECT_TRUE(said("listening on " + onPort + ": yes"));
  EXPECT_TRUE(said("a second socket sharing it: yes"));
#if !defined(_WIN32)
  EXPECT_TRUE(said("non-blocking: yes; a read"));
#endif
  EXPECT_TRUE(said("sent to "));
  EXPECT_TRUE(said("its own broadcast heard back on " + onPort));
}

namespace {

std::uint16_t gBeaconPort = 0;

class TestBeacon : public BeaconPadd {
public:
  explicit TestBeacon(ScratchPadd::System *system)
      : BeaconPadd(system, "CosmicHex", gBeaconPort, {.every = 100ms, .forgetAfter = 600ms}) {
    alsoTo({"127.0.0.1"});
  }
};

// Says what it's asked to, and keeps what its beacon hears
class Ears : public ScratchPadd::Base {
public:
  explicit Ears(ScratchPadd::System *system) : Base(system) {
    receive<BeaconsHeard>([this](const BeaconsHeard &heard) {
      std::lock_guard lock(mutex_);
      heard_ = heard.beacons;
      ++told_;
    });
  }
  std::string name() override { return "Ears"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  template <typename T> void say(const T &message) {
    ScratchPadd::onPaddThread(*this,
                              [&](Ears &p) { ScratchPadd::PaddTestAccess::send(p, message); });
  }
  std::vector<HeardBeacon> heard() {
    std::lock_guard lock(mutex_);
    return heard_;
  }

private:
  std::mutex mutex_;
  std::vector<HeardBeacon> heard_;
  int told_ = 0;
};

} // namespace

// The padd: one system announcing, another listening and told what it
// hears, then told it's gone
TEST(BeaconPaddTest, ToldWhatItHears) {
  gBeaconPort = freshUdpPort();
  using ScratchPadd::Testing::Running;
  Running<TestBeacon, Ears> host, joiner;
  joiner.padd<Ears>().say(BeaconListen{.on = true});
  host.padd<Ears>().say(BeaconAnnounce{.port = 5007, .details = "Lee 1/4"});
  ASSERT_TRUE(eventually([&] {
    const auto heard = joiner.padd<Ears>().heard();
    return heard.size() == 1 && heard[0].details == "Lee 1/4" && heard[0].port == 5007;
  }));
  host.padd<Ears>().say(BeaconQuiet{});
  EXPECT_TRUE(eventually([&] { return joiner.padd<Ears>().heard().empty(); }));
}
