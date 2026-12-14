// The physics dice: a throw settles in a few seconds with a face
// from 1 to 6 on each die, the same seed throws the same, and the pull takes
// the container off the screen with the dice still in it
#include <CosmicHex/Dice/DiceTray.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <optional>
#include <vector>

using CosmicHex::Dice::DiceTray;

namespace {
constexpr double kStep = 1.0 / 60;
std::pair<int, int> throwAndSettle(DiceTray &tray, std::uint64_t seed) {
  tray.throwDice(seed);
  for (int i = 0; i < 60 * 15 && !tray.settled(); ++i)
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
    EXPECT_LT(tray.secondsToSettle(), 8) << "seed " << seed;
    // Both dice inside the glass, resting on the floor
    for (int d = 0; d < 2; ++d) {
      const auto at = tray.position(d);
      EXPECT_LT(std::abs(static_cast<double>(at.x)), DiceTray::kWidth / 2);
      EXPECT_LT(std::abs(static_cast<double>(at.z)), DiceTray::kDepth / 2);
      EXPECT_NEAR(static_cast<double>(at.y), DiceTray::kDieSize / 2, 0.1);
    }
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
      for (int i = 0; i < 15 / step && (settledAt == 0 || t < settledAt + 1); ++i) {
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
    for (int i = 0; i < 60 * 15 && !tray.settled(); ++i) {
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
