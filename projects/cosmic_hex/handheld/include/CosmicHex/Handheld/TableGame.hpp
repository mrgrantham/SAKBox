// TableGame.hpp - a game of Cosmic Hex as a console plays it: some seats
// people, the rest bots, and the dealer's dice and draws, one move at a
// time, kept in an action log (so it can be saved, replayed, or watched in
// the balance lab), with each move in words for the screen.
//
//   TableGame game({.seats = {Seat::Person, Seat::Bot, Seat::Bot, Seat::Bot}});
//   while (!game.over()) {
//     if (game.waitingForPerson())
//       game.play(chosenMove);   // a legal move (Game::legalActions)
//     else
//       game.step();             // the dealer or a bot moves
//   }
//
// No padds and no screens: the console's app runs it on its own padd (a
// bot can think for a while), and the Mac's tests play it. A networked
// game's host runs one too (NetPlay's HostTable), its people's seats
// Remote: their moves come from their devices, and it throws the dice for
// everyone (dealDice).
#pragma once

#include <CosmicHex/Describe.hpp>
#include <CosmicHex/Handheld/Seating.hpp>
#include <CosmicHex/Handheld/TurnLog.hpp>
#include <CosmicHex/Rules.hpp>

#include <ActionLog/ActionLog.hpp>
#include <GameBots/Bots.hpp>
#include <SeededRandom/Generator.hpp>

#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

struct TableSettings {
  std::array<Seat, kMaxPlayers> seats{Seat::Bot, Seat::Bot, Seat::Bot, Seat::Bot};
  int players = 4;
  // How hard the bots think: simulated games a move (the Mac's batches use
  // 400; a console far fewer, to answer in about a second)
  int botIterations = 40;
  // Or by time: a bot thinks up to this many seconds a move (and at most
  // botIterations, which a fast machine reaches first); 0: by iterations
  // alone (the Mac's tests, which must play the same every run)
  double botSeconds = 0;
  // Each simulated game in a frame arena of this many bytes (GameBots'
  // Budget::frameArenaBytes; with the counting allocator linked, as on the
  // consoles); 0: none
  std::size_t frameArenaBytes = 0;
  // Time the bots' searches by phase (lastSearch(), for measuring)
  bool measureSearch = false;
  // How the bots score moves while searching (GameBots' Arithmetic: fixed
  // point is quicker without floating-point hardware, as on the DS)
  using Arithmetic = GameBots::Ismcts<Game>::Settings::Arithmetic;
  Arithmetic botArithmetic = Arithmetic::Double;
  std::uint64_t seed = 1;
  Board board = boardR3(); // (a choice from boardChoices())
  // The play style: the round played out once someone reaches
  // the target (the agreed rule), or the first to reach it wins at once
  bool finishRound = true;
  // Extra start resources by turn position (a board's seat bonus, if chosen)
  std::array<int, kMaxPlayers> seatBonus{};
  // Physics dice: the roll is thrown on screen (dice/DiceTray)
  // and given back with rollDice(), or the dealer throws when asked
  // (dealDice); off, the dealer rolls at random
  bool physicsDice = false;
  // Who goes first, when it's been settled before the table (a networked
  // game: the roll orders everyone and seats them so, the highest in seat
  // 0); none: the table's own roll (rollForFirst)
  std::optional<int> firstPlayer;
  // The points to win and where a home is exhausted, if not the agreed
  // rules' (Settings::winPoints, Settings::exhaustHomesAt): the scripted
  // runs' short games
  std::optional<int> winPoints, exhaustHomesAt;
  // Who's who in the moves' words (history()): the screens' names, the
  // person as "you"; none given, by seat
  Cast cast;
};

// The agreed rules for a table: its board, players and play style
Settings rulesFor(const TableSettings &settings);

// The moves a person can make in `state`: the rules' legal moves, and in
// their trading step the plain offers to anyone (one of a resource they
// hold for one of another, and two for one where they can), which the
// rules' own list leaves out (offers are too many for the bots' search).
// On a player's view of the game (viewFor), their own moves
std::vector<Action> personMovesIn(const State &state);

class TableGame {
public:
  explicit TableGame(const TableSettings &settings);

