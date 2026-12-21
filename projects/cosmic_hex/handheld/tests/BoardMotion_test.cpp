// The board's animations: a moved ship slides straight from its last corner;
// a planet explored turns over; nothing else moves
#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>

#include <gtest/gtest.h>

#include <cmath>

#include <numbers>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;

namespace {
State twoShips() {
  State state;
  state.ships = {Ship{0, Hex{}, false, Corner{{0, 0}, 0}},
                 Ship{1, Hex{}, false, Corner{{1, 0}, 1}}};
  state.planets = {Planet{}, Planet{}};
  return state;
}
float x(const ScratchPadd::Scene::Vector3 &v) { return static_cast<float>(v.x); }
float z(const ScratchPadd::Scene::Vector3 &v) { return static_cast<float>(v.z); }
} // namespace

// A ship flies with a heavy rocket's weight (kLiftOff): slow off the
// ground, its fastest after the middle, landing softly (the user's: "a
// little slower to convey the weight of accelerating a large rocket")
TEST(BoardMotionTest, AHeavyShipLiftsOffSlowly) {
  const State before = twoShips();
  State after = before;
  after.ships[0].corner = Corner{{0, 1}, 0};
  const BoardMotion motion(before, after);
  const auto from = motion.shipAt(0, 0);
  const float length = (motion.shipAt(0, 1) - from).length();
  const auto gone = [&](float t) { return (motion.shipAt(0, t) - from).length() / length; };
  EXPECT_LT(gone(0.2f), 0.03f); // (a fifth of the way in, hardly off)
  EXPECT_LT(gone(0.5f), 0.4f);  // (half way through, not half way there)
  const auto speed = [&](float t) { return (gone(t + 0.01f) - gone(t)) / 0.01f; };
  EXPECT_GT(speed(0.62f), speed(0.5f));
  EXPECT_LT(speed(0.98f), 0.1f);
}

TEST(BoardMotionTest, AMovedShipFliesThere) {
  const State before = twoShips();
  State after = before;
  after.ships[0].corner = Corner{{0, 1}, 0};
  const BoardMotion motion(before, after);
  const auto from = BoardPieces::at(before.ships[0].corner);
  const auto to = BoardPieces::at(after.ships[0].corner);
  // Halfway along, bowed a little off the straight line (a heavy ship's
  // there a little after half its time: kLiftOff's clock, k t^2 + (1-k) t,
  // reaches a half there)
  const float k = BoardMotion::kLiftOff;
  const float halfway = (-(1 - k) + std::sqrt((1 - k) * (1 - k) + 2 * k)) / (2 * k);
  const auto half = motion.shipAt(0, halfway);
  const float off = std::hypot(x(half) - (x(from) + x(to)) / 2, z(half) - (z(from) + z(to)) / 2);
  EXPECT_NEAR(off, BoardMotion::kBow * (to - from).length(), 1e-3);
  EXPECT_NEAR(x(motion.shipAt(0, 0)), x(from), 1e-5);
  EXPECT_NEAR(x(motion.shipAt(0, 1)), x(to), 1e-5);
  EXPECT_NEAR(z(motion.shipAt(0, 1)), z(to), 1e-5);
  // The other ship stays put
  EXPECT_NEAR(x(motion.shipAt(1, 0)), x(BoardPieces::at(before.ships[1].corner)), 1e-5);
  // (a flight, for its sound; the blockade's not)
  EXPECT_TRUE(motion.shipsFly());
  EXPECT_FALSE(motion.blockadeFlies());
  EXPECT_FALSE(BoardMotion(before, before).shipsFly());
}

