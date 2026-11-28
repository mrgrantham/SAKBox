// The D-pad's pointer on the board (BoardFocus): a step goes to the
// nearest target the way pressed; the fewest presses to a target found;
// and on both consoles' touch panels, every place and button the pointer
// can be on reached from every other, and from where it starts
#include <CosmicHex/Handheld/BoardFocus.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>

#include "TestTables.hpp"

#include <SeededRandom/Generator.hpp>

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using BoardFocus::Direction;
using BoardFocus::Target;

namespace {
Target button(BoardButtons::Button which, float x, float y) {
  return {.kind = Target::Kind::Button, .button = which, .at = {x, y}};
}
Target place(int index, float x, float y) {
  return {.kind = Target::Kind::Place, .place = Corner{Hex{0, 0}, index}, .at = {x, y}};
}
} // namespace

// Three in a row and one below: right goes along the row, down to the one
// below, nothing the way there's nothing
TEST(BoardFocusTest, AStepGoesToTheNearestThatWay) {
  const std::vector<Target> targets{place(0, 10, 10), place(1, 50, 12), place(2, 90, 10),
                                    button(BoardButtons::Button::EndTurn, 52, 80)};
  EXPECT_EQ(BoardFocus::step(targets, {10, 10}, Direction::Right), 1u);
  EXPECT_EQ(BoardFocus::step(targets, {50, 12}, Direction::Right), 2u);
  EXPECT_EQ(BoardFocus::step(targets, {50, 12}, Direction::Down), 3u);
  EXPECT_EQ(BoardFocus::step(targets, {52, 80}, Direction::Up), 1u);
  EXPECT_FALSE(BoardFocus::step(targets, {10, 10}, Direction::Left).has_value());
  EXPECT_FALSE(BoardFocus::step(targets, {10, 10}, Direction::Up).has_value());
}

// The fewest presses: the first of them; none to where it already is, or
// to a target past an index
TEST(BoardFocusTest, TheWayThereStartsWithTheFirstPress) {
  const std::vector<Target> targets{place(0, 10, 10), place(1, 50, 10), place(2, 90, 10),
                                    place(3, 90, 60)};
  EXPECT_EQ(BoardFocus::towards(targets, {10, 10}, 1), Direction::Right);
  EXPECT_EQ(BoardFocus::towards(targets, {90, 60}, 2), Direction::Up);
  EXPECT_EQ(BoardFocus::towards(targets, {50, 10}, 3), Direction::Down);
  EXPECT_FALSE(BoardFocus::towards({place(0, 10, 10)}, {10, 10}, 0).has_value());
  EXPECT_FALSE(BoardFocus::towards(targets, {10, 10}, 9).has_value());
  // (the same place or button, wherever it's drawn)
  EXPECT_TRUE(place(1, 0, 0).same(place(1, 50, 10)));
  EXPECT_FALSE(place(1, 0, 0).same(place(2, 0, 0)));
  EXPECT_FALSE(button(BoardButtons::Button::Build, 0, 0).same(place(0, 0, 0)));
}

namespace {
// Each target the D-pad can't take the pointer to, from `from` and from
// each other target, in words ("" when there's none)
std::string unreachable(const std::vector<Target> &targets, HexGrid::Point from) {
  std::string out;
  for (std::size_t goal = 0; goal < targets.size(); ++goal) {
    if (!BoardFocus::towards(targets, from, goal))
      out += "target " + std::to_string(goal) + " from the start; ";
    for (std::size_t at = 0; at < targets.size(); ++at)
      if (at != goal && !BoardFocus::towards(targets, targets[at].at, goal))
        out += "target " + std::to_string(goal) + " from " + std::to_string(at) + "; ";
  }
  return out;
}
} // namespace

// On a DS's touch panel and a 3DS's (the shared layout, scaled), every
// target is reached: the start's placing (every free corner marked, and the
// buttons), and the main part of a turn (your ships, and the buttons)
TEST(BoardFocusTest, EveryTargetIsReachedOnBothConsoles) {
  State placing = newGame(4, agreedRules(boardR3(), 4));
  SeededRandom::Generator dealer(3);
  while (placing.phase == Phase::StartCardsDraw)
    Game::apply(placing, Game::dealerAction(placing, dealer));
  ASSERT_EQ(placing.phase, Phase::PlaceColony);
  const State start = placing;
  const State main = TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  for (const auto &[width, height] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const BoardPicture map(width, height, ScratchPadd::TextureRecipe::Smoothing::Coarse);
    for (const State *state : {&start, &main}) {
      BottomScreen screen(width, height);
      screen.setMap(&map);
      screen.update(*state, Game::legalActions(*state), true);
      const std::vector<Target> targets = screen.boardTargets();
      EXPECT_GT(targets.size(), 4u) << width;
      EXPECT_EQ(unreachable(targets, screen.focusOrigin()), "")
          << width << " wide, phase " << static_cast<int>(state->phase);
    }
  }
}
