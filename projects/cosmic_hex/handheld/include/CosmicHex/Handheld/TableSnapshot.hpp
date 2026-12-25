// TableSnapshot.hpp - the game as the screens get it, after each move: the
// state, the moves made since the last, and on a person's move the moves
// they can make; all as the person holding the console may see it
// (PassAndPlay: their cards, no one else's). The app's table (TablePadd,
// on its own thread) sends one after each move; the scripted player's
// table (ScriptedPlay) makes them the same way
#pragma once

#include <CosmicHex/Handheld/PassAndPlay.hpp>
#include <CosmicHex/Handheld/TableGame.hpp>
#include <CosmicHex/Handheld/TurnLog.hpp>
#include <CosmicHex/Rules.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

struct TableSnapshot {
  State state;                        // (as the viewer may see it: viewFor)
  std::vector<std::string> lastMoves; // the newest last
  double lastThinkSeconds = 0;        // the last bot move's search
  bool paused = false;
  // Whose eyes it's for (-1: no one's: bots watched, or the console being
  // passed); the person the console is being passed to (-1: none), the
  // screens showing no one's cards until they take it; and whether it
  // shows everything (no people, or the game over)
  int viewer = -1, passTo = -1;
  bool seesAll = false;
  bool yourMove = false; // (the viewer's move)
  std::vector<CosmicHex::Action> moves;
  std::vector<std::string> moveText;
  // The game waits for the dice: the screen throws them with
  // this seed (a new one each roll) and sends back what they show (the
  // host's dice: your roll waits to be asked for, a new seed each time)
  bool waitingForDice = false;
  std::uint64_t diceSeed = 0;
  // The host throws the dice (a game between devices): the screens ask for
  // the roll as a move, and throw the dice to land on the faces it brings
  bool hostRolls = false;
  FirstRoll firstRoll; // (the dice that chose who goes first)
  // The game was under way before these screens came to it (a device joining
  // it again): none of the moves before then come as `played`, and nothing
  // of its start is shown
  bool underWay = false;
  // The moves made since the last snapshot, as made (the home die's face),
  // as the viewer may see them (redactFor)
  std::vector<TableGame::Played> played;
  // The last few turns, each in a line (TurnLog), and how many have ended
  // in all (one more than the last snapshot's: a turn just ended)
  std::vector<TurnLog::Turn> turns;
  int turnsEnded = 0;
  // A game between devices, bit n for player n: whom it waits for, their
  // device away (never the viewer), and whom a bot plays for meanwhile; and
  // after how long it plays (0: never, or this device wasn't told)
  std::uint8_t waitingFor = 0, botsFor = 0;
  int botAfterSeconds = 0;
  int botGames = 0;                // (the last bot move's simulated games, for measuring)
  GameBots::SearchTimes botSearch; // (and where its time went)
};

// The table as it is: `game`, the moves since the first `playedFrom` of
// its played(), held or not, its dice thrown from `seed` and how far it's
// got (the same game throws the same), as the one holding the console
// (`seats`) may see it
TableSnapshot snapshotOf(const TableGame &game, std::size_t playedFrom, bool paused,
                         std::uint64_t seed, const PassAndPlay &seats);

// What a snapshot shows that its viewer mayn't see, each in a line: none
// in a good run (the scripted runs' check). `people`: whether people play
// (else everything may be seen). Another player's cards or the deck known,
// the cards dealt to another or kept known, a move offered while the
// console is passed, or a viewer while it is
std::vector<std::string> secretsIn(const TableSnapshot &snapshot, bool people);

} // namespace CosmicHex::Handheld