// A ship lands with its weight: squashed into the board soon after it
// touches down, its length spread to keep its volume (drawn so), sprung a
// little past its height, then still and whole by kShipSettled, within
// the board's landing (so the table waits no longer); its nose dips then
// rocks back, a beat after the hull; its dust ring spreading. A ship that
// didn't move doesn't
TEST(BoardMotionTest, AShipLandsWithItsWeight) {
  const State before = twoShips();
  State after = before;
  after.ships[0].corner = Corner{{0, 1}, 0};
  const BoardMotion motion(before, after);
  const float settle = BoardMotion::kShipSettled - 1;
  const auto at = [&](float since) { return motion.ship(0, 1 + since * settle); };
  EXPECT_FLOAT_EQ(motion.ship(0, 0.99f).squash, 1);
  EXPECT_FALSE(motion.ship(0, 0.99f).dust.has_value());
  float least = 1, most = 1, lowest = 0, highest = 0, lowestAt = 0, leastAt = 0;
  for (float u = 0; u < 1; u += 0.01f) {
    const ShipPose pose = at(u);
    EXPECT_NEAR(x(pose.at), x(BoardPieces::at(after.ships[0].corner)), 1e-5); // (in its place)
    if (pose.squash < least) {
      least = pose.squash;
      leastAt = u;
    }
    most = std::max(most, pose.squash);
    if (pose.pitch < lowest) {
      lowest = pose.pitch;
      lowestAt = u;
    }
    highest = std::max(highest, pose.pitch);
    ASSERT_TRUE(pose.dust.has_value());
    EXPECT_NEAR(*pose.dust, u, 1e-4);
  }
  EXPECT_LT(least, 0.92f); // (squashed, seen)
  EXPECT_GT(least, 0.8f);  // (a rigid hull, a little)
  EXPECT_LT(leastAt, 0.3f);
  EXPECT_GT(most, 1.01f); // (sprung past)
  EXPECT_LT(most, 1.08f);
  EXPECT_LT(lowest, -0.06f); // (its nose dipped, then back up a little)
  EXPECT_GT(highest, 0);
  EXPECT_GT(lowestAt, leastAt - 0.01f); // (overlap: the nose a beat behind)
  // Still and whole once settled, before the board's landing ends
  const ShipPose still = motion.ship(0, BoardMotion::kShipSettled);
  EXPECT_FLOAT_EQ(still.squash, 1);
  EXPECT_FLOAT_EQ(still.pitch, 0);
  EXPECT_FALSE(still.dust.has_value());
  EXPECT_LT(BoardMotion::kShipSettled, BoardMotion::kLandingEnds);
  EXPECT_FLOAT_EQ(motion.ship(1, 1.1f).squash, 1);
  EXPECT_FALSE(motion.ship(1, 1.1f).dust.has_value());
}

// Its engine burns while it speeds up (the flame swivelled, steering it
// round the arc) and is out as it coasts in; its nose follows the flight,
// and it keeps facing that way after, through the next move's motion
TEST(BoardMotionTest, AShipBurnsThenCoastsAndKeepsItsHeading) {
  const State before = twoShips();
  State after = before;
  after.ships[0].corner = Corner{{0, 1}, 0};
  const BoardMotion motion(before, after);
  const ShipPose early = motion.ship(0, 0.2f), late = motion.ship(0, 0.8f);
  EXPECT_GT(early.flame, 0.3f);
  EXPECT_NE(early.gimbal, 0.0f);
  EXPECT_LE(std::abs(early.gimbal), BoardMotion::kMostGimbal);
  EXPECT_FLOAT_EQ(late.flame, 0);
  const ShipPose arrived = motion.ship(0, 1);
  EXPECT_FLOAT_EQ(arrived.flame, 0);
  EXPECT_NEAR(motion.ship(0, 0.999f).heading, arrived.heading, 0.05f); // (no snap at the end)
  // The next move moves the other ship: this one keeps its heading
  State next = after;
  next.ships[1].corner = Corner{{1, 1}, 0};
  const BoardMotion then(after, next, &motion);
  EXPECT_FLOAT_EQ(then.ship(0, 0.5f).heading, arrived.heading);
}

