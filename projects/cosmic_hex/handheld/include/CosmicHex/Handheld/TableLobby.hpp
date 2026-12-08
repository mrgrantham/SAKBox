// TableLobby.hpp - a table between devices as it fills, before its game
// starts (the lobby): how many sit at it, its board, what the game does
// when a person's device drops out, and the people in it, the host first,
// the others in the order they joined; the seats they leave are bots'. The
// host's table sends each device the lobby as it sees it (`you`: its own
// place among the people), and the lobby's screen (LobbyScreen) shows it.
// Plain, with no network in it, so the screens that show it build for
// every console.
//
//   TableLobby lobby{.players = 4, .board = "R3", .people = {"James", "Lee"}, .you = 1};
//   lobby.bots()   // 2
#pragma once

#include <CosmicHex/Rules.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

// What the game does when a person's device drops out (quiet, or gone):
// waits for them (0, the user's default), or after this many seconds has a
// bot play for them until they're back. The choices the host has
inline constexpr std::array<int, 4> kBotAfterChoices{0, 30, 60, 120};

struct TableLobby {
  int players = 4;                 // (the seats: 2 to 4)
  std::string board;               // (its code, one of boardChoices(players))
  int botAfterSeconds = 0;         // (a person dropped out: kBotAfterChoices)
  std::vector<std::string> people; // (the host first, then as they joined)
  int you = -1;                    // (this device's place in people; -1: none)

  int bots() const { return std::max(0, players - static_cast<int>(people.size())); }
  bool full() const { return static_cast<int>(people.size()) >= players; }
  bool operator==(const TableLobby &) const = default;
};

// The drop-out setting in words: "Wait for them", "A bot after 30 s"
std::string dropOutWords(int botAfterSeconds);

} // namespace CosmicHex::Handheld
