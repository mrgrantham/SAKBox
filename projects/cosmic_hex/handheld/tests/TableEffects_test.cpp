#include <CosmicHex/Handheld/TableEffects.hpp>

#include "TestTables.hpp"

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <ScratchPadd/Scene/Primitives.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdio>

using namespace CosmicHex::Handheld;
namespace Scene = ScratchPadd::Scene;

namespace {
// A camera looking down at the board from in front, as the game's does
const Scene::Camera kCamera{.eye = {1, 8, 9}, .target = {1, 0, 0}};
} // namespace

TEST(TableEffects, TheTrayLiesOnTheBoardWhereItsCentred) {
  const Scene::Transform table = trayOnTable(kCamera, {2, 0, -1});
  const Scene::Vector3 middle = table.apply({0, 0, 0});
  EXPECT_FLOAT_EQ(middle.x, 2);
  EXPECT_FLOAT_EQ(middle.y, 0);
  EXPECT_FLOAT_EQ(middle.z, -1);
  // (a centre off the board's plane is put on it)
  EXPECT_FLOAT_EQ(trayOnTable(kCamera, {2, 3, -1}).apply({0, 0, 0}).y, 0);
}

TEST(TableEffects, TheTrayIsAcrossTheViewItsFloorTheBoard) {
  const Scene::Transform table = trayOnTable(kCamera, {0, 0, 0}, 0.5f);
  // (its x along the camera's right: the dice thrown across the view)
  const Scene::Vector3 x = table.applyToDirection({1, 0, 0});
  EXPECT_NEAR(x.x, 0.5f, 1e-6f);
  EXPECT_NEAR(x.y, 0, 1e-6f);
  EXPECT_NEAR(x.z, 0, 1e-6f);
  // (its up the world's, its z toward the viewer)
  EXPECT_NEAR(table.applyToDirection({0, 1, 0}).y, 0.5f, 1e-6f);
  EXPECT_GT(table.applyToDirection({0, 0, 1}).z, 0.49f);
  // (a die on the floor is on the board)
  EXPECT_NEAR(table.apply({3, 0, 2}).y, 0, 1e-6f);
}

TEST(TableEffects, TheTrayTurnsWithTheCamerasLook) {
  // Looking along +x: the tray's x (across the view) is the board's +z
  const Scene::Camera side{.eye = {-8, 8, 0}, .target = {0, 0, 0}};
  const Scene::Vector3 x = trayOnTable(side, {}, 1).applyToDirection({1, 0, 0});
  EXPECT_NEAR(x.z, 1, 1e-5f);
  // Straight down, its up the way up the screen: still a tray
  const Scene::Camera down{.eye = {0, 10, 0}, .target = {0, 0, 0}, .up = {0, 0, -1}};
  const Scene::Vector3 across = trayOnTable(down, {}, 1).applyToDirection({1, 0, 0});
  EXPECT_NEAR(across.x, 1, 1e-5f);
}

// Who goes first's tray under its band: a die at its far side shows just
// under the band, wherever on the screen that ends; and no farther away than
// where the camera looks
TEST(TableEffects, TheTrayLiesUnderWhatsWrittenOverTheBoard) {
  constexpr float kAcross = 1104, kHigh = 900, kDie = 0.85f;
  constexpr auto kFar = -static_cast<float>(CosmicHex::Dice::DiceTray::kDepth / 2);
  const float looked = trayOnTable(kCamera, kCamera.target).position().z;
  for (const float top : {460.0f, 600.0f}) {
    const Scene::Transform table = trayUnder(kCamera, kAcross, kHigh, top, kDie);
    const auto dieTop = onScreen(kCamera, kAcross, kHigh, table.apply({0, kDie, kFar}));
    ASSERT_TRUE(dieTop.has_value());
    EXPECT_NEAR((*dieTop)[1], top, 0.5f);
    EXPECT_NEAR(table.position().y, 0, 1e-5f); // (on the board)
    EXPECT_GT(table.position().z, looked);
  }
  EXPECT_FLOAT_EQ(trayUnder(kCamera, kAcross, kHigh, 10, kDie).position().z, looked);
}

TEST(TableEffects, ADieShrinksAwayAsTheTrayIsPulled) {
  const Scene::Transform table = trayOnTable(kCamera, {}, 0.5f);
  const std::array<float, 4> still{1, 0, 0, 0};
  const auto sizeOf = [&](float gone) {
    return dieOnTable(table, {1, 0.6f, 0}, still, gone).applyToDirection({1, 0, 0}).length();
  };
  EXPECT_NEAR(sizeOf(0), 0.5f, 1e-6f);
  EXPECT_LT(sizeOf(0.5f), sizeOf(0));
  EXPECT_NEAR(sizeOf(1), 0, 1e-6f);
  // (where it is stays put)
  const Scene::Vector3 at = dieOnTable(table, {1, 0.6f, 0}, still, 0.7f).position();
  const Scene::Vector3 was = dieOnTable(table, {1, 0.6f, 0}, still, 0).position();
  EXPECT_NEAR((at - was).length(), 0, 1e-6f);
  EXPECT_FLOAT_EQ(goneFromTable(0), 0);
  EXPECT_FLOAT_EQ(goneFromTable(1e6), 1);
  EXPECT_LT(goneFromTable(4), goneFromTable(8));
}

