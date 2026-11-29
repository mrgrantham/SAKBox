// Each turn told in a line once it ends (TurnLog): its player's name as the
// cast says, its deeds in a few words, the same deed counted, "passed" for
// none; the start's placing left out; the last few kept; and a whole table's
// turns each logged once, in turn
#include <CosmicHex/Handheld/TableGame.hpp>
#include <CosmicHex/Handheld/TurnLog.hpp>

#include "TestTables.hpp"

#include <GameBots/Bots.hpp>
#include <SeededRandom/Generator.hpp>

#include <gtest/gtest.h>

#include <string>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using Kind = Action::Kind;

namespace {

Cast stars() { return {.names = {"Juno", "Vega", "Lyra", "Orion"}, .you = 0}; }

// `move` made in `state` by the rules, and logged
void made(TurnLog &log, State &state, const Action &move) {
  const State before = state;
  ASSERT_TRUE(Game::apply(state, move)) << describe(before, move);
  log.record(before, move, state);
}

} // namespace

TEST(TurnLogTest, ATurnIsItsDeedsInALineOnceItEnds) {
  TurnLog log(stars());
  // (logged by hand: Vega's turn, at their main part)
  State before = TestTables::atFirstMain();
  before.turn = 1;
  before.phase = Phase::Main;
  State after = before;
  log.record(before, {Kind::BuildShip}, after);
  log.record(before, {Kind::Move, 0, 1}, after);
  log.record(before, {Kind::Move, 0, 2}, after);
  log.record(before, {Kind::Settle}, after);
  EXPECT_EQ(log.ended(), 0); // (not yet: the turn goes on)
  after.turn = 2;
  log.record(before, {Kind::EndTurn}, after);
  ASSERT_EQ(log.ended(), 1);
  const TurnLog::Turn &turn = log.turns().back();
  EXPECT_EQ(turn.player, 1);
  EXPECT_EQ(turn.who, "Vega");
  EXPECT_EQ(turn.line(), "Vega: built a ship, moved a ship x2, built a station");
  // (a turn with nothing done: passed; yours named you)
  before.turn = 0;
  after.turn = 1;
  log.record(before, {Kind::EndTurn}, after);
  EXPECT_EQ(log.turns().back().line(), "You: passed");
}

TEST(TurnLogTest, TheStartsPlacingIsntATurn) {
  TurnLog log(stars());
  State state = newGame(4, agreedRules(boardR3(), 4));
  SeededRandom::Generator dealer(5);
  for (int guard = 0;
       guard < 200 && (state.phase == Phase::PlaceColony || state.phase == Phase::PlaceShip ||
                       state.phase == Phase::StartCardsDraw);
       ++guard)
    made(log, state,
         Game::currentPlayer(state) == GameBots::kDealer ? Game::dealerAction(state, dealer)
                                                         : Game::legalActions(state).front());
  EXPECT_EQ(log.ended(), 0);
  EXPECT_TRUE(log.turns().empty());
}

// A whole table of bots: every turn logged once, each the turn's player's,
// round the table in order; the last kKept kept
TEST(TurnLogTest, EveryTurnAtATableIsLogged) {
  TableSettings settings{.botIterations = 4, .seed = 3};
  settings.cast = stars();
  settings.cast.you = -1;
  TableGame game(settings);
  int turnsSeen = 0;
  for (int guard = 0; guard < 3000 && !game.over() && game.turnLog().ended() < 20; ++guard) {
    const int before = game.state().turn;
    const bool playing = game.state().phase != Phase::PlaceColony &&
                         game.state().phase != Phase::PlaceShip &&
                         game.state().phase != Phase::StartCardsDraw;
    ASSERT_TRUE(game.step().has_value());
    if (game.turnLog().ended() > turnsSeen) {
      ++turnsSeen;
      EXPECT_TRUE(playing);
      EXPECT_EQ(game.turnLog().ended(), turnsSeen); // (one at a time)
      const TurnLog::Turn &turn = game.turnLog().turns().back();
      EXPECT_EQ(turn.player, before);
      EXPECT_EQ(turn.who, settings.cast.names[static_cast<std::size_t>(before)]);
      EXPECT_FALSE(turn.what.empty());
    }
  }
  ASSERT_GE(turnsSeen, 9);
  EXPECT_EQ(game.turnLog().turns().size(), TurnLog::kKept);
  // (in turn: each the next player round the table)
  const auto &kept = game.turnLog().turns();
  for (std::size_t i = 1; i < kept.size(); ++i)
    EXPECT_EQ(kept[i].player, (kept[i - 1].player + 1) % game.state().players);
  // (and on to the screens, with how many have ended)
  const TableSnapshot snapshot = snapshotOf(game, 0, false, 1);
  EXPECT_EQ(snapshot.turns, kept);
  EXPECT_EQ(snapshot.turnsEnded, turnsSeen);
}
