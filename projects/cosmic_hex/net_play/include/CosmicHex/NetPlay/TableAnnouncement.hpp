// TableAnnouncement.hpp - what a host says of its table on the local
// network while its lobby is open (the details of its beacon's
// announcement: ScratchPadd's BeaconPadd, here TableBeacon), and the table
// a joiner's screens list from it (Handheld::TableNearby). Only what a
// joiner needs to choose: the host's name, how many are in and the seats,
// and the rules version; never the seed, the other people's names or the
// address (a joiner connects to where the announcement came from). The
// join code only if kCodeAnnounced.
//
//   const std::string details = encode(TableAnnouncement{.host = "Lee", .people = 2,
//                                                        .players = 4});
//   if (const auto heard = decodeAnnouncement(details)) ...   // nothing if it isn't one
//
// Heard from anyone on the network, so read with care: a format byte
// first (another is ignored), every length bounded, a name of printable
// characters only, the counts possible ones, nothing left over.
#pragma once

#include <CosmicHex/Handheld/TableNearby.hpp>
#include <CosmicHex/Rules.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace CosmicHex::NetPlay {

// Open choices, easy to change (decisions.md):
// - the join code in the announcement: off, the code stays what decides
//   who joins (typed from the host's screen); on, a table found nearby
//   joins with one touch, and anyone on the network can join it
inline constexpr bool kCodeAnnounced = false;
// - tables on another version of the rules listed (dimmed, saying so), or
//   left out
inline constexpr bool kOtherVersionsListed = true;

inline constexpr std::uint8_t kAnnouncementFormat = 1;
inline constexpr std::size_t kLongestHostName = 16;

struct TableAnnouncement {
  std::int32_t rulesVersion = Game::kRulesVersion;
  std::string host; // (its first kLongestHostName bytes)
  std::uint8_t people = 0, players = 0;
  std::string code; // ("" unless kCodeAnnounced)
  bool operator==(const TableAnnouncement &) const = default;
};

std::string encode(const TableAnnouncement &announcement);
std::optional<TableAnnouncement> decodeAnnouncement(std::string_view bytes);

// The table a joiner's screens list, from what was heard where
Handheld::TableNearby tableNearby(const TableAnnouncement &announcement, std::string address,
                                  std::uint16_t port, std::uint32_t id);

} // namespace CosmicHex::NetPlay