  const State &state() const { return play_.state(); }
  const TableSettings &settings() const { return settings_; }
  // The roll that chose who goes first
  const FirstRoll &firstRoll() const { return firstRoll_; }
  const ActionLog::Log<Game> &log() const { return play_.log(); }
  bool over() const { return Game::isOver(state()); }

  // Whether it's a person's move (theirs is the current player), and whose
  // (-1: none: a bot's, the dealer's, or the game over)
  bool waitingForPerson() const { return personToMove() >= 0; }
  int personToMove() const;
  // Whether the game waits for the dice to be thrown (physicsDice)
  bool waitingForDice() const;
  // The dice's faces once they've settled (1 to 6 each): false if the game
  // isn't waiting for them
  bool rollDice(int first, int second);
  // ...or the dealer's throw, from its own draws (a networked host decides
  // each roll so, and every device's dice are thrown to land on it): false
  // if the game isn't waiting for the dice
  bool dealDice();

  // Who plays a seat from now on (a networked game: a bot standing in for a
  // person whose device has gone, and the person again once it's back)
  void setSeat(int player, Seat seat);

  // The dealer's or a bot's move, made: what it was, or nothing if it's a
  // person's move or the game is over
  std::optional<Action> step();
  // What the screens show as one new state: the dealer's draws straight
  // through, then one player's move (the starting hands dealt on their
  // own, so their show holds the game before the first player places).
  // What it made: nothing (the game waits), the dealer's draws only, or a
  // player's move (a bot's search) too
  enum class Made : std::uint8_t { Nothing, Draws, PlayerMove };
  Made playOn();
  // The dealer's draws that follow a person's move or the dice, made at once
  // (a planet a ship reached turned over, a stolen card drawn), so the
  // screens get the move and what it brought as one new state: apart, the
  // second cut the first's pieces short
  void playDraws();
  // How long the last bot move's search took (playOn), in seconds
  double lastThinkSeconds() const { return lastThinkSeconds_; }

  // The moves a person can make now (personMovesIn)
  std::vector<Action> personMoves() const { return personMovesIn(state()); }

  // A person's move: false if it isn't theirs to make or isn't allowed
  bool play(const Action &move);

  // The last moves in words ("Lyra builds a station.", named as
  // TableSettings::cast says), oldest first: as many as the screens show
  // (TableSnapshot::lastMoves). Every move's words, kept all game, grew a
  // DS's heap by about 50 bytes a move
  static constexpr std::size_t kMovesInWords = 8;
  const std::vector<std::string> &history() const { return history_; }
  // How many moves have been made in all (the dealer's too)
  std::size_t movesMade() const { return movesMade_; }
  const Cast &cast() const { return settings_.cast; }
  // Each turn in a line, once it's ended (named as the cast says)
  const TurnLog &turnLog() const { return turnLog_; }
  // And as they were made: whose turn it was, and the move (the dealer's
  // too: the screen shows what the dice said, the home die's face, say).
  // In pieces (a deque), so a long game's list never needs one big block
  // to grow into, as a vector does each time it doubles
  struct Played {
    int player;
    Action action;
  };
  const std::deque<Played> &played() const { return played_; }

private:
  void record(const State &before, const Action &move);
  bool offeredByAPerson(const State &state) const;

  TableSettings settings_;
  FirstRoll firstRoll_; // (before play_: it says who goes first)
  ActionLog::Play<Game> play_;
  SeededRandom::Generator dealer_, bots_;
  GameBots::Ismcts<Game> ismcts_;
  GameBots::SearchTimes lastSearch_;

public:
  // The last bot move's simulated games, and the most its arena held in one
  int lastBotIterations() const { return ismcts_.lastIterations(); }
  std::size_t lastArenaPeak() const { return ismcts_.lastArenaPeak(); }
  // Where the last bot move's search spent its time (with measureSearch)
  const GameBots::SearchTimes &lastSearch() const { return lastSearch_; }

private:
  std::vector<std::string> history_; // (the last kMovesInWords)
  std::size_t movesMade_ = 0;
  std::deque<Played> played_;
  TurnLog turnLog_;
  double lastThinkSeconds_ = 0;
};

} // namespace CosmicHex::Handheld
