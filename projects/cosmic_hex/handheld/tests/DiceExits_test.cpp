// DiceExits_test.cpp - the dice's exits: a roll's pulled under its badge and
// warped up into it (RollExit), who goes first's warping out (WarpOut)
#include <CosmicHex/Handheld/DiceExits.hpp>

#include <CosmicHex/Dice/DiceTray.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/RollDice.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>
#include <CosmicHex/Handheld/TableEffects.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

using namespace CosmicHex::Handheld;
namespace Scene = ScratchPadd::Scene;
using Phase = RollExit::Phase;

namespace {
// (a hair into a beat: the beats' ends are sums of float constants)
constexpr float kHair = 1e-4f;
constexpr float kHalfDie = static_cast<float>(CosmicHex::Dice::DiceTray::kDieSize / 2);

// A desktop's board seen from in front, its dice on the table, and a DS's
// glass in front of its board, each with its badge
struct Floor {
  Scene::Camera camera;
  float width, height;
  Scene::Transform floor;
  BadgeSpot badge;
};
Floor desktopTable() {
  const Scene::Camera camera{.eye = {1, 8, 9}, .target = {1, 0, 0}};
  return {camera, 1104, 900, trayOnTable(camera, camera.target), {552, 330, 100}};
}
Floor dsGlass() {
  const Scene::Camera camera{.eye = {0, 7, 6}, .target = {0, 0, 0}};
  const Scene::Transform glass = glassFrame(camera, 256.0f / 192, 10, 6);
  const auto middle = onScreen(camera, 256, 192, glass.apply({0, 0, 0}));
  return {camera, 256, 192, glass, {(*middle)[0], (*middle)[1], 42}};
}

// Two dice at rest, apart, one on its edge (as the physics leaves them)
constexpr std::array<Scene::Vector3, 2> kResting{Scene::Vector3{-3, kHalfDie, 1.2f},
                                                 Scene::Vector3{2.5f, 0.85f, -1}};

std::array<float, 2> screenOf(const Floor &f, const Scene::Vector3 &at) {
  const auto point = onScreen(f.camera, f.width, f.height, at);
  EXPECT_TRUE(point.has_value());
  return point.value_or(std::array<float, 2>{-1e6f, -1e6f});
}

// How much of a die is inside a piece at its worst, from a frame into the
// exit until it's gone (0: it clears them all): points all through it, and
// the pieces a hair smaller (it may rest touching one)
float mostInside(const Floor &f, const RollExitPlaces &places,
                 const std::array<Scene::Transform, 2> &poses,
                 std::span<const CosmicHex::Dice::Obstacle> pieces) {
  constexpr int kAcross = 7;
  constexpr float kTouch = 0.04f, kFrame = 1.0f / 240;
  const auto along = [](int i) { return kHalfDie * (2.0f * static_cast<float>(i) / 6 - 1); };
  const Scene::Vector3 middle = f.floor.position(), right = f.floor.applyToDirection({1, 0, 0}),
                       up = f.floor.applyToDirection({0, 1, 0}),
                       nearer = f.floor.applyToDirection({0, 0, 1});
  const auto squared = static_cast<float>(right.dot(right));
  float most = 0;
  for (int d = 0; d < 2; ++d)
    for (float s = kFrame; s < 0.3f; s += kFrame) {
      const LeavingDie die =
          rollDieLeaving(f.camera, places, d, poses[static_cast<std::size_t>(d)], s);
      int inside = 0;
      for (int i = 0; i < kAcross * kAcross * kAcross; ++i) {
        const Scene::Vector3 off =
            die.where.apply(
                {along(i % kAcross), along(i / kAcross % kAcross), along(i / kAcross / kAcross)}) -
            middle;
        const float x = static_cast<float>(off.dot(right)) / squared,
                    y = static_cast<float>(off.dot(up)) / squared,
                    z = static_cast<float>(off.dot(nearer)) / squared;
        inside += std::ranges::any_of(pieces, [&](const CosmicHex::Dice::Obstacle &piece) {
          return std::abs(x - static_cast<float>(piece.x)) + kTouch <
                     static_cast<float>(piece.halfWidth) &&
                 std::abs(z - static_cast<float>(piece.z)) + kTouch <
                     static_cast<float>(piece.halfDepth) &&
                 y > 0 && y + kTouch < static_cast<float>(piece.height);
        });
      }
      most = std::max(most, static_cast<float>(inside) / (kAcross * kAcross * kAcross));
    }
  return most;
}

// A piece on a desktop's table (its units: a station's and a colony's size)
CosmicHex::Dice::Obstacle stationAt(double x, double z) {
  return {.x = x, .z = z, .halfWidth = 0.33, .halfDepth = 0.33, .height = 0.67};
}
CosmicHex::Dice::Obstacle colonyAt(double x, double z) {
  return {.x = x, .z = z, .halfWidth = 0.4, .halfDepth = 0.4, .height = 1.27};
}
std::array<Scene::Transform, 2> posesOf(const Floor &f,
                                        const std::array<Scene::Vector3, 2> &resting) {
  return {dieOnGlass(f.floor, resting[0], {1, 0, 0, 0}, 0),
          dieOnGlass(f.floor, resting[1], {1, 0, 0, 0}, 0)};
}
} // namespace

