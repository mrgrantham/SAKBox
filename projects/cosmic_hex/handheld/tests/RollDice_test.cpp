// A roll's dice: thrown, stepped on the clock until they settle, shown, the
// faces handed back once, the glass pulled away; skipping a stage at a time
#include <CosmicHex/Handheld/RollDice.hpp>

#include <gtest/gtest.h>

#include <cyclone/core.h>

#include <array>
#include <vector>

using namespace CosmicHex::Handheld;

TEST(RollDiceTest, ThrownShownSentAndPulled) {
  RollDice dice(1.0 / 60, 4);
  EXPECT_TRUE(dice.idle());
  dice.throwFrom(42, 0);
  EXPECT_EQ(dice.stage(), RollDice::Stage::Rolling);
  std::optional<std::pair<int, int>> sent;
  int times = 0;
  double now = 0;
  for (; now < 30 && !dice.idle(); now += 1.0 / 60)
    if (const auto faces = dice.update(now)) {
      sent = faces;
      ++times;
    }
  EXPECT_TRUE(dice.idle());
  ASSERT_TRUE(sent.has_value());
  EXPECT_EQ(times, 1); // (once)
  EXPECT_EQ(*sent, dice.rolled());
  EXPECT_GE(sent->first, 1);
  EXPECT_LE(sent->second, 6);
}

// The roll shown once the dice look still (DiceTray::looksStill), sooner
// than once they settled (as before), and the faces sent the same: what a
// glass from the same seed shows a moment (kSecondsShowing) after settling,
// when they were sent before
TEST(RollDiceTest, TheRollShowsOnceTheDiceLookStillTheSameRoll) {
  const double step = 1.0 / 60;
  double sooner = 0;
  for (std::uint64_t seed = 1; seed <= 40; ++seed) {
    CosmicHex::Dice::DiceTray before;
    before.throwDice(seed);
    double settledAt = 0;
    for (int i = 0; i < 60 * 15 && !before.settled(); ++i) {
      before.step(step);
      settledAt += step;
    }
    for (double shown = 0; shown < RollDice::kSecondsShowing; shown += step)
      before.step(step);
    RollDice dice(step, 4);
    dice.throwFrom(seed, 0);
    std::optional<std::pair<int, int>> sent;
    double shownAt = 0;
    for (double now = step; now < 30 && !sent; now += step) {
      sent = dice.update(now);
      if (dice.stage() == RollDice::Stage::Showing && shownAt == 0)
        shownAt = now;
    }
    ASSERT_TRUE(sent.has_value()) << "seed " << seed;
    EXPECT_EQ(*sent, before.faces()) << "seed " << seed;
    sooner += settledAt - shownAt;
  }
  EXPECT_GT(sooner / 40, 0.4); // (on average)
}

TEST(RollDiceTest, SkippingGoesAStageAtATime) {
  RollDice dice(1.0 / 60, 4);
  dice.throwFrom(7, 0);
  dice.skip(0); // (on to where they land, the roll shown)
  EXPECT_EQ(dice.stage(), RollDice::Stage::Showing);
  dice.skip(0); // (shown long enough: sent next frame)
  const auto faces = dice.update(1.0 / 60);
  ASSERT_TRUE(faces.has_value());
  EXPECT_EQ(dice.stage(), RollDice::Stage::Leaving);
  dice.skip(0);
  EXPECT_TRUE(dice.idle());
}

// A roll decided elsewhere (a host's): the dice land on its faces, sent
// back as them, and drawn showing them (the side turned up as they're
// drawn is the face asked for), whatever the throw
TEST(RollDiceTest, ThrownToLandOnAHostsRoll) {
  // (the side up as drawn: +x 1, -x 6, +y 2, -y 5, +z 3, -z 4, as DiceTray)
  const auto upFace = [](const cyclone::Quaternion &turn) {
    cyclone::Matrix4 drawn;
    drawn.setOrientationAndPos(turn, cyclone::Vector3());
    int face = 0;
    cyclone::real best = -2;
    for (int axis = 0; axis < 3; ++axis) {
      const cyclone::real up = drawn.getAxisVector(axis).y;
      const std::array<int, 3> positive{1, 2, 3};
      if (up > best) {
        best = up;
        face = positive[static_cast<std::size_t>(axis)];
      }
      if (-up > best) {
        best = -up;
        face = 7 - positive[static_cast<std::size_t>(axis)];
      }
    }
    return face;
  };
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    const std::pair<int, int> roll{static_cast<int>(seed % 6) + 1,
                                   static_cast<int>((seed * 5) % 6) + 1};
    RollDice dice(1.0 / 60, 4);
    dice.throwFrom(seed, 0, roll);
    std::optional<std::pair<int, int>> sent;
    for (double now = 1.0 / 60; now < 30 && !sent; now += 1.0 / 60) {
      if (dice.stage() == RollDice::Stage::Showing) {
        EXPECT_EQ(upFace(dice.tray().orientation(0)), roll.first) << "seed " << seed;
        EXPECT_EQ(upFace(dice.tray().orientation(1)), roll.second) << "seed " << seed;
      }
      sent = dice.update(now);
    }
    ASSERT_TRUE(sent.has_value()) << "seed " << seed;
    EXPECT_EQ(*sent, roll) << "seed " << seed;
  }
}

