// TableNearby.hpp - a table between devices heard nearby: a host
// announcing itself on the local network while its lobby is open, as the
// join screen lists it (JoinScreen): whose it is, how many are in and its
// seats, whether it plays this device's version of the rules, and where to
// join it. The NetPlay padds hear the announcements (TableBeacon) and send
// the screens the list (TablesNearby). Plain, with no network in it, so the
// join screen builds for every console.
//
//   TableNearby table{.address = "192.168.4.45", .port = 5007, .host = "Lee",
//                     .people = 2, .players = 4};
//   table.canJoin()   // true: room, and the same rules
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

struct TableNearby {
  std::string address;    // where its announcement came from: its host's
  std::uint16_t port = 0; // the host's bridge's
  std::uint32_t id = 0;   // (the host's, the same while it announces)
  std::string host;       // its host's name
  int people = 0;         // in its lobby now
  int players = 0;        // its seats
  bool sameRules = true;  // false: another version of Cosmic Hex
  std::string code;       // its join code, if it announces it (else typed)

  bool full() const { return people >= players; }
  bool canJoin() const { return sameRules && !full(); }
  bool operator==(const TableNearby &) const = default;
};

} // namespace CosmicHex::Handheld