// The four beats, 0.4 s in all, in order: pulled under the badge (0.15 s),
// crouching (0.05 s), warped up into it (0.1 s: there at 0.3 s, as the number
// comes), the badge's pop (0.1 s)
TEST(DiceExits, ARollsExitHasFourBeatsInOrder) {
  EXPECT_NEAR(RollExit::kSeconds, 0.4f, 1e-6f);
  EXPECT_NEAR(RollExit::kSecondsPull, 0.15f, 1e-6f);
  EXPECT_NEAR(RollExit::kSecondsCrouch, 0.05f, 1e-6f);
  EXPECT_NEAR(RollExit::kSecondsWarp, 0.1f, 1e-6f);
  EXPECT_NEAR(RollExit::kSecondsPop, 0.1f, 1e-6f);
  EXPECT_NEAR(RollExit::kSecondsToBadge, 0.3f, 1e-6f);
  const auto phase = [](float s) { return RollExit::at(s).phase; };
  EXPECT_EQ(phase(0), Phase::Pull);
  EXPECT_EQ(phase(0.15f - kHair), Phase::Pull);
  EXPECT_EQ(phase(0.15f + kHair), Phase::Crouch);
  EXPECT_EQ(phase(0.2f - kHair), Phase::Crouch);
  EXPECT_EQ(phase(0.2f + kHair), Phase::Warp);
  EXPECT_EQ(phase(0.3f - kHair), Phase::Warp);
  EXPECT_EQ(phase(0.3f + kHair), Phase::Pop);
  EXPECT_EQ(phase(0.4f - kHair), Phase::Pop);
  EXPECT_EQ(phase(0.4f + kHair), Phase::Done);
  EXPECT_NEAR(RollExit::at(0.075f).t, 0.5f, 1e-4f);
  EXPECT_NEAR(RollExit::at(0.25f).t, 0.5f, 1e-4f);
}

// The pull: a wind-up first (back a little, leaning away: anticipation),
// then dragged all the way, leaning into it and lifted along an arc, and
// upright and down on the floor as it arrives
TEST(DiceExits, ThePullWindsUpThenDragsThemUnderTheBadge) {
  const DieShape windUp = rollExitShape(0.025f);
  EXPECT_LT(windUp.along, 0);
  EXPECT_LT(windUp.lean, 0);
  const DieShape dragged = rollExitShape(0.1f);
  EXPECT_GT(dragged.along, 0.3f);
  EXPECT_GT(dragged.lean, 0);
  EXPECT_GT(dragged.lift, 0);
  const DieShape arrived = rollExitShape(0.15f - kHair);
  EXPECT_NEAR(arrived.along, 1, 1e-3f);
  EXPECT_NEAR(arrived.lean, 0, 1e-2f);
  EXPECT_NEAR(arrived.lift, 0, 1e-2f);
  for (float s = 0; s < 0.15f; s += 0.005f) {
    EXPECT_FLOAT_EQ(rollExitShape(s).tall, 1) << s; // (rigid while it's dragged)
    EXPECT_FLOAT_EQ(rollExitShape(s).light, 0) << s;
  }
}