TEST(TableEffects, AFallingDieHitsTheFloorOnceAsItBounces) {
  FloorHits hits;
  // Falling from 3 at 6 a second, bouncing at 0.6 and back up a little
  const float heights[] = {3.0f, 2.4f, 1.8f, 1.2f, 0.62f, 0.9f, 1.05f, 1.1f};
  int hit = 0, at = -1;
  for (int frame = 0; frame < 8; ++frame) {
    const auto now = frame * 0.1;
    if (hits.update({heights[frame], 0.6f}, now)[0]) {
      ++hit;
      at = frame;
    }
  }
  EXPECT_EQ(hit, 1);
  EXPECT_EQ(at, 5); // (seen once it stopped falling)
}

TEST(TableEffects, ADieRestingOrSlidingRaisesNoDust) {
  FloorHits hits;
  for (int frame = 0; frame < 30; ++frame) {
    const auto hit =
        hits.update({0.6f, 0.6f + 0.001f * static_cast<float>(frame % 2)}, frame / 60.0);
    EXPECT_FALSE(hit[0]);
    EXPECT_FALSE(hit[1]);
  }
}

TEST(TableEffects, AFrameWithNoStepSaysNothing) {
  FloorHits hits;
  hits.update({2.0f, 0.6f}, 0.0);
  hits.update({1.4f, 0.6f}, 1 / 30.0);
  hits.update({0.8f, 0.6f}, 2 / 30.0);
  // (the physics steps at 30 a second, the frames at 60: half the frames
  // see the same heights)
  EXPECT_FALSE(hits.update({0.8f, 0.6f}, 2.5 / 30.0)[0]);
  EXPECT_TRUE(hits.update({0.85f, 0.6f}, 3 / 30.0)[0]);
}

TEST(TableEffects, HitsHighAboveTheFloorAreNotTheFloor) {
  FloorHits hits;
  // (a die knocked by the other in the air, high up)
  hits.update({3.0f, 0.6f}, 0.0);
  hits.update({2.5f, 0.6f}, 0.1);
  EXPECT_FALSE(hits.update({2.6f, 0.6f}, 0.2)[0]);
}

TEST(TableEffects, AShipLandingRaisesOnePuffWhereItLands) {
  TableEffects effects;
  const Scene::Vector3 landing{3, 0, 1};
  effects.shipMoving(-0.5, landing);
  effects.shipMoving(-0.1, landing);
  EXPECT_EQ(effects.dust().live(), 0u);
  effects.shipMoving(0.01, landing);
  EXPECT_EQ(effects.dust().live(), static_cast<std::size_t>(kShipDust.motes));
  effects.shipMoving(0.2, landing); // (once)
  EXPECT_EQ(effects.dust().live(), static_cast<std::size_t>(kShipDust.motes));
  float x = 0, z = 0;
  effects.dust().forEach([&](const ScratchPadd::Effects::Mote &mote) {
    x += mote.at.x;
    z += mote.at.z;
  });
  EXPECT_NEAR(x / static_cast<float>(kShipDust.motes), 3, 1e-5f);
  EXPECT_NEAR(z / static_cast<float>(kShipDust.motes), 1, 1e-5f);
}

TEST(TableEffects, AMoveWithNoShipFlyingRaisesNone) {
  TableEffects effects;
  effects.shipMoving(-0.2, std::nullopt);
  effects.shipMoving(0.1, std::nullopt);
  EXPECT_EQ(effects.dust().live(), 0u);
}

TEST(TableEffects, TheDustSettlesWithinASecond) {
  TableEffects effects;
  effects.shipMoving(-0.1, Scene::Vector3{});
  effects.shipMoving(0.1, Scene::Vector3{});
  for (int frame = 0; frame <= 60; ++frame)
    effects.update(frame / 60.0);
  EXPECT_EQ(effects.dust().live(), 0u);
}

