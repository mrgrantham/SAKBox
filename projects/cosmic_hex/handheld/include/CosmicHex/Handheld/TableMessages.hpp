// TableMessages.hpp - what the app's table (TablePadd: the game, on its
// own thread) and its screens (ScreenPadd) say to each other; and, on a
// console with a network, what the screens and a table between devices
// say (the NetPlay padds: the lobby, then the game as this device follows
// it). Plain messages, with no network in them: the screens build for
// every console.
#pragma once

#include <CosmicHex/Handheld/GameSettings.hpp>
#include <CosmicHex/Handheld/TableGame.hpp>
#include <CosmicHex/Handheld/TableLobby.hpp>
#include <CosmicHex/Handheld/TableNearby.hpp>
#include <CosmicHex/Handheld/TableSnapshot.hpp>
#include <CosmicHex/Rules.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

// (TablePadd to ScreenPadd, after each move: TableSnapshot.hpp)

// ScreenPadd to TablePadd: start a game (people and bots in their seats,
// or bots alone to watch, on a board from boardChoices() and a play style);
// pause or go on (watching); the move you chose; the console taken by the
// person it was passed to
struct StartGame {
  std::array<Seat, CosmicHex::kMaxPlayers> seats{Seat::Bot, Seat::Bot, Seat::Bot, Seat::Bot};
  int players = 4;
  CosmicHex::Board board = CosmicHex::boardR3(); // (a StartMenu choice)
  bool finishRound = true; // (the round played out, or the first to the target wins)
  std::array<int, CosmicHex::kMaxPlayers> seatBonus{}; // (the board's, if chosen)
  CosmicHex::Cast cast; // (the players' names, for the moves' words: PlayerNames::cast)
  // Held until the screen lets it go (SetHold off): the board coming down
  // from the setup first, so no move is made before it's in view
  bool held = false;
  // The bots' pace (the Settings'): Quick, their thinking and the time
  // between their moves shorter by its rate
  Bots bots = Bots::Normal;
};
struct TogglePause {};
// The pause menu holds the game (true) or lets it go on (false); leaving a
// game stops it
struct SetHold {
  bool on;
};
struct StopGame {};
struct DiceRolled {
  int first, second; // (the faces the dice settled on)
};
struct PlayMove {
  CosmicHex::Action move;
};
struct TakeConsole {};

// ---------------------------------------------------------------------------
// A table between devices (the NetPlay padds), on a console with a network

// The screens to the table: host one (this device's person named `name`),
// look for those nearby (while the join screen shows), join one (at
// `address`, with the code its host shows), or leave it; the host's
// choices in the lobby (TableLobby's), and the start. In the game, the
// moves are PlayMove, the screens' holds SetHold, and leaving StopGame, as
// for the app's own table
struct OpenTable {
  std::string name;
  std::string code; // (the code to join with; none: one made up)
};
struct LookForTables {
  bool on = true;
};
struct JoinTable {
  std::string address, code, name;
  std::uint16_t port = 0;  // (the host's, as it announced it; 0: the usual)
  std::uint64_t token = 0; // (TableNews::token, of a game joined with this code)
};
struct LeaveTable {};
struct ChooseTable {
  int players = 4;
  std::string board;
  int botAfterSeconds = 0;
};
struct StartTable {};

// The table to the screens while they look: the tables heard nearby, in
// the order first heard (whenever that changes)
struct TablesNearby {
  std::vector<TableNearby> tables;
};

// The table to the screens, whenever it changes: where it's got (looking
// for the host, the lobby, the game, or ended and why), whether this
// device hosts it (its code and address, for the others to type), the
// lobby as this device sees it; and once the game starts, who sits where
// (the roll's order) and which seat is this device's. The game's states
// follow as TableSnapshots
struct TableNews {
  // (`problem`, in a player's words, each of which fits the lobby's line on a
  // 3DS: LobbyScreens_test. The system's are on the bridge's tab and in the log)
  static std::string portInUse(int port) { return "port " + std::to_string(port) + " is in use"; }
  static constexpr const char *kNoNetwork = "there's no network";
  static constexpr const char *kSomethingElse = "something went wrong";
  enum class Stage : std::uint8_t { Off, Joining, Lobby, Playing, Ended };
  Stage stage = Stage::Off;
  bool hosting = false;
  std::string code, address;
  std::string why;     // (Ended: "wrong code", "the host left", ...)
  std::string problem; // (hosting: why no one can join yet; none: they can)
  TableLobby lobby;
  int players = 0, you = -1;
  std::array<std::string, kMaxPlayers> names{};
  std::array<bool, kMaxPlayers> people{}; // (a person's seat; else a bot's)
  // (this device's own, to keep: joining the game again with it, the seat is
  // theirs whatever they're called by then. Never shown)
  std::uint64_t token = 0;
  bool operator==(const TableNews &) const = default;
};

// ---------------------------------------------------------------------------
// Driving the screens from outside (a demo, a run on a desktop): a tap on
// the touch panel, a button pressed, the scripted player taking this
// console's person's moves, and this run's own (not kept): the person's
// name, the code a table hosted here is joined with, and the address the
// join screen opens with (none: the last one joined)

struct TapScreen {
  int x = 0, y = 0; // (the touch panel's pixels)
};
struct PressButton {
  int button = 0; // (ScratchPadd::Input::Button's)
};
struct PlayByScript {
  bool on = true;
};
struct ThisRun {
  std::string name;
  std::string code;
  std::string address;
};

} // namespace CosmicHex::Handheld
