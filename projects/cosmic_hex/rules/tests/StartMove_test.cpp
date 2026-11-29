// The start's ships (Settings::startShipsInReverse, startMove): placed in
// reverse order or in turn order; and the start move, a starting ship
// moving at once once placed, by the usual move (the same moves, the same
// fuel boost rule), turning over what it touches where it stops before the
// setup goes on
#include <CosmicHex/Rules.hpp>

#include "TestGames.hpp"

#include <HexGrid/CornersAndEdges.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::TestGames;
using Kind = Action::Kind;

namespace {

// A game up to the first ship's placing
State atFirstShip(const Settings &settings) {
  State state = newGame(4, settings);
  EXPECT_TRUE(playOnUntil(state, [](const State &s) { return s.phase == Phase::PlaceShip; }));
  return state;
}

Settings startMoveRules() {
  Settings settings = agreedRules(boardR3());
  settings.startMove = true;
  return settings;
}

// Whether a corner touches a planet or a zone tile still face down
bool byAFaceDownTile(const State &state, Corner corner) {
  for (Hex hex : HexGrid::hexesTouching(corner)) {
    const int planet = planetIndex(state, hex), site = siteIndex(state, hex);
    if ((planet >= 0 && !state.planets[static_cast<std::size_t>(planet)].flipped) ||
        (site >= 0 && !state.zone[static_cast<std::size_t>(site)].flipped))
      return true;
  }
  return false;
}

// The Move actions in a list
std::vector<Action> movesIn(const std::vector<Action> &actions) {
  std::vector<Action> out;
  std::copy_if(actions.begin(), actions.end(), std::back_inserter(out),
               [](const Action &a) { return a.kind == Kind::Move; });
  return out;
}

// A placing of the ship on a corner by nothing face down (no draws come)
Action quietPlacing(const State &state) {
  for (const Action &place : Game::legalActions(state))
    if (!byAFaceDownTile(state, boardCorners()[static_cast<std::size_t>(place.a)]))
      return place;
  ADD_FAILURE() << "no quiet corner";
  return {};
}

} // namespace

// The ships in reverse order (the last to play chooses first), or with
// startShipsInReverse off in turn order, from the first player
TEST(StartMoveTest, TheShipsOrderIsASetting) {
  const auto shipOrder = [](bool reverse) {
    Settings settings = cornerSettings();
    settings.startShipsInReverse = reverse;
    State state = newGame(4, settings, 1);
    std::vector<int> order;
    while (state.phase == Phase::PlaceColony || state.phase == Phase::PlaceShip) {
      if (state.phase == Phase::PlaceShip)
        order.push_back(state.turn);
      EXPECT_TRUE(Game::apply(state, Game::legalActions(state).front()));
    }
    return order;
  };
  EXPECT_EQ(shipOrder(true), (std::vector<int>{0, 3, 2, 1}));
  EXPECT_EQ(shipOrder(false), (std::vector<int>{1, 2, 3, 0}));
}

// Placed, the ship moves at once: its moves are the ones the usual move
// gives it (the same as in its owner's turn), and only its
TEST(StartMoveTest, APlacedShipMovesAtOnceByTheUsualMove) {
  State state = atFirstShip(startMoveRules());
  const int placer = state.turn;
  ASSERT_TRUE(Game::apply(state, quietPlacing(state)));
  EXPECT_EQ(state.phase, Phase::StartMove);
  EXPECT_EQ(state.turn, placer);
  const std::vector<Action> moves = Game::legalActions(state);
  ASSERT_FALSE(moves.empty());
  EXPECT_EQ(movesIn(moves).size(), moves.size()); // (moves only)
  // (as the main part of a turn lists them)
  State inATurn = state;
  inATurn.phase = Phase::Main;
  EXPECT_EQ(movesIn(Game::legalActions(inATurn)), moves);
  EXPECT_FALSE(Game::apply(state, Action{Kind::EndTurn}));
  EXPECT_FALSE(Game::apply(state, Action{Kind::PlaceShip, moves.front().b}));
}