TEST(TableEffects, ThrownDiceRaiseDustWhereTheyHitTheBoard) {
  CosmicHex::Dice::DiceTray tray;
  tray.throwDice(1234);
  TableEffects effects;
  effects.diceThrown();
  const Scene::Transform table = trayOnTable(kCamera, {0, 0, 0});
  int puffs = 0;
  double now = 0;
  for (int frame = 0; frame < 600 && !tray.settled(); ++frame) {
    tray.step(1.0 / 60);
    now += 1.0 / 60;
    const std::size_t before = effects.dust().live();
    effects.diceRolling(tray, table, now);
    if (effects.dust().live() > before)
      ++puffs;
  }
  EXPECT_TRUE(tray.settled());
  // (a few, not one a frame)
  EXPECT_GE(puffs, 1);
  EXPECT_LE(puffs, 20);
  // ...on the board's plane, within the tray
  effects.dust().forEach([&](const ScratchPadd::Effects::Mote &mote) {
    EXPECT_LT(std::abs(mote.at.x), 4.0f);
    EXPECT_LT(mote.at.y, 0.3f);
  });
}

// What the shadows and a ship's puff would cost a DS's 3D (were a console
// to draw them: they're a desktop's alone), beside the board they'd be
// drawn with: polygons, of the 2048 a DS draws a frame, for the agreed
// board late in a four-player game (12 stations, 6 colonies, 8 ships).
// Printed for the decision's figures; checked only loosely
TEST(TableEffects, WhatTheyWouldCostADs) {
  const CosmicHex::State state = TestTables::atFirstMain();
  const BoardPieces pieces;
  const auto polygons = [](const Scene::MeshBuilder &mesh) {
    return Scene::costOf(mesh.data()).polygons;
  };
  std::vector<CosmicHex::Hex> tiles;
  tiles.reserve(state.planets.size() + state.zone.size());
  for (const CosmicHex::Planet &planet : state.planets)
    tiles.push_back(planet.hex);
  for (const CosmicHex::ZoneSite &site : state.zone)
    tiles.push_back(site.hex);
  constexpr unsigned kStations = 12, kColonies = 6, kShips = 8;
  const unsigned board = static_cast<unsigned>(tiles.size()) *
                             (polygons(pieces.hexTile) + polygons(pieces.numberChip)) +
                         kStations * polygons(pieces.station) +
                         kColonies * polygons(pieces.colony) + kShips * polygons(pieces.ship) +
                         polygons(pieces.stars) +
                         Scene::costOf(BoardPieces::gapsBetween(tiles).data()).polygons;
  const unsigned shadows = kStations + kColonies + kShips;
  for (const int segments : {6, 8, 16}) {
    const unsigned disc = Scene::costOf(Effects::SoftDisc(segments).data()).polygons;
    std::printf("board: %zu tiles (tile %u, chip %u), %u stations (%u), %u colonies (%u), %u ships "
                "(%u), stars %u: %u polygons; %u shadows (%d-segment disc, %u polygons each): %u; "
                "a ship's puff (%d motes): %u\n",
                tiles.size(), polygons(pieces.hexTile), polygons(pieces.numberChip), kStations,
                polygons(pieces.station), kColonies, polygons(pieces.colony), kShips,
                polygons(pieces.ship), polygons(pieces.stars), board, shadows, segments, disc,
                shadows * disc, kShipDust.motes, kShipDust.motes * disc);
  }
  EXPECT_GT(board, 0u);
}

// The pieces standing where the dice roll, in the tray's units: where the
// tray laid on the board says they are (trayOnTable taking them back), as
// tall and as wide as they are, a tray unit being kTrayOnTable world units
TEST(TableEffects, PiecesInTheTraysUnits) {
  Scene::Camera camera;
  camera.eye = {3, 6, 5};
  camera.target = {1, 0, -0.5f};
  camera.up = {0, 1, 0};
  const Scene::Transform table = trayOnTable(camera, camera.target);
  const Scene::Vector3 inTray{2.0f, 0, -1.5f};
  const std::vector<StandingPiece> pieces{
      {.at = camera.target, .reach = kStationReach, .height = BoardPieces::kStationTop},
      {.at = table.apply(inTray), .reach = kColonyReach, .height = BoardPieces::kColonyTop}};
  const std::vector<CosmicHex::Dice::Obstacle> obstacles = obstaclesInTray(pieces, table);
  ASSERT_EQ(obstacles.size(), 2u);
  EXPECT_NEAR(obstacles[0].x, 0, 1e-4);
  EXPECT_NEAR(obstacles[0].z, 0, 1e-4);
  EXPECT_NEAR(obstacles[0].height, BoardPieces::kStationTop / kTrayOnTable, 1e-4);
  EXPECT_NEAR(obstacles[1].x, 2.0, 1e-4);
  EXPECT_NEAR(obstacles[1].z, -1.5, 1e-4);
  EXPECT_NEAR(obstacles[1].halfWidth, kColonyReach / kTrayOnTable, 1e-4);
  EXPECT_NEAR(obstacles[1].halfDepth, kColonyReach / kTrayOnTable, 1e-4);
}