// Pieces in the way (a desktop's dice rolled on the board, bouncing off
// the pieces there): the roll is exactly what the same seed throws with
// nothing in the way, sent as it, and the dice drawn showing it, throw
// after throw from one RollDice as a game has it; the dice's way differs
// (they hit the pieces). So the pieces change how the dice land, never the
// roll, and the roll stays as fair as the empty glass's
TEST(RollDiceTest, PiecesInTheWayNeverChangeTheRoll) {
  const std::vector<CosmicHex::Dice::Obstacle> pieces{
      {.x = -1.5, .z = -1.0, .halfWidth = 0.4, .halfDepth = 0.4, .height = 0.8},
      {.x = -1.0, .z = 1.2, .halfWidth = 0.35, .halfDepth = 0.35, .height = 0.7},
      {.x = 1.5, .z = 0.0, .halfWidth = 0.4, .halfDepth = 0.6, .height = 1.0},
      {.x = 3.4, .z = -1.4, .halfWidth = 0.4, .halfDepth = 0.4, .height = 0.8}};
  const auto upFace = [](const cyclone::Quaternion &turn) {
    cyclone::Matrix4 drawn;
    drawn.setOrientationAndPos(turn, cyclone::Vector3());
    int face = 0;
    cyclone::real best = -2;
    for (int axis = 0; axis < 3; ++axis) {
      const cyclone::real up = drawn.getAxisVector(axis).y;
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
  };
  // A throw to its end, a frame at a time: the faces sent
  const auto rollOut = [&](RollDice &dice, double &now) {
    std::optional<std::pair<int, int>> sent;
    for (int frames = 0; frames < 60 * 30 && !dice.idle(); ++frames) {
      now += 1.0 / 60;
      if (const auto faces = dice.update(now))
        sent = faces;
      if (dice.stage() == RollDice::Stage::Showing) {
        EXPECT_EQ(upFace(dice.tray().orientation(0)), dice.rolled().first);
        EXPECT_EQ(upFace(dice.tray().orientation(1)), dice.rolled().second);
      }
    }
    return sent;
  };
  RollDice plain(1.0 / 60, 4), onTheBoard(1.0 / 60, 4);
  double plainNow = 0, boardNow = 0;
  int differ = 0;
  for (std::uint64_t seed = 1; seed <= 40; ++seed) {
    plain.throwFrom(seed, plainNow);
    onTheBoard.throwFrom(seed, boardNow, std::nullopt, pieces);
    // (the first second side by side: whether the dice went another way)
    bool apart = false;
    for (int frames = 0; frames < 60; ++frames) {
      plainNow += 1.0 / 60;
      boardNow += 1.0 / 60;
      plain.update(plainNow);
      onTheBoard.update(boardNow);
      for (int d = 0; d < 2; ++d)
        if ((plain.tray().position(d) - onTheBoard.tray().position(d)).magnitude() >
            static_cast<cyclone::real>(0.01))
          apart = true;
    }
    differ += apart ? 1 : 0;
    const auto a = rollOut(plain, plainNow), b = rollOut(onTheBoard, boardNow);
    ASSERT_TRUE(a.has_value()) << "seed " << seed;
    ASSERT_TRUE(b.has_value()) << "seed " << seed;
    EXPECT_EQ(*a, *b) << "seed " << seed;
  }
  EXPECT_GT(differ, 20); // (of 40: most throws hit a piece)
  // (and after a roll with pieces, one without throws in the empty glass)
  RollDice again(1.0 / 60, 4);
  double now = 0;
  again.throwFrom(5, now, std::nullopt, pieces);
  rollOut(again, now);
  again.throwFrom(6, now);
  EXPECT_FALSE(again.tray().hasObstacles());
}
