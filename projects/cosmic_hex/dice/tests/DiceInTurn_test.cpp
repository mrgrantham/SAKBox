// Dice thrown in turn: each lands showing the number chosen for it, rests
// where the rehearsal said, and stays put while the next is thrown
#include <CosmicHex/Dice/DiceInTurn.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <vector>

using namespace CosmicHex::Dice;

namespace {
// The number on top as drawn: the die's turn (numbers included) applied to
// each face's direction, whichever points most nearly up
int shownOnTop(const cyclone::Quaternion &q) {
  cyclone::Matrix4 m;
  m.setOrientationAndPos(q, cyclone::Vector3());
  int face = 0;
  double best = -2;
  for (int axis = 0; axis < 3; ++axis) {
    const double up = static_cast<double>(m.getAxisVector(axis).y);
    if (up > best) {
      best = up;
      face = axis + 1;
    }
    if (-up > best) {
      best = -up;
      face = 6 - axis;
    }
  }
  return face;
}
} // namespace

TEST(DiceInTurnTest, TheTurnPutsAFaceUp) {
  for (int face = 1; face <= 6; ++face)
    for (int up = 1; up <= 6; ++up) {
      // (a die resting with `up` on top; the numbers turned so `face` shows)
      cyclone::Quaternion resting; // (its +y up: 2 on top)
      const cyclone::Quaternion toUp = turnFaceTo(up, 2);
      cyclone::Quaternion body = toUp; // (a body turned so its `up` side is on top)
      body.normalise();
      cyclone::Quaternion drawn = body;
      drawn *= turnFaceTo(face, up);
      EXPECT_EQ(shownOnTop(drawn), face) << face << " " << up;
      (void)resting;
    }
}

TEST(DiceInTurnTest, EachLandsOnItsNumberAndStays) {
  DiceInTurn dice(1.0 / 30);
  const std::array<int, 4> wanted{5, 2, 6, 3};
  for (int i = 0; i < 4; ++i) {
    dice.throwDie(i, 1000 + static_cast<std::uint64_t>(i), wanted[static_cast<std::size_t>(i)]);
    int steps = 0;
    while (!dice.settled(i) && steps++ < 400)
      dice.step();
    ASSERT_TRUE(dice.settled(i));
    EXPECT_EQ(shownOnTop(dice.orientation(i)), wanted[static_cast<std::size_t>(i)]) << i;
  }
  // (the first still where it settled, after the others were thrown)
  for (int i = 0; i < 4; ++i)
    EXPECT_EQ(shownOnTop(dice.orientation(i)), wanted[static_cast<std::size_t>(i)]) << i;
}

TEST(DiceInTurnTest, ImpatientSetsItDownAtOnce) {
  DiceInTurn dice(1.0 / 30);
  dice.throwDie(0, 7, 4);
  dice.step();
  EXPECT_TRUE(dice.moving());
  dice.throwDie(1, 8, 1); // (the first set down where it would land)
  EXPECT_TRUE(dice.settled(0));
  EXPECT_EQ(shownOnTop(dice.orientation(0)), 4);
}

// In lanes: each die lands on its number inside its own lane
TEST(DiceInTurnTest, InLanesEachStaysInItsLane) {
  DiceInTurn dice(1.0 / 30, {.count = 4, .dieSize = 0.9});
  const std::array<int, 4> wanted{3, 6, 1, 4};
  for (int i = 0; i < 4; ++i) {
    dice.throwDie(i, 50 + static_cast<std::uint64_t>(i), wanted[static_cast<std::size_t>(i)]);
    int steps = 0;
    while (!dice.settled(i) && steps++ < 400)
      dice.step();
    ASSERT_TRUE(dice.settled(i));
    EXPECT_EQ(shownOnTop(dice.orientation(i)), wanted[static_cast<std::size_t>(i)]);
    const double x = static_cast<double>(dice.position(i).x);
    EXPECT_GT(x, dice.laneMiddle(i) - dice.laneWidth() / 2);
    EXPECT_LT(x, dice.laneMiddle(i) + dice.laneWidth() / 2);
  }
}