// The crouch squashes them (shorter, wider), and the warp stretches them
// tall and thin into streaks of light, fading as they go; gone in the pop
TEST(DiceExits, TheyCrouchThenWarpUpAsStreaksOfLight) {
  const DieShape crouched = rollExitShape(0.2f - kHair);
  EXPECT_LT(crouched.tall, 0.8f);
  EXPECT_GT(crouched.wide, 1.15f);
  EXPECT_FLOAT_EQ(crouched.along, 1);
  float tallBefore = crouched.tall, shownBefore = 1;
  for (float s = 0.2f + kHair; s < 0.3f; s += 0.01f) {
    const DieShape warp = rollExitShape(s);
    EXPECT_FLOAT_EQ(warp.light, 1) << s;
    EXPECT_GE(warp.tall, tallBefore) << s;
    EXPECT_LE(warp.shown, shownBefore) << s;
    tallBefore = warp.tall;
    shownBefore = warp.shown;
  }
  const DieShape last = rollExitShape(0.3f - kHair);
  EXPECT_GT(last.tall, 2.5f);
  EXPECT_LT(last.wide, 0.2f);
  EXPECT_NEAR(last.rise, 1, 1e-2f);
  EXPECT_LT(last.shown, 0.01f);
  EXPECT_FLOAT_EQ(rollExitShape(0.35f).shown, 0);
  EXPECT_FLOAT_EQ(rollExitShape(1).shown, 0);
}

// The beam reaches down in the wind-up, holds while it drags and they
// crouch, goes up with them; the badge comes with it, there by the time they're
// under it, and swells past its size and back in the pop (follow-through),
// dipping a little under on the way
TEST(DiceExits, TheBeamReachesDownAndTheBadgePops) {
  EXPECT_FLOAT_EQ(beamShown(0), 0);
  EXPECT_LT(beamReach(0.01f), 1);
  EXPECT_FLOAT_EQ(beamReach(0.06f), 1);
  EXPECT_FLOAT_EQ(beamShown(0.17f), 1);
  EXPECT_LT(beamShown(0.28f), 0.3f);
  EXPECT_FLOAT_EQ(beamShown(0.32f), 0);
  EXPECT_FLOAT_EQ(badgeSwell(0), 0);
  EXPECT_GT(badgeSwell(0.075f), 0.5f);
  for (const float s : {0.15f, 0.2f, 0.29f, 0.41f})
    EXPECT_FLOAT_EQ(badgeSwell(s), 1) << s;
  float most = 1, least = 1;
  for (float s = 0.3f; s < 0.4f; s += 0.002f) {
    most = std::max(most, badgeSwell(s));
    least = std::min(least, badgeSwell(s));
  }
  EXPECT_GT(most, 1.2f);
  EXPECT_LT(most, 1.3f);
  EXPECT_LT(least, 1);
  EXPECT_GT(least, 0.9f);
  EXPECT_NEAR(badgeSwell(0.4f - kHair), 1, 1e-2f);
}

