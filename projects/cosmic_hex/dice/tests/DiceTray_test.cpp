// The physics dice: a throw settles in a few seconds with a face
// from 1 to 6 on each die, the same seed throws the same, and the pull takes
// the container off the screen with the dice still in it
#include <CosmicHex/Dice/DiceTray.hpp>
#include <SeededRandom/Generator.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

using CosmicHex::Dice::DiceTray;

namespace {
constexpr double kStep = 1.0 / 60;
// Every throw is still by then: the app throws dice still moving after it
// again (RollDice::kMostSecondsRolling), and they'd be seen to jump back
constexpr double kMostSeconds = 8;
std::pair<int, int> throwAndSettle(DiceTray &tray, std::uint64_t seed) {
  tray.throwDice(seed);
  for (int i = 0; i < 60 * kMostSeconds && !tray.settled(); ++i)
    tray.step(kStep);
  EXPECT_TRUE(tray.settled()) << "seed " << seed;
  return tray.faces();
}
} // namespace

TEST(DiceTrayTest, AThrowSettlesOnFaces) {
  for (std::uint64_t seed = 1; seed <= 20; ++seed) {
    DiceTray tray;
    const auto [a, b] = throwAndSettle(tray, seed);
    EXPECT_GE(a, 1);
    EXPECT_LE(a, 6);
    EXPECT_GE(b, 1);
    EXPECT_LE(b, 6);
    EXPECT_LT(tray.secondsToSettle(), kMostSeconds) << "seed " << seed;
    // Both dice inside the glass, resting on the floor
    for (int d = 0; d < 2; ++d) {
      const auto at = tray.position(d);
      EXPECT_LT(std::abs(static_cast<double>(at.x)), DiceTray::kWidth / 2);
      EXPECT_LT(std::abs(static_cast<double>(at.z)), DiceTray::kDepth / 2);
      EXPECT_NEAR(static_cast<double>(at.y), DiceTray::kDieSize / 2, 0.1);
    }
  }
}

// Every throw ends with both dice lying flat on the floor, none stacked on
// the other nor propped against it or the glass (about one throw in a
// hundred was: no face is plainly on top of a die on its edge), at the
// app's steps on a 3DS and on a DS; within the time the app gives a throw;
// and once they look still, the roll shown, what's on top is what's there
// when they settle (no die is knocked over after)
TEST(DiceTrayTest, EveryDieEndsFlatOnTheFloor) {
  // (the slowest of 400,000, at a step or the other: two knocks each, and
  // near 10 s before the knock found the way with the most room)
  std::vector<std::uint64_t> seeds{1592879390, 1592876798, 1592977104, 1592773999, 1592832145};
  for (std::uint64_t seed = 1; seed <= 1500; ++seed)
    seeds.push_back(seed);
  for (const double step : {1.0 / 60, 1.0 / 30})
    for (const std::uint64_t seed : seeds) {
      DiceTray tray;
      tray.throwDice(seed);
      std::optional<std::pair<int, int>> shown;
      for (int i = 0; i < kMostSeconds / step && !tray.settled(); ++i) {
        tray.step(step);
        if (tray.looksStill() && !shown)
          shown = tray.faces();
      }
      ASSERT_TRUE(tray.settled()) << "seed " << seed << " step " << step;
      EXPECT_EQ(tray.faces(), shown) << "seed " << seed << " step " << step;
      for (int d = 0; d < 2; ++d) {
        EXPECT_NEAR(static_cast<double>(tray.position(d).y), DiceTray::kDieSize / 2, 0.02)
            << "seed " << seed << " die " << d << " step " << step;
        cyclone::Matrix4 turned;
        turned.setOrientationAndPos(tray.orientation(d), cyclone::Vector3());
        double upright = 0; // (how nearly straight up the likeliest of its axes is)
        for (int axis = 0; axis < 3; ++axis)
          upright = std::max(upright, std::abs(static_cast<double>(turned.getAxisVector(axis).y)));
        EXPECT_GT(upright, 0.99) << "seed " << seed << " die " << d << " step " << step;
      }
    }
}

// A seed throws the same way whatever compiled it: its numbers drawn in the
// order written (as a call's arguments they were drawn in the compiler's
// own order: another throw for the same seed on Windows)
TEST(DiceTrayTest, ASeedsNumbersAreDrawnInOrder) {
  constexpr std::uint64_t kSeed = 10;
  SeededRandom::Generator random(kSeed);
  const auto between = [&random](double low, double high) {
    return low + (high - low) * random.below(1u << 16) / double((1u << 16) - 1);
  };
  DiceTray tray;
  tray.throwDice(kSeed);
  for (int d = 0; d < 2; ++d) {
    const double z = (d == 0 ? -1 : 1) * between(0.6, 1.8);
    const double y = between(1.5, 3.2);
    EXPECT_NEAR(static_cast<double>(tray.position(d).z), z, 0.001) << d;
    EXPECT_NEAR(static_cast<double>(tray.position(d).y), y, 0.001) << d;
    std::array<double, 4> turn{};
    for (double &part : turn)
      part = between(-1, 1);
    const double length =
        std::sqrt(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2] + turn[3] * turn[3]);
    const cyclone::Quaternion is = tray.orientation(d);
    EXPECT_NEAR(static_cast<double>(is.r), turn[0] / length, 0.002) << d;
    EXPECT_NEAR(static_cast<double>(is.i), turn[1] / length, 0.002) << d;
    EXPECT_NEAR(static_cast<double>(is.j), turn[2] / length, 0.002) << d;
    EXPECT_NEAR(static_cast<double>(is.k), turn[3] / length, 0.002) << d;
    for (int i = 0; i < 6; ++i) // (its velocity and spin)
      (void)between(0, 1);
  }
}