// A ship keeps facing the way it flew when a ship is built elsewhere (ships
// came, so they're not matched one for one): it had snapped back to +x; a
// new ship faces +x, as its mesh points
TEST(BoardMotionTest, AShipKeepsItsHeadingWhenAnotherIsBuilt) {
  const State before = twoShips();
  State after = before;
  after.ships[0].corner = Corner{{0, 1}, 0};
  const BoardMotion flown(before, after);
  const float heading = flown.restingHeading(0);
  ASSERT_GT(std::abs(heading), 0.1f); // (it turned to fly there)
  State built = after;
  built.ships.push_back(Ship{0, Hex{}, false, Corner{{-1, 0}, 2}});
  const BoardMotion then(after, built, &flown);
  EXPECT_FLOAT_EQ(then.restingHeading(0), heading);
  EXPECT_FLOAT_EQ(then.ship(0, 1).heading, heading);
  EXPECT_FLOAT_EQ(then.restingHeading(2), 0);
  EXPECT_FLOAT_EQ(then.restingHeading(7), 0); // (no such ship)
}

// Space rippling where the home die leaves and seats: two rings spreading
// out from inside the tile's edge past it, turning opposite ways (a
// swirl), the second after the first; unseen at the start and the end
TEST(BoardMotionTest, SpaceRipplesAsAWormhole) {
  const auto start = spaceRipple(0), middle = spaceRipple(0.5f), end = spaceRipple(1);
  for (std::size_t i = 0; i < 2; ++i) {
    EXPECT_EQ(start[i].material.alpha, 0) << i;
    EXPECT_EQ(end[i].material.alpha, 0) << i;
    EXPECT_LT(start[i].spread, 1) << i;  // (inside the tile's edge)
    EXPECT_GT(end[i].spread, 1.2f) << i; // (out past it)
    EXPECT_GT(middle[i].material.alpha, 0) << i;
  }
  EXPECT_GT(middle[0].spread, middle[1].spread); // (the second behind)
  EXPECT_GT(middle[0].turn, 0);
  EXPECT_LT(middle[1].turn, 0);
  EXPECT_EQ(middle[0].material.shading, ScratchPadd::Scene::Material::Shading::Unlit);
}

TEST(BoardMotionTest, AShipThatCameOrWentDoesntSlide) {
  const State before = twoShips();
  State after = before;
  after.ships.erase(after.ships.begin()); // (one settled)
  const BoardMotion motion(before, after);
  EXPECT_NEAR(x(motion.shipAt(0, 0)), x(BoardPieces::at(after.ships[0].corner)), 1e-5);
}

TEST(BoardMotionTest, AnExploredPlanetTurnsOver) {
  const State before = twoShips();
  State after = before;
  after.planets[1].flipped = true;
  const BoardMotion motion(before, after);
  EXPECT_FALSE(motion.planetTurn(0, 0.5f).has_value());
  const auto turn = motion.planetTurn(1, 0.5f);
  ASSERT_TRUE(turn.has_value());
  if (turn) {
    EXPECT_NEAR(*turn, std::numbers::pi_v<float> / 2, 1e-5);
  }
}