// Where they go, on a desktop's table and on a DS's glass: pulled to just
// under the badge, side by side (the one on the left to the left: they
// never cross), crouching there on the floor, and ending in the badge's
// middle as they vanish
TEST(DiceExits, TheDiceArePulledUnderTheBadgeAndEndInIt) {
  for (const Floor &f : {desktopTable(), dsGlass()}) {
    const RollExitPlaces places =
        rollExitPlaces(f.camera, f.width, f.height, f.floor, kResting, kHalfDie, f.badge);
    std::array<Scene::Transform, 2> poses;
    for (std::size_t d = 0; d < 2; ++d)
      poses[d] = dieOnGlass(f.floor, kResting[d], {1, 0, 0, 0}, 0);
    for (std::size_t d = 0; d < 2; ++d) {
      const auto under = screenOf(f, places.under[d]);
      EXPECT_GT(under[1], f.badge.y + f.badge.radius) << f.width;
      EXPECT_LT(under[1], f.height) << f.width;
      EXPECT_NEAR(under[0], f.badge.x, f.badge.radius) << f.width;
      const auto into = screenOf(f, places.into[d]);
      EXPECT_NEAR(into[0], f.badge.x, 0.5f) << f.width;
      EXPECT_NEAR(into[1], f.badge.y, 0.5f) << f.width;
      // (on the floor, as high as they rested)
      EXPECT_NEAR(static_cast<float>(
                      (places.under[d] - f.floor.apply({0, kHalfDie, 0})).dot(places.floorUp)),
                  0, 1e-3f)
          << f.width;
    }
    // (left stays left)
    const auto left0 = screenOf(f, places.from[0])[0] < screenOf(f, places.from[1])[0];
    EXPECT_EQ(screenOf(f, places.under[0])[0] < screenOf(f, places.under[1])[0], left0);
    // The dice themselves: where they rest at the start, under the badge
    // once pulled, in its middle at the warp's end
    for (int d = 0; d < 2; ++d) {
      const auto i = static_cast<std::size_t>(d);
      const auto middleAt = [&](float s) {
        return screenOf(f, rollDieLeaving(f.camera, places, d, poses[i], s).where.position());
      };
      const auto rested = screenOf(f, places.from[i]), start = middleAt(0);
      EXPECT_NEAR(start[0], rested[0], 0.5f) << f.width;
      EXPECT_NEAR(start[1], rested[1], 0.5f) << f.width;
      const auto pulled = middleAt(0.15f - kHair), under = screenOf(f, places.under[i]);
      EXPECT_NEAR(pulled[0], under[0], 1) << f.width;
      EXPECT_NEAR(pulled[1], under[1], 1) << f.width;
      // (crouched, lower: its foot stays on the floor)
      EXPECT_GT(middleAt(0.2f - kHair)[1], under[1]) << f.width;
      const auto end = middleAt(0.3f - kHair);
      EXPECT_NEAR(end[0], f.badge.x, 1) << f.width;
      EXPECT_NEAR(end[1], f.badge.y, 1) << f.width;
      EXPECT_LT(rollDieLeaving(f.camera, places, d, poses[i], 0.3f - kHair).shown, 0.01f);
      // (its shadow going with its light)
      EXPECT_FLOAT_EQ(rollDieLeaving(f.camera, places, d, poses[i], 0).shadow, 1);
      EXPECT_LT(rollDieLeaving(f.camera, places, d, poses[i], 0.28f).shadow, 0.2f);
    }
    // The beam from the badge down round where they're pulled
    EXPECT_FLOAT_EQ(places.beam.x, f.badge.x);
    EXPECT_LT(places.beam.top, f.badge.y + f.badge.radius);
    EXPECT_GT(places.beam.bottom, screenOf(f, places.under[0])[1]);
    EXPECT_GT(places.beam.bottomHalf, std::abs(screenOf(f, places.under[0])[0] - f.badge.x));
  }
}

