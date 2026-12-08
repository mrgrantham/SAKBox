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
// 2 heard") or why it can't. Not on a DS or the web (no network: it says so).
#pragma once

#include <ScratchPadd/Base.hpp>
#include <ScratchPadd/Network/Beacon.hpp>

#include <chrono>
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
      beacon_.announce(announce.port, announce.details);
      beacon_.pass(Clock::now());
      showStatus();
    });
    receive<BeaconQuiet>([this](const BeaconQuiet &) {
      beacon_.quiet();
      showStatus();
    });
    receive<BeaconListen>([this](const BeaconListen &listen) {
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
    if (!beacon_.announcing() && !beacon_.listening())
      return;
    if (beacon_.pass(Clock::now())) {
      BeaconsHeard heard;
      for (const Nearby::Heard &one : beacon_.heard().all())
        heard.beacons.push_back({.address = one.address,
                                 .port = one.announcement.port,
                                 .id = one.announcement.id,
                                 .details = one.announcement.details});
      send(std::move(heard));
    }
    showStatus();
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
    if (hasControl(kStatus) && control<ControlType::Info>(kStatus).value != status)
      setControl(kStatus, ControlType::Info(status));
  }

  Beacon beacon_;
};

} // namespace ScratchPadd::Network
