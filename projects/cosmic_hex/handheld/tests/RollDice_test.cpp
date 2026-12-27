// A roll's dice: thrown, stepped on the clock until they settle, read where
// they lie, pulled into the roll's badge, its number shown, and only then the
// faces handed back, once; and what skipping does at each stage
#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/RollDice.hpp>

#include <gtest/gtest.h>

#include <cyclone/core.h>

#include <array>
#include <vector>

using namespace CosmicHex::Handheld;

using Stage = RollDice::Stage;

namespace {
constexpr double kFrame = 1.0 / 60;

// `dice` on, a frame at a time, till `stage` begins (or it's gone): when
double untilStage(RollDice &dice, Stage stage, double now) {
  while (dice.stage() != stage && !dice.idle() && now < 60)
    dice.update(now += kFrame);
  return now;
}
} // namespace

// The stages in order, each its time: the dice alone, then into their badge
// (RollExit), then the number, up for longer than a second after the badge's
// pop, then gone; the faces sent once, when the number has been shown and not
// before
TEST(RollDiceTest, TheNumberComesWithTheDiceAndTheFacesAreSentAfterIt) {
  RollDice dice(kFrame, 4);
  EXPECT_TRUE(dice.idle());
  dice.throwFrom(42, 0);
  ASSERT_EQ(dice.stage(), Stage::Rolling);
  std::vector<std::pair<Stage, double>> began{{Stage::Rolling, 0}};
  std::optional<std::pair<int, int>> sent;
  int times = 0;
  for (double now = kFrame; now < 30 && !dice.idle(); now += kFrame) {
    const auto faces = dice.update(now);
    if (dice.stage() != began.back().first)
      began.emplace_back(dice.stage(), now);
    if (faces) {
      EXPECT_EQ(dice.stage(), Stage::Going);
      EXPECT_EQ(began.back().second, now); // (as the number goes)
      sent = faces;
      ++times;
    }
  }
  ASSERT_TRUE(sent.has_value());
  EXPECT_EQ(times, 1);
  EXPECT_EQ(*sent, dice.rolled());
  EXPECT_GE(sent->first, 1);
  EXPECT_LE(sent->second, 6);
  const std::vector<std::pair<Stage, double>> stages{{Stage::Resting, RollDice::kSecondsResting},
                                                     {Stage::Leaving, RollExit::kSecondsToBadge},
                                                     {Stage::Showing, RollDice::kSecondsShowing},
                                                     {Stage::Going, RollDice::kSecondsGoing},
                                                     {Stage::Idle, 0}};
  ASSERT_EQ(began.size(), stages.size() + 1);
  for (std::size_t i = 0; i < stages.size(); ++i) {
    EXPECT_EQ(began[i + 1].first, stages[i].first) << i;
    if (i + 1 < stages.size()) {
      EXPECT_NEAR(began[i + 2].second - began[i + 1].second, stages[i].second, 1.5 * kFrame) << i;
    }
  }
  // (long enough to read; and the whole of it only slightly longer than the
  // 1.4 s it took when the number came first)
  EXPECT_GE(RollDice::kSecondsShowing - RollExit::kSecondsPop, 1.0);
  const double whole = began.back().second - began[1].second;
  EXPECT_GT(whole, 1.4);
  EXPECT_LT(whole, 2.05);
}

// The dice taken as at rest once they look still (DiceTray::looksStill),
// sooner than once they settled (as before), and the faces sent the same: what
// a glass from the same seed shows a second after settling
TEST(RollDiceTest, TheDiceRestOnceTheyLookStillTheSameRoll) {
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
    for (double after = 0; after < 1; after += step)
      before.step(step);
    RollDice dice(step, 4);
    dice.throwFrom(seed, 0);
    std::optional<std::pair<int, int>> sent;
    double restedAt = 0;
    for (double now = step; now < 30 && !sent; now += step) {
      sent = dice.update(now);
      if (dice.stage() == Stage::Resting && restedAt == 0)
        restedAt = now;
    }
    ASSERT_TRUE(sent.has_value()) << "seed " << seed;
    EXPECT_EQ(*sent, before.faces()) << "seed " << seed;
    sooner += settledAt - restedAt;
  }
  EXPECT_GT(sooner / 40, 0.4); // (on average)
}

// On a slow screen the dice roll slowly, as many steps a frame as they may take
// falling behind the clock, and still land: at 10 frames a second with both
// Animations and Bots at Quick (0.4 s of the game's clock a frame) every roll
// was taken for one that wouldn't settle and thrown again, for ever, and the
// game stopped there
TEST(RollDiceTest, TheDiceLandOnASlowScreenToo) {
  for (const double frame : {0.1, 0.4, 1.0})
    for (std::uint64_t seed = 1; seed <= 20; ++seed) {
      RollDice whole(kFrame, 4), dice(kFrame, 4);
      whole.throwFrom(seed, 0);
      dice.throwFrom(seed, 0);
      untilStage(whole, Stage::Showing, 0);
      int frames = 0;
      for (double now = 0; dice.stage() != Stage::Showing && frames < 200; ++frames)
        dice.update(now += frame);
      ASSERT_EQ(dice.stage(), Stage::Showing) << "seed " << seed << ", " << frame << " s a frame";
      EXPECT_EQ(dice.rolled(), whole.rolled()) << "seed " << seed << ", " << frame << " s a frame";
    }
}

// Skipped at any stage before the number, it's straight to the number, whole
// (the same roll, never sent unseen); from the number, on
TEST(RollDiceTest, SkippingGoesToTheNumberAndThenOn) {
  RollDice whole(kFrame, 4);
  whole.throwFrom(7, 0);
  untilStage(whole, Stage::Showing, 0);
  for (const Stage from : {Stage::Rolling, Stage::Resting, Stage::Leaving}) {
    RollDice dice(kFrame, 4);
    dice.throwFrom(7, 0);
    double now = untilStage(dice, from, 0);
    dice.skip(now);
    ASSERT_EQ(dice.stage(), Stage::Showing);
    EXPECT_FLOAT_EQ(dice.stageSeconds(), 0);
    EXPECT_EQ(dice.rolled(), whole.rolled());
    EXPECT_FALSE(dice.update(now += kFrame).has_value());
    ASSERT_EQ(dice.stage(), Stage::Showing);
    dice.skip(now); // (shown long enough: sent next frame)
    const auto faces = dice.update(now += kFrame);
    ASSERT_TRUE(faces.has_value());
    EXPECT_EQ(*faces, whole.rolled());
    EXPECT_EQ(dice.stage(), Stage::Going);
    dice.skip(now);
    EXPECT_TRUE(dice.idle());
  }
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
      if (dice.stage() != Stage::Rolling) {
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
      if (dice.stage() == Stage::Showing) {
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