// The move's stop turns over what it touches; then the next player places,
// and the ship moves again on its owner's first turn
TEST(StartMoveTest, TheStartMoveTurnsOverWhereItStops) {
  State state = atFirstShip(startMoveRules());
  const int placer = state.turn, step = state.setupStep;
  ASSERT_TRUE(Game::apply(state, quietPlacing(state)));
  const std::vector<Action> moves = Game::legalActions(state);
  const auto byATile = std::find_if(moves.begin(), moves.end(), [&](const Action &move) {
    return byAFaceDownTile(state, boardCorners()[static_cast<std::size_t>(move.b)]);
  });
  ASSERT_NE(byATile, moves.end());
  ASSERT_TRUE(Game::apply(state, *byATile));
  EXPECT_TRUE(state.phase == Phase::PlanetDraw || state.phase == Phase::ZoneDraw);
  ASSERT_TRUE(playOnUntil(state, [&](const State &s) { return s.setupStep > step; }));
  const Corner stop = boardCorners()[static_cast<std::size_t>(byATile->b)];
  EXPECT_FALSE(byAFaceDownTile(state, stop));
  EXPECT_GT(state.player[static_cast<std::size_t>(placer)].badgesEarned, 0);
  EXPECT_EQ(state.phase, Phase::PlaceShip);
  EXPECT_NE(state.turn, placer);
  EXPECT_EQ(state.ships.back().corner, stop);
  EXPECT_FALSE(state.ships.back().moved);
}

// The start move is in the first round: a fuel boosts it only when the
// first round's boost is on
TEST(StartMoveTest, TheStartMoveBoostsAsTheFirstRoundDoes) {
  const auto movesWithFuel = [](bool firstRoundBoost) {
    Settings settings = startMoveRules();
    settings.firstRoundBoost = firstRoundBoost;
    State state = atFirstShip(settings);
    state.player[static_cast<std::size_t>(state.turn)].resources = {0, 0, 1, 0, 0};
    EXPECT_TRUE(Game::apply(state, quietPlacing(state)));
    return Game::legalActions(state).size();
  };
  EXPECT_GT(movesWithFuel(true), movesWithFuel(false));
}

// Without the start move, a placed ship waits (the setup goes straight on)
TEST(StartMoveTest, WithoutItThePlacingGoesOn) {
  Settings settings = startMoveRules();
  settings.startMove = false;
  State state = atFirstShip(settings);
  const int placer = state.turn;
  ASSERT_TRUE(Game::apply(state, quietPlacing(state)));
  EXPECT_EQ(state.phase, Phase::PlaceShip);
  EXPECT_NE(state.turn, placer);
}

// Tried with it: the start move kept off planets' corners, and nothing
// turned over where the ship is placed (only where its move stops)
TEST(StartMoveTest, ItsVariantsKeepOffPlanetsAndTurnOverOnlyWhereItStops) {
  Settings settings = startMoveRules();
  settings.startMoveByPlanets = false;
  settings.startPlacingTurnsOver = false;
  const State atPlacing = atFirstShip(settings);
  // (a corner by a find, with a move away from the planets: some have none,
  // and the start move is then skipped)
  State state;
  for (const Action &place : Game::legalActions(atPlacing)) {
    state = atPlacing;
    if (byAFaceDownTile(state, boardCorners()[static_cast<std::size_t>(place.a)]) &&
        Game::apply(state, place) && state.phase == Phase::StartMove)
      break;
  }
  ASSERT_EQ(state.phase, Phase::StartMove); // (nothing turned over)
  const std::vector<Action> moves = Game::legalActions(state);
  ASSERT_FALSE(moves.empty());
  for (const Action &move : moves) {
    const Corner to = boardCorners()[static_cast<std::size_t>(move.b)];
    EXPECT_EQ(planetsAt(state, to), 0);
  }
}

// Both settings in the settings' line, and read back (the line as before
// when they're the defaults)
TEST(StartMoveTest, TheStartsSettingsReadBack) {
  Settings settings = startMoveRules();
  settings.startShipsInReverse = false;
  const auto read = settingsFromLine(settingsLine(settings));
  ASSERT_TRUE(read.has_value());
  EXPECT_TRUE(read->startMove);
  EXPECT_FALSE(read->startShipsInReverse);
  settings.startMoveByPlanets = false;
  settings.startPlacingTurnsOver = false;
  const auto variants = settingsFromLine(settingsLine(settings));
  ASSERT_TRUE(variants.has_value());
  EXPECT_FALSE(variants->startMoveByPlanets);
  EXPECT_FALSE(variants->startPlacingTurnsOver);
  EXPECT_EQ(settingsLine(Settings{}).find("startships"), std::string::npos);
}