// On a desktop's table a piece in their way is glided over: one between a
// die and the badge, one beside where a die rests (either side of it), one
// where they're pulled to, one behind that, where they warp up. Without the
// lift each of them is gone through
TEST(DiceExits, TheyreCarriedOverThePiecesInTheirWay) {
  const Floor f = desktopTable();
  const auto poses = posesOf(f, kResting);
  const RollExitPlaces along =
      rollExitPlaces(f.camera, f.width, f.height, f.floor, kResting, kHalfDie, f.badge);
  EXPECT_FLOAT_EQ(along.over, 0);
  // (where they're pulled to, on the table)
  const Scene::Vector3 right = f.floor.applyToDirection({1, 0, 0}),
                       nearer = f.floor.applyToDirection({0, 0, 1});
  const Scene::Vector3 off = along.under[0] - f.floor.position();
  const auto squared = static_cast<double>(right.dot(right));
  const double underX = static_cast<double>(off.dot(right)) / squared,
               underZ = static_cast<double>(off.dot(nearer)) / squared;
  const std::vector<std::vector<CosmicHex::Dice::Obstacle>> layouts{
      {stationAt((-3 + underX) / 2, (1.2 + underZ) / 2)},
      {colonyAt((-3 + underX) / 2, (1.2 + underZ) / 2)},
      {stationAt(-3 + 0.95, 1.2)},
      {colonyAt(-3 - 1.02, 1.2)},
      {colonyAt(underX, underZ)},
      {colonyAt(underX, underZ - 0.9)},
      {stationAt(underX + 0.3, underZ), colonyAt((-3 + underX) / 2, (1.2 + underZ) / 2)}};
  for (std::size_t i = 0; i < layouts.size(); ++i) {
    const auto &pieces = layouts[i];
    EXPECT_GT(mostInside(f, along, poses, pieces), 0) << i; // (gone through, along the table)
    const RollExitPlaces over =
        rollExitPlaces(f.camera, f.width, f.height, f.floor, kResting, kHalfDie, f.badge, pieces);
    EXPECT_FLOAT_EQ(mostInside(f, over, poses, pieces), 0) << i;
    // (over the tallest in their way, and no higher than it needs)
    double tallest = 0;
    for (const CosmicHex::Dice::Obstacle &piece : pieces)
      tallest = std::max(tallest, piece.height * static_cast<double>(right.length()));
    EXPECT_GT(over.over, tallest) << i;
    EXPECT_LT(over.over, tallest + 0.25) << i;
    for (std::size_t d = 0; d < 2; ++d) {
      // (seen in the same places under the badge and in it)
      const auto under = screenOf(f, over.under[d]), was = screenOf(f, along.under[d]);
      EXPECT_NEAR(under[0], was[0], 0.5f) << i;
      EXPECT_NEAR(under[1], was[1], 0.5f) << i;
      const auto into = screenOf(f, over.into[d]);
      EXPECT_NEAR(into[0], f.badge.x, 0.5f) << i;
      EXPECT_NEAR(into[1], f.badge.y, 0.5f) << i;
      // (from where they rest, their shadows staying on the table)
      const auto start = rollDieLeaving(f.camera, over, static_cast<int>(d), poses[d], 0);
      EXPECT_NEAR(static_cast<float>((start.where.position() - along.from[d]).length()), 0, 1e-3f)
          << i;
      for (const float s : {0.03f, 0.08f, 0.14f, 0.18f}) {
        const auto foot = rollDieLeaving(f.camera, over, static_cast<int>(d), poses[d], s).foot;
        EXPECT_GT(foot.y, -0.01f) << i << " " << s;
        EXPECT_LT(foot.y, along.from[d].y - along.halfDie + 0.01f) << i << " " << s;
      }
    }
  }
}

// A piece just behind a die, with nothing before it: they don't wind up into
// it (it's in their way too)
TEST(DiceExits, TheyDontWindUpIntoAPieceBehindThem) {
  const Floor f = desktopTable();
  const auto poses = posesOf(f, kResting);
  const RollExitPlaces along =
      rollExitPlaces(f.camera, f.width, f.height, f.floor, kResting, kHalfDie, f.badge);
  const auto unit = static_cast<float>(f.floor.applyToDirection({1, 0, 0}).length());
  for (std::size_t d = 0; d < 2; ++d) {
    const Scene::Vector3 back = (along.from[d] - along.under[d]).normalised();
    for (const float gap : {0.05f, 0.2f, 0.35f}) {
      const Scene::Vector3 at =
          along.from[d] + back * (unit * (kHalfDie * 1.42f + 0.4f + gap)) - f.floor.position();
      const std::vector<CosmicHex::Dice::Obstacle> pieces{
          colonyAt(static_cast<double>(at.x / unit), static_cast<double>(at.z / unit))};
      const RollExitPlaces places =
          rollExitPlaces(f.camera, f.width, f.height, f.floor, kResting, kHalfDie, f.badge, pieces);
      EXPECT_FLOAT_EQ(mostInside(f, places, poses, pieces), 0) << d << " " << gap;
    }
  }
}

