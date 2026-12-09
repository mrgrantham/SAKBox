// The 3D board under a point on the screen (BoardPick): the ray met with
// the board's plane where the camera looks and where a point was drawn, none
// toward the sky; the spot there as the flat map gives a touch; and what's
// said of the hex under the mouse
#include <CosmicHex/Handheld/BoardPick.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/GameWords.hpp>

#include "TestTables.hpp"

#include <gtest/gtest.h>

#include <cmath>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
namespace Scene = ScratchPadd::Scene;

namespace {

constexpr float kWidth = 400, kHeight = 240;

// Where `point` is drawn on a kWidth x kHeight screen by `camera` (the
// renderer's projection, worked by hand)
HexGrid::Point drawnAt(const Scene::Camera &camera, Scene::Vector3 point) {
  const Scene::Vector3 forward = (camera.target - camera.eye).normalised();
  const Scene::Vector3 right = forward.cross(camera.up).normalised();
  const Scene::Vector3 up = right.cross(forward);
  const Scene::Vector3 to = point - camera.eye;
  const float tall = std::tan(camera.fieldOfView * 3.14159265f / 360);
  const float across = to.dot(right) / to.dot(forward) / (tall * kWidth / kHeight);
  const float down = to.dot(up) / to.dot(forward) / tall;
  return {(across + 1) / 2 * kWidth, (1 - down) / 2 * kHeight};
}

} // namespace

TEST(BoardPickTest, TheScreensMiddleIsWhereTheCameraLooks) {
  const Scene::Camera camera = gameCamera(0);
  const auto point = BoardPick::onBoard(camera, kWidth, kHeight, kWidth / 2, kHeight / 2);
  ASSERT_TRUE(point.has_value());
  EXPECT_NEAR(point->x, camera.target.x, 1e-3);
  EXPECT_NEAR(point->y, camera.target.z, 1e-3);
}

// A point drawn anywhere on the screen is picked back where it is on the
// board, from the game's camera turned, and from above
TEST(BoardPickTest, APointIsPickedWhereItWasDrawn) {
  for (const Scene::Camera &camera : {gameCamera(0), gameCamera(0.7f), topDownCamera()})
    for (const Scene::Vector3 point : {Scene::Vector3{2, 0, -1}, Scene::Vector3{-3.5f, 0, 2},
                                       BoardPieces::at(HexGrid::corner(Hex{1, -2}, 3))}) {
      const HexGrid::Point drawn = drawnAt(camera, point);
      const auto picked = BoardPick::onBoard(camera, kWidth, kHeight, drawn.x, drawn.y);
      ASSERT_TRUE(picked.has_value());
      EXPECT_NEAR(picked->x, point.x, 1e-3);
      EXPECT_NEAR(picked->y, point.z, 1e-3);
    }
}

// Above the horizon (the game's camera looks down at an angle): the sky
TEST(BoardPickTest, TheSkyIsNoWhereOnTheBoard) {
  Scene::Camera camera = gameCamera(0);
  camera.target = {0, 9, 0}; // (looking level: the top half is sky)
  EXPECT_EQ(BoardPick::onBoard(camera, kWidth, kHeight, kWidth / 2, 10), std::nullopt);
}

// The spot at a corner is that corner, on a hex of the board's; far off it,
// none
TEST(BoardPickTest, TheSpotIsTheCornerNearest) {
  const Corner corner = HexGrid::corner(Hex{1, -2}, 3);
  const Scene::Vector3 at = BoardPieces::at(corner);
  const auto spot = BoardPick::spotAt({at.x + 0.05f, at.z - 0.05f});
  ASSERT_TRUE(spot.has_value());
  EXPECT_EQ(spot->corner, corner);
  EXPECT_EQ(BoardPick::spotAt({40, 40}), std::nullopt);
}

TEST(BoardPickTest, WhatsSaidOfAHex) {
  const State state = TestTables::atFirstMain();
  bool saidATile = false;
  for (const Planet &planet : state.planets) {
    const auto words = BoardPick::wordsFor(state, planet.hex);
    ASSERT_TRUE(words.has_value());
    if (planet.homeOf >= 0) {
      EXPECT_EQ(*words, "A home");
    } else if (!planet.flipped) {
      EXPECT_EQ(*words, "Not yet discovered");
    } else if (givesResources(planet.kind) && planet.number > 0) {
      const int ways = 6 - std::abs(7 - planet.number);
      EXPECT_EQ(*words, std::string(GameWords::of(planet.kind)) + ": " +
                            std::string(GameWords::of(static_cast<Resource>(planet.kind))) +
                            " on " + std::to_string(planet.number) + ", " + std::to_string(ways) +
                            " in 36");
      saidATile = true;
    }
  }
  EXPECT_TRUE(saidATile);
  for (const ZoneSite &site : state.zone) {
    EXPECT_EQ(BoardPick::wordsFor(state, site.hex),
              site.flipped ? std::string(GameWords::of(site.find))
                           : std::string("Deep space: not yet explored"));
  }
  EXPECT_EQ(BoardPick::wordsFor(state, Hex{40, 0}), std::nullopt); // (space)
}