// A station built drops in, lands, squashes and springs back, its dust
// spreading; one already there doesn't move; a station become a colony
// lands again
TEST(BoardMotionTest, ABuildingDropsInWithDust) {
  State before = twoShips();
  before.stations = {Station{Corner{{0, 0}, 0}, 0, false}, Station{Corner{{1, 0}, 0}, 1, false}};
  State after = before;
  after.stations[1].colony = true;
  after.stations.push_back(Station{Corner{{0, 1}, 1}, 0, false});
  const BoardMotion motion(before, after);
  EXPECT_FLOAT_EQ(motion.landing(0, 0.2f).drop, 0); // (already there)
  EXPECT_FALSE(motion.landing(0, 0.8f).dust.has_value());
  for (const std::size_t built : {std::size_t{1}, std::size_t{2}}) {
    EXPECT_FLOAT_EQ(motion.landing(built, 0).drop, BoardMotion::kDropHeight);
    EXPECT_GT(motion.landing(built, 0.2f).drop, motion.landing(built, 0.4f).drop);
    EXPECT_FLOAT_EQ(motion.landing(built, BoardMotion::kLanded).drop, 0);
    EXPECT_LT(motion.landing(built, BoardMotion::kLanded + 0.01f).squash, 0.8f);
    ASSERT_TRUE(motion.landing(built, 1.0f).dust.has_value());
    EXPECT_GT(*motion.landing(built, 1.0f).dust, 0);
    EXPECT_FALSE(motion.landing(built, BoardMotion::kLandingEnds).dust.has_value());
    EXPECT_FLOAT_EQ(motion.landing(built, BoardMotion::kLandingEnds).squash, 1);
  }
}

// Whether anything moves: nothing between the same states
TEST(BoardMotionTest, NothingMovesBetweenTheSameStates) {
  const State state = twoShips();
  EXPECT_FALSE(BoardMotion(state, state).anything());
  State moved = state;
  moved.ships[0].corner = Corner{{0, 1}, 0};
  EXPECT_TRUE(BoardMotion(state, moved).anything());
}

// The blockade swoops from planet to planet: up off the board midway,
// burning early, on the next planet at the end, keeping its heading; it
// drops onto the first
TEST(BoardMotionTest, TheBlockadeSwoops) {
  State before = twoShips();
  before.planets[0].hex = Hex{0, 0};
  before.planets[1].hex = Hex{2, -1};
  before.blockade = 0;
  State after = before;
  after.blockade = 1;
  const BoardMotion motion(before, after);
  EXPECT_TRUE(motion.anything());
  EXPECT_TRUE(motion.blockadeFlies());
  EXPECT_FALSE(motion.shipsFly());
  ASSERT_TRUE(motion.blockade(0.5f).has_value());
  EXPECT_GT(motion.blockade(0.5f)->at.y, 0.8f * BoardMotion::kSwoop);
  EXPECT_GT(motion.blockade(0.2f)->flame, 0);
  const auto end = BoardPieces::centre(after.planets[1].hex);
  EXPECT_NEAR(x(motion.blockade(1)->at), x(end), 1e-5);
  EXPECT_NEAR(z(motion.blockade(1)->at), z(end), 1e-5);
  // Nothing else moving: it stays, facing the same way
  const BoardMotion still(after, after, &motion);
  EXPECT_FALSE(still.anything());
  EXPECT_FLOAT_EQ(still.blockade(0.5f)->heading, motion.blockade(1)->heading);
  EXPECT_NEAR(x(still.blockade(0.5f)->at), x(end), 1e-5);
  // None, then one: it drops onto it from above
  State none = before;
  none.blockade = -1;
  const BoardMotion first(none, after);
  EXPECT_GT(first.blockade(0)->at.y, 1.0f);
  EXPECT_FALSE(BoardMotion(none, none).blockade(0).has_value());
}

// A landing's dust ring: from the ring's size out to as far as asked, fast
// then slowing, fading to nothing
TEST(BoardMotionTest, DustSpreadsAndFades) {
  EXPECT_FLOAT_EQ(dustRing(0).spread, 1);
  EXPECT_FLOAT_EQ(dustRing(1).spread, 3);
  EXPECT_FLOAT_EQ(dustRing(1, 1.5f).spread, 1.5f);
  EXPECT_GT(dustRing(0.5f).spread, 2); // (more than halfway by half the time)
  EXPECT_EQ(dustRing(0).material.alpha, 26);
  EXPECT_EQ(dustRing(1).material.alpha, 0);
  EXPECT_LT(dustRing(0.5f).material.alpha, dustRing(0.2f).material.alpha);
}
