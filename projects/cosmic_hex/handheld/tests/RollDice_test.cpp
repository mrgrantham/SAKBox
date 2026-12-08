// A roll's dice: thrown, stepped on the clock until they settle, shown, the
// faces handed back once, the glass pulled away; skipping a stage at a time
#include <CosmicHex/Handheld/RollDice.hpp>

#include <gtest/gtest.h>

#include <cyclone/core.h>

#include <array>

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

TEST(RollDiceTest, SkippingGoesAStageAtATime) {
  RollDice dice(1.0 / 60, 4);
  dice.throwFrom(7, 0);
  dice.skip(0); // (on to where they land, the roll shown)
  EXPECT_EQ(dice.stage(), RollDice::Stage::Showing);
  dice.skip(0); // (shown long enough: sent next frame)
  const auto faces = dice.update(1.0 / 60);
  ASSERT_TRUE(faces.has_value());
  EXPECT_EQ(dice.stage(), RollDice::Stage::Pulling);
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