// Squashed as they crouch they spread, and one left propped on an edge reaches
// lower: clear of a piece beside where they stop, or under it (real throws,
// each of which grazed its piece before)
TEST(DiceExits, TheyCrouchClearOfAPieceWhereTheyStop) {
  struct Throw {
    CosmicHex::Dice::Obstacle piece;
    std::array<Scene::Vector3, 2> resting;
    std::array<std::array<float, 4>, 2> turned;
  };
  const Throw throws[] = {
      {colonyAt(-1.976, 1.467),
       {{{1.5322f, 0.6f, -0.3276f}, {3.0636f, 0.6f, 2.2381f}}},
       {{{0, 0.939f, 0, 0.344f}, {0.4754f, -0.4754f, 0.5234f, 0.5234f}}}},
      {colonyAt(0.618, 2.325),
       {{{-1.733f, 0.6f, -0.0093f}, {-3.1471f, 0.6f, 2.2885f}}},
       {{{0.624f, -0.624f, 0.3326f, 0.3326f}, {0.4831f, -0.5163f, -0.5163f, 0.4831f}}}},
      {stationAt(0.499, 2.485),
       {{{1.3815f, 1.1737f, -1.5894f}, {-0.0603f, 0.6f, 1.3208f}}},
       {{{-0.3583f, -0.5335f, -0.6363f, 0.4266f}, {-0.6013f, 0, 0.799f, 0}}}},
      {stationAt(-0.773, 1.497),
       {{{1.3868f, 1.0411f, -1.5759f}, {1.1954f, 0.9095f, -0.1144f}}},
       {{{0.6069f, -0.4585f, 0.6014f, 0.2445f}, {0.3792f, -0.0571f, 0.6511f, -0.6549f}}}}};
  const Floor f = desktopTable();
  for (const Throw &one : throws) {
    const std::vector<CosmicHex::Dice::Obstacle> pieces{one.piece};
    const RollExitPlaces places = rollExitPlaces(f.camera, f.width, f.height, f.floor, one.resting,
                                                 kHalfDie, f.badge, pieces);
    const std::array<Scene::Transform, 2> poses{
        dieOnGlass(f.floor, one.resting[0], one.turned[0], 0),
        dieOnGlass(f.floor, one.resting[1], one.turned[1], 0)};
    EXPECT_FLOAT_EQ(mostInside(f, places, poses, pieces), 0) << one.piece.x << ", " << one.piece.z;
  }
}

// Pieces that aren't in their way change nothing
TEST(DiceExits, PiecesOutOfTheirWayLeaveTheExitAsItWas) {
  const Floor f = desktopTable();
  const auto poses = posesOf(f, kResting);
  const std::vector<CosmicHex::Dice::Obstacle> pieces{colonyAt(-4.5, -2.5), stationAt(4.6, 2.4),
                                                      colonyAt(9, 0)};
  const RollExitPlaces plain = rollExitPlaces(f.camera, f.width, f.height, f.floor, kResting,
                                              kHalfDie, f.badge),
                       among = rollExitPlaces(f.camera, f.width, f.height, f.floor, kResting,
                                              kHalfDie, f.badge, pieces);
  EXPECT_FLOAT_EQ(among.over, 0);
  for (int d = 0; d < 2; ++d)
    for (float s = 0; s < 0.3f; s += 0.01f) {
      const auto pose = poses[static_cast<std::size_t>(d)];
      const Scene::Vector3 a = rollDieLeaving(f.camera, plain, d, pose, s).where.position(),
                           b = rollDieLeaving(f.camera, among, d, pose, s).where.position();
      EXPECT_FLOAT_EQ(static_cast<float>((a - b).length()), 0) << s;
    }
}

