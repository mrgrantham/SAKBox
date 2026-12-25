// Lobby.hpp - a networked table as it fills, at its host, before its game
// starts: the people whose devices have joined, each by a name no one else
// at the table has, the host's own first; and the host's choices, how many
// sit at the table (bots in the seats no one takes), the board for that
// many (three players a three-home board: boardChoices), and what the game
// does when a person's device drops out. No network: HostTable hands it
// each hello and each device that leaves, and sends every device in it the
// lobby as that device sees it (TableLobby, the screens' own).
//
//   Lobby lobby;
//   lobby.join(1, "James");                       // the host's own person
//   if (auto why = lobby.join(2, "Lee")) ...       // refused: "the game is full"
//   lobby.choose({.players = 3, .board = "T4", .botAfterSeconds = 60});
//   const TableLobby seen = lobby.viewFor(2);      // (Lee's: you = 1)
#pragma once

#include <CosmicHex/Handheld/TableLobby.hpp>
#include <CosmicHex/NetPlay/TableWire.hpp>
#include <CosmicHex/Rules.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::NetPlay {

// The host's choices, as the lobby's screen sends them (each part taken
// only if it can be: Lobby::choose)
struct LobbyChoices {
  int players = 4;
  std::string board; // (a code from boardChoices(players); "": the first)
  int botAfterSeconds = 0;
};

class Lobby {
public:
  struct Joined {
    DeviceSeat device = 0;
    std::string name;
  };

  Lobby();

  // A device asking for a seat: nothing if it has one (again, coming back:
  // its name as it says now), else why not ("the game is full"). A name
  // another has is told apart ("Alex 2"), and an empty one is by its place
  // ("Player 3": a seat's colour comes with the roll)
  std::optional<std::string> join(DeviceSeat device, std::string_view name);
  // Whether a player `seated` as this is who says they're `name`: the same, or
  // it told apart
  static bool isNameOf(std::string_view name, std::string_view seated);
  // A device gone from the lobby (left, or its link lost): true if it was in it
  bool leave(DeviceSeat device);

  // The host's choices: the players (2 to 4, never fewer than the people
  // in), the board (one for that many; another count's: the first that
  // fits), what happens when a device drops out (one of kBotAfterChoices).
  // True if anything changed
  bool choose(const LobbyChoices &choices);

  const std::vector<Joined> &people() const { return people_; }
  int players() const { return players_; }
  const NamedBoard &board() const { return boards_[board_]; }
  int botAfterSeconds() const { return botAfter_; }
  // A bot takes a dropped person's seat after this long (none: the game waits)
  std::optional<std::chrono::milliseconds> botTakesOverAfter() const;

  // The lobby as `device` sees it (its own place among the people)
  Handheld::TableLobby viewFor(DeviceSeat device) const;

private:
  std::string uniqueName(DeviceSeat device, std::string_view name) const;

  int players_ = 4;
  std::vector<NamedBoard> boards_; // (boardChoices(players_))
  std::size_t board_ = 0;
  int botAfter_ = 0;
  std::vector<Joined> people_; // (the host's first, then as they joined)
};

} // namespace CosmicHex::NetPlay
