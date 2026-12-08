// TableMessages.hpp - what TablePadd (the game, on its own thread) and
// ScreenPadd (the screens) say to each other
#pragma once

#include <CosmicHex/Handheld/SettingsScreen.hpp>
#include <CosmicHex/Handheld/TableGame.hpp>
#include <CosmicHex/Handheld/TableSnapshot.hpp>
#include <CosmicHex/Rules.hpp>

#include <array>

namespace CosmicHex::Handheld::App {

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

} // namespace CosmicHex::Handheld::App