// Real throws among pieces, wherever the dice come to rest (against one,
// often): none goes through a piece as it leaves, where many did
TEST(DiceExits, ThrownAmongPiecesTheyLeaveClearOfThem) {
  const Floor f = desktopTable();
  const std::vector<CosmicHex::Dice::Obstacle> pieces{stationAt(-1.6, -0.9), colonyAt(-0.2, 0.7),
                                                      stationAt(1.3, 1.6),   colonyAt(2.3, -0.6),
                                                      stationAt(0.4, 2.2),   stationAt(-2.9, 1.1)};
  RollDice dice(1.0 / 60, 4);
  double now = 0;
  int wentThrough = 0;
  for (std::uint64_t seed = 1; seed <= 40; ++seed) {
    dice.throwFrom(seed, now, std::nullopt, pieces);
    ASSERT_EQ(dice.obstacles().size(), pieces.size());
    while (dice.stage() != RollDice::Stage::Leaving && now < 1000)
      dice.update(now += 1.0 / 60);
    std::array<Scene::Vector3, 2> resting;
    std::array<Scene::Transform, 2> poses;
    for (int d = 0; d < 2; ++d) {
      const auto i = static_cast<std::size_t>(d);
      const auto toFloat = [](cyclone::real r) {
        return static_cast<float>(static_cast<double>(r));
      };
      const cyclone::Vector3 at = dice.tray().position(d);
      const cyclone::Quaternion turn = dice.tray().orientation(d);
      resting[i] = {toFloat(at.x), toFloat(at.y), toFloat(at.z)};
      poses[i] =
          dieOnGlass(f.floor, resting[i],
                     {toFloat(turn.r), toFloat(turn.i), toFloat(turn.j), toFloat(turn.k)}, 0);
    }
    const RollExitPlaces along = rollExitPlaces(f.camera, f.width, f.height, f.floor, resting,
                                                kHalfDie, f.badge),
                         over = rollExitPlaces(f.camera, f.width, f.height, f.floor, resting,
                                               kHalfDie, f.badge, dice.obstacles());
    wentThrough += mostInside(f, along, poses, pieces) > 0;
    EXPECT_FLOAT_EQ(mostInside(f, over, poses, pieces), 0) << seed;
    dice.stop();
  }
  EXPECT_GT(wentThrough, 10);
}

// The beam drawn: nothing before it's lit, a few see-through triangles
// fading toward the floor as it drags, none once it's gone up; brighter on a
// desktop and a 3DS than a DS's, but never a searchlight
TEST(DiceExits, TheBeamIsAFewSeeThroughTriangles) {
  const TractorBeam beam{.x = 100, .top = 50, .topHalf = 10, .bottom = 150, .bottomHalf = 60};
  Scene::Overlay overlay;
  drawTractorBeam(overlay, beam, 0);
  EXPECT_TRUE(overlay.triangles().empty());
  drawTractorBeam(overlay, beam, 0.1f);
  ASSERT_EQ(overlay.triangles().size(), 3u * 6);
  const int bright = overlay.triangles().front().colour.a;
  EXPECT_GT(bright, overlay.triangles().back().colour.a);
  overlay.clear();
  drawTractorBeam(overlay, beam, 0.1f, kDsBeam);
  ASSERT_EQ(overlay.triangles().size(), 2u * 6);
  EXPECT_EQ(overlay.triangles().front().colour.a, 96); // (faint)
  EXPECT_GE(2 * bright, 3 * 96);                       // (half as bright again, at least)
  EXPECT_LT(bright, 180);                              // (the board still seen through it)
  overlay.clear();
  drawTractorBeam(overlay, beam, 0.35f);
  EXPECT_TRUE(overlay.triangles().empty());
}