TEST(DiceTrayTest, TheSameSeedThrowsTheSame) {
  DiceTray one, two;
  EXPECT_EQ(throwAndSettle(one, 42), throwAndSettle(two, 42));
  EXPECT_EQ(one.secondsToSettle(), two.secondsToSettle());
}

TEST(DiceTrayTest, ThePullTakesItOffScreen) {
  DiceTray tray;
  throwAndSettle(tray, 7);
  tray.startPull();
  for (int i = 0; i < 60 * 5 && !tray.offScreen(); ++i)
    tray.step(kStep);
  EXPECT_TRUE(tray.offScreen());
  // The dice stayed in the container (its walls hold them as it goes)
  for (int d = 0; d < 2; ++d)
    EXPECT_LE(std::abs(static_cast<double>(tray.position(d).x)), DiceTray::kWidth / 2);
}

// The dice look still sooner than they settle (about 0.4 s after they stop
// to the eye, where settled() waits out the last creep), and what's on top
// then is the roll: it never changes after, through to a second past
// settling (when the roll was read before), at the app's steps on a 3DS
// and on a DS
TEST(DiceTrayTest, TheDiceLookStillSoonerShowingTheRoll) {
  for (const double step : {1.0 / 60, 1.0 / 30}) {
    double sooner = 0;
    for (std::uint64_t seed = 1; seed <= 400; ++seed) {
      DiceTray tray;
      tray.throwDice(seed);
      std::optional<std::pair<int, int>> looked;
      double looksAt = 0, settledAt = 0, t = 0;
      for (int i = 0; i < (kMostSeconds + 1) / step && (settledAt == 0 || t < settledAt + 1); ++i) {
        tray.step(step);
        t += step;
        EXPECT_TRUE(!tray.settled() || tray.looksStill()) << "seed " << seed;
        if (tray.looksStill() && !looked) {
          looked = tray.faces();
          looksAt = t;
        }
        if (looked) {
          ASSERT_EQ(tray.faces(), *looked) << "seed " << seed << " at " << t;
        }
        if (tray.settled() && settledAt == 0)
          settledAt = t;
      }
      ASSERT_TRUE(looked.has_value()) << "seed " << seed;
      sooner += settledAt - looksAt;
    }
    EXPECT_GT(sooner / 400, 0.4) << step; // (on average)
  }
}

// The dice's hits heard as they're found (ImpactKnocks): a throw knocks
// several times, each as loud as it was hard and panned to where across
// the screen; settled, they're quiet
TEST(DiceTrayTest, AThrowKnocksAsTheDiceHit) {
  DiceTray tray;
  tray.throwDice(7);
  std::vector<Knock> knocks, all;
  for (int step = 0; step < 600 && !tray.settled(); ++step) {
    tray.step(1.0 / 60);
    tray.takeKnocks(knocks);
    all.insert(all.end(), knocks.begin(), knocks.end());
  }
  ASSERT_TRUE(tray.settled());
  EXPECT_GE(all.size(), 3u);
  for (const Knock &knock : all) {
    EXPECT_GT(knock.volume, 0);
    EXPECT_LE(knock.volume, 1);
    EXPECT_LE(std::abs(knock.pan), 0.8f);
  }
  for (int step = 0; step < 30; ++step)
    tray.step(1.0 / 60);
  tray.takeKnocks(knocks);
  EXPECT_TRUE(knocks.empty());
}

// Pieces standing in the glass (TrayObstacles): the dice bounce off them,
// never inside one, and still settle; an empty list is the empty glass
TEST(DiceTrayTest, DiceBounceOffWhatStandsInTheGlass) {
  using CosmicHex::Dice::Obstacle;
  const std::vector<Obstacle> pieces{
      {.x = -1.5, .z = -1.0, .halfWidth = 0.4, .halfDepth = 0.4, .height = 0.8},
      {.x = -1.0, .z = 1.2, .halfWidth = 0.35, .halfDepth = 0.35, .height = 0.7},
      {.x = 1.5, .z = 0.0, .halfWidth = 0.4, .halfDepth = 0.6, .height = 1.0},
      {.x = 3.4, .z = -1.4, .halfWidth = 0.4, .halfDepth = 0.4, .height = 0.8}};
  int differ = 0;
  for (std::uint64_t seed = 1; seed <= 20; ++seed) {
    DiceTray empty, none(std::vector<Obstacle>{}), tray(pieces);
    EXPECT_FALSE(none.hasObstacles());
    EXPECT_TRUE(tray.hasObstacles());
    empty.throwDice(seed);
    none.throwDice(seed);
    tray.throwDice(seed);
    bool apart = false;
    for (int i = 0; i < 60 * kMostSeconds && !tray.settled(); ++i) {
      empty.step(kStep);
      none.step(kStep);
      tray.step(kStep);
      for (int d = 0; d < 2; ++d) {
        EXPECT_EQ(empty.position(d).x, none.position(d).x); // (the same glass)
        const auto at = tray.position(d);
        for (const Obstacle &o : pieces)
          EXPECT_FALSE(std::abs(static_cast<double>(at.x) - o.x) < o.halfWidth &&
                       std::abs(static_cast<double>(at.z) - o.z) < o.halfDepth &&
                       static_cast<double>(at.y) < o.height)
              << "seed " << seed << " die " << d;
        if ((empty.position(d) - at).magnitude() > static_cast<cyclone::real>(0.01))
          apart = true;
      }
    }
    EXPECT_TRUE(tray.settled()) << "seed " << seed;
    differ += apart ? 1 : 0;
  }
  EXPECT_GT(differ, 10); // (most throws hit something)
}