// In lanes, dice readied and thrown together (a tie thrown again): all in
// the air at once, each landing on its number in its own lane, where its
// rehearsal said
TEST(DiceInTurnTest, InLanesDiceAreThrownTogether) {
  DiceInTurn dice(1.0 / 30, {.count = 4, .dieSize = 0.85});
  dice.throwDie(0, 70, 2); // (an earlier throw, landed)
  while (dice.moving())
    dice.step();
  const std::array<int, 3> tied{1, 2, 3}, wanted{6, 6, 6};
  for (std::size_t i = 0; i < tied.size(); ++i)
    dice.ready(tied[i], 80 + i, wanted[i]);
  EXPECT_TRUE(dice.readied(2));
  EXPECT_FALSE(dice.thrown(2)); // (readied: not yet thrown)
  dice.throwReady();
  dice.step();
  for (const int die : tied) {
    EXPECT_TRUE(dice.thrown(die));
    EXPECT_FALSE(dice.settled(die)) << die; // (all three moving at once)
  }
  for (int steps = 0; dice.moving() && steps < 400; ++steps)
    dice.step();
  ASSERT_FALSE(dice.moving());
  for (std::size_t i = 0; i < tied.size(); ++i) {
    EXPECT_TRUE(dice.settled(tied[i]));
    EXPECT_EQ(shownOnTop(dice.orientation(tied[i])), wanted[i]);
    const double x = static_cast<double>(dice.position(tied[i]).x);
    EXPECT_GT(x, dice.laneMiddle(tied[i]) - dice.laneWidth() / 2);
    EXPECT_LT(x, dice.laneMiddle(tied[i]) + dice.laneWidth() / 2);
  }
  EXPECT_EQ(shownOnTop(dice.orientation(0)), 2); // (the earlier one where it lay)
}

// Pieces standing in the glass (a desktop's board, TrayObstacles): each
// die still lands on its number, in its lane, and never inside a piece;
// and some throws go otherwise than in the empty glass (they hit them)
TEST(DiceInTurnTest, PiecesInTheGlassChangeHowNotWhat) {
  const std::vector<Obstacle> pieces{
      {.x = -3.75, .z = -0.6, .halfWidth = 0.35, .halfDepth = 0.35, .height = 0.8},
      {.x = -1.25, .z = 0.4, .halfWidth = 0.4, .halfDepth = 0.4, .height = 1.0},
      {.x = 1.25, .z = -0.2, .halfWidth = 0.3, .halfDepth = 0.5, .height = 0.6},
      {.x = 3.75, .z = 0.8, .halfWidth = 0.35, .halfDepth = 0.35, .height = 0.8}};
  const std::array<int, 4> wanted{2, 5, 6, 1};
  int otherwise = 0;
  for (std::uint64_t seed = 1; seed <= 6; ++seed) {
    DiceInTurn empty(1.0 / 30, {.count = 4, .dieSize = 0.85});
    DiceInTurn dice(1.0 / 30, {.count = 4, .dieSize = 0.85}, pieces);
    for (int i = 0; i < 4; ++i) {
      empty.throwDie(i, seed * 10 + static_cast<std::uint64_t>(i),
                     wanted[static_cast<std::size_t>(i)]);
      dice.throwDie(i, seed * 10 + static_cast<std::uint64_t>(i),
                    wanted[static_cast<std::size_t>(i)]);
      bool apart = false;
      for (int steps = 0; !dice.settled(i) && steps < 400; ++steps) {
        dice.step();
        empty.step();
        const cyclone::Vector3 at = dice.position(i);
        // (its middle never inside a piece)
        for (const Obstacle &o : pieces)
          EXPECT_FALSE(std::abs(static_cast<double>(at.x) - o.x) < o.halfWidth &&
                       std::abs(static_cast<double>(at.z) - o.z) < o.halfDepth &&
                       static_cast<double>(at.y) < o.height)
              << "seed " << seed << " die " << i;
        if (!empty.settled(i) &&
            (empty.position(i) - at).magnitude() > static_cast<cyclone::real>(0.01))
          apart = true;
      }
      ASSERT_TRUE(dice.settled(i));
      EXPECT_EQ(shownOnTop(dice.orientation(i)), wanted[static_cast<std::size_t>(i)])
          << "seed " << seed << " die " << i;
      const double x = static_cast<double>(dice.position(i).x);
      EXPECT_GT(x, dice.laneMiddle(i) - dice.laneWidth() / 2);
      EXPECT_LT(x, dice.laneMiddle(i) + dice.laneWidth() / 2);
      otherwise += apart ? 1 : 0;
    }
  }
  EXPECT_GT(otherwise, 4); // (of 24 throws)
}