// Who goes first's warp-out: about as long as the shrink it replaces, a
// squash first, then up the screen tall and thin as light, gone; its beam
// lit as it springs and left a moment after
TEST(DiceExits, WhoGoesFirstsDiceWarpOut) {
  EXPECT_NEAR(WarpOut::kSeconds, 0.25f, 1e-6f);
  const DieShape squashed = warpOutShape(WarpOut::kSecondsCrouch - kHair);
  EXPECT_LT(squashed.tall, 0.8f);
  EXPECT_GT(squashed.wide, 1.15f);
  const DieShape stretched = warpOutShape(WarpOut::kSecondsCrouch + 0.1f);
  EXPECT_GT(stretched.tall, 2);
  EXPECT_LT(stretched.wide, 0.5f);
  EXPECT_FLOAT_EQ(stretched.light, 1);
  EXPECT_FLOAT_EQ(warpOutShape(0.2f + kHair).shown, 0);
  EXPECT_FLOAT_EQ(warpBeamShown(0.02f), 0);
  EXPECT_GT(warpBeamShown(0.15f), 0.9f);
  EXPECT_GT(warpBeamShown(0.22f), 0); // (after the die)
  EXPECT_FLOAT_EQ(warpBeamShown(0.25f + kHair), 0);
  EXPECT_FLOAT_EQ(warpOutShadow(0), 1);
  EXPECT_FLOAT_EQ(warpOutShadow(0.21f), 0);
  // (it goes up the screen)
  const Floor f = dsGlass();
  const Scene::Vector3 middle = f.floor.apply({0, kHalfDie, 0});
  const Scene::Transform pose = dieOnGlass(f.floor, {0, kHalfDie, 0}, {1, 0, 0, 0}, 0);
  const float half = kHalfDie * static_cast<float>(f.floor.applyToDirection({1, 0, 0}).length());
  const auto at = [&](float s) {
    return screenOf(f, warpingOut(f.camera, pose, middle, half, s).where.position());
  };
  EXPECT_NEAR(at(0)[1], screenOf(f, middle)[1], 0.5f);
  EXPECT_LT(at(0.19f)[1], at(0.1f)[1]);
  EXPECT_LT(at(0.1f)[1], screenOf(f, middle)[1]);
  EXPECT_NEAR(at(0.19f)[0], screenOf(f, middle)[0], 0.5f); // (straight up)
}

// A roll's dice leave on the game's clock till they're in the badge
// (RollExit::kSecondsToBadge), the physics still, and the number comes then
TEST(DiceExits, ARollLeavesTillItsDiceAreInTheBadge) {
  RollDice dice(1.0 / 60, 4);
  dice.throwFrom(7, 0);
  double now = 0;
  while (dice.stage() != RollDice::Stage::Leaving && now < 30)
    dice.update(now += 1.0 / 60);
  ASSERT_EQ(dice.stage(), RollDice::Stage::Leaving);
  const double leftAt = now;
  const cyclone::Vector3 rested = dice.tray().position(0);
  while (dice.stage() == RollDice::Stage::Leaving && now < leftAt + 5) {
    now += 1.0 / 60;
    EXPECT_FALSE(dice.update(now).has_value());
    if (dice.stage() == RollDice::Stage::Leaving) {
      EXPECT_NEAR(dice.stageSeconds(), now - leftAt, 1e-6);
    }
    EXPECT_TRUE(dice.knocks().empty());
  }
  EXPECT_EQ(dice.stage(), RollDice::Stage::Showing);
  EXPECT_NEAR(now - leftAt, RollExit::kSecondsToBadge, 1.0 / 60 + 1e-6);
  const cyclone::Vector3 still = dice.tray().position(0);
  EXPECT_EQ(static_cast<double>(still.x), static_cast<double>(rested.x));
  EXPECT_EQ(static_cast<double>(still.z), static_cast<double>(rested.z));
}
