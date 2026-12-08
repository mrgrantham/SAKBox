// BeaconPadd.hpp - finding each other on the local network, as a padd: a
// Beacon (Beacon.hpp) on the padd's own thread, announcing this device
// while asked, and listening while asked, its padds told whenever what it
// hears changes. An app subclasses it with its name, so it hears only its
// own kind; what's in an announcement is the app's (details: its bytes).
//
//   class TableBeacon : public Network::BeaconPadd {
//   public:
//     explicit TableBeacon(System *system) : BeaconPadd(system, "CosmicHex") {}
//   };
//   send(Network::BeaconAnnounce{.port = 5007, .details = ...});  // a host; BeaconQuiet{} stops
//   send(Network::BeaconListen{.on = true});                      // a joiner
//   receive<Network::BeaconsHeard>(...);                          // each: address, port, details
//
// Its tab says what it's doing ("announcing to 192.168.4.255", "listening:
// 2 heard") or why it can't. Its log has what the device's network allows
// (checkNetwork, as it first announces or listens), where it announces and
// what it hears as that changes, and what its passes cost, every minute
// while it works. Not on a DS or the web (no network: it says so).
#pragma once

#include <ScratchPadd/Base.hpp>
#include <ScratchPadd/Network/Beacon.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ScratchPadd::Network {

// Asks a beacon to announce this device (again, with what's new), to stop,
// or to listen (or stop listening, forgetting what it heard)
struct BeaconAnnounce {
  std::uint16_t port = 0; // where this device takes connections
  std::string details;    // the app's own bytes (at most kMostDetails)
};
struct BeaconQuiet {};
struct BeaconListen {
  bool on = true;
};

// What a listening beacon hears, whenever it changes (an announcer new,
// changed, or forgotten), in the order first heard
struct HeardBeacon {
  std::string address; // where it was heard from: where to connect
  std::uint16_t port = 0;
  std::uint32_t id = 0; // (the announcer's own, the same while it announces)
  std::string details;
  bool operator==(const HeardBeacon &) const = default;
};
struct BeaconsHeard {
  std::vector<HeardBeacon> beacons;
};

class BeaconPadd : public Base {
public:
  BeaconPadd(System *system, std::string app, std::uint16_t port = Beacon::kPort,
             Beacon::Timing timing = {})
      : Base(system), beacon_(std::move(app), port, timing) {
    receive<BeaconAnnounce>([this](const BeaconAnnounce &announce) {
      checkNetworkOnce();
      beacon_.announce(announce.port, announce.details);
      beacon_.pass(Clock::now());
      showStatus();
    });
    receive<BeaconQuiet>([this](const BeaconQuiet &) {
      beacon_.quiet();
      showStatus();
    });
    receive<BeaconListen>([this](const BeaconListen &listen) {
      if (listen.on)
        checkNetworkOnce(); // (before it listens: the check listens too)
      const bool was = beacon_.listening();
      beacon_.listen(listen.on);
      if (was && !listen.on)
        send(BeaconsHeard{});
      showStatus();
    });
  }
  std::string name() override { return "BeaconPadd"; }
  ControlValueMap generateControls() override { return {{kStatus, ControlType::Info("quiet")}}; }
  // (a datagram waits for the next pass: a tenth of a second at most)
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    return std::chrono::milliseconds(100);
  }
  void repeat() override {
    if (!beacon_.announcing() && !beacon_.listening()) {
      if (passes_.count > 0)
        reportPasses(Clock::now()); // (what it cost while it worked)
      return;
    }
    const Clock::time_point passing = Clock::now();
    if (beacon_.pass(passing)) {
      BeaconsHeard heard;
      for (const Nearby::Heard &one : beacon_.heard().all())
        heard.beacons.push_back({.address = one.address,
                                 .port = one.announcement.port,
                                 .id = one.announcement.id,
                                 .details = one.announcement.details});
      logHeard(heard);
      send(std::move(heard));
    }
    showStatus();
    timePass(passing);
  }
  void finishing() override {
    beacon_.quiet();
    beacon_.listen(false);
  }

protected:
  // Also announced straight to these addresses (a test's 127.0.0.1)
  void alsoTo(std::vector<std::string> addresses) { beacon_.alsoTo(std::move(addresses)); }

private:
  using Clock = BeaconClock;
  static constexpr const char *kStatus = "Beacon";

  // What the device's network allows, to the log, the first time it's used
  void checkNetworkOnce() {
    if (checked_)
      return;
    checked_ = true;
    for (const std::string &line : checkNetwork(beacon_.port()))
      logger().info("Network check: {}", line);
  }

  void logHeard(const BeaconsHeard &heard) {
    std::string line = "Hearing " + std::to_string(heard.beacons.size());
    for (std::size_t i = 0; i < heard.beacons.size(); ++i)
      line += (i ? ", " : ": ") + heard.beacons[i].address + ":" +
              std::to_string(heard.beacons[i].port);
    logger().info("{}", line);
  }

  // What a pass costs (on a console, the 100 ms polling's share of its
  // time), how often it comes, and what the beacon's done: a line every
  // minute while it works
  void timePass(Clock::time_point passing) {
    const Clock::time_point now = Clock::now();
    if (passes_.count == 0)
      passes_.since = passing;
    else
      passes_.longestGap = std::max(passes_.longestGap, passing - passes_.last);
    passes_.last = passing;
    ++passes_.count;
    passes_.working += now - passing;
    passes_.longest = std::max(passes_.longest, now - passing);
    if (now - passes_.since >= kReportEvery)
      reportPasses(now);
  }
  void reportPasses(Clock::time_point now) {
    const Beacon::Counts &counts = beacon_.counts();
    const auto count = static_cast<Clock::rep>(passes_.count);
    logger().info(
        "{} passes in {}: {} each, {} at worst ({:.3f}% of the time), every {} "
        "({} at worst); sent {} ({} not), read {} ({} announcements), {} empty "
        "reads, the longest read {}",
        passes_.count, inMilliseconds(now - passes_.since), inMilliseconds(passes_.working / count),
        inMilliseconds(passes_.longest),
        100.0 * std::chrono::duration<double>(passes_.working).count() /
            std::max(std::chrono::duration<double>(now - passes_.since).count(), 1e-9),
        inMilliseconds((passes_.last - passes_.since) / std::max<Clock::rep>(count - 1, 1)),
        inMilliseconds(passes_.longestGap), counts.sent, counts.unsent, counts.read, counts.heard,
        counts.emptyReads, inMilliseconds(counts.longestRead));
    passes_ = {};
  }

  void showStatus() {
    std::string status;
    if (beacon_.announcing()) {
      status = "announcing to";
      for (const std::string &to : beacon_.announcedTo())
        status += " " + to;
    }
    if (beacon_.listening())
      status += (status.empty() ? "" : "; ") + std::string("listening: ") +
                std::to_string(beacon_.heard().all().size()) + " heard";
    if (!beacon_.problem().empty())
      status += (status.empty() ? "" : "; ") + beacon_.problem();
    if (status.empty())
      status = "quiet";
    if (status != status_) {
      logger().info("{}", status);
      status_ = status;
    }
    if (hasControl(kStatus) && control<ControlType::Info>(kStatus).value != status)
      setControl(kStatus, ControlType::Info(status));
  }

  static constexpr std::chrono::seconds kReportEvery{60};
  Beacon beacon_;
  bool checked_ = false;
  std::string status_;
  struct Passes {
    std::size_t count = 0;
    Clock::time_point since, last;
    Clock::duration working{}, longest{}, longestGap{};
  } passes_;
};

} // namespace ScratchPadd::Network
