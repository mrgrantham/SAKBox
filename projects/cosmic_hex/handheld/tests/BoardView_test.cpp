// The board as the cameras see it on a DS (the user's photo: the
// far find tiles showed wedges of the lighter grid, whole triangles of the
// tile losing the depth test to the grid a hair under them): every thin
// layer stays far enough in front of its tile for the DS's coarse depth
// buffer, from anywhere the board's cameras look, and nothing of the grid
// lies under a tile at all
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>

#include <DisplayList.hpp>
#include <HexGrid/Layout.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
namespace Scene = ScratchPadd::Scene;
namespace DisplayList = ScratchPadd::Scene::DisplayList;

namespace {

constexpr float kPi = 3.14159265f;

// The hexes of a radius-4 board, the only size Cosmic Hex has
std::vector<Hex> radiusFourBoard() {
  std::vector<Hex> hexes;
  for (int q = -4; q <= 4; ++q)
    for (int r = std::max(-4, -q - 4); r <= std::min(4, -q + 4); ++r)
      hexes.push_back({q, r});
  return hexes;
}

// The cameras the top screen uses: the game's at every turn, the setup's from
// above, and the way down from one to the other
std::vector<Scene::Camera> boardCameras() {
  std::vector<Scene::Camera> cameras{topDownCamera()};
  for (int k = 0; k < 48; ++k) {
    const Scene::Camera game = gameCamera(2 * kPi * static_cast<float>(k) / 48);
    cameras.push_back(game);
    for (int step = 1; step < 10; ++step)
      cameras.push_back(cameraBetween(topDownCamera(), game, static_cast<float>(step) / 10));
  }
  return cameras;
}

// The DS's depth steps between a point on the table and the point `lift`
// above it on the same line of sight, as `camera` sees them
double stepsAbove(const Scene::Camera &camera, Scene::Vector3 onTable, float lift) {
  const Scene::Vector3 forward = (camera.target - camera.eye).normalised();
  const float farther = (onTable - camera.eye).dot(forward);
  // (the lifted point on the same line: as much nearer as it is higher)
  const float nearer = farther * (camera.eye.y - lift) / camera.eye.y;
  return DisplayList::zBufferSteps(camera.nearPlane, camera.farPlane, nearer, farther);
}

// Whether `p` is inside hex `hex`'s tile (kTileInset of the hex), not on
// its edge: pointy-topped, so its sides face 0, 60 and 120 degrees
bool insideTile(Hex hex, Scene::Vector3 p) {
  const Scene::Vector3 c = BoardPieces::centre(hex);
  const float apothem = std::sqrt(3.0f) / 2 * kTileInset;
  for (int side = 0; side < 3; ++side) {
    const float angle = static_cast<float>(side) * kPi / 3;
    const float across = (p.x - c.x) * std::cos(angle) + (p.z - c.z) * std::sin(angle);
    if (std::fabs(across) >= apothem - 1e-4f)
      return false;
  }
  return true;
}

} // namespace

TEST(BoardViewTest, ChipsAndTheChosenRingStayInFrontOfTheirTilesOnADs) {
  const auto cameras = boardCameras();
  for (const Hex hex : radiusFourBoard()) {
    // The tile's middle and its corners: the chip and the ring lie within
    const auto corners = HexGrid::Layout{}.corners(hex);
    std::vector<Scene::Vector3> points{BoardPieces::centre(hex)};
    for (const auto corner : corners)
      points.push_back({corner.x, 0, corner.y});
    for (const Scene::Camera &camera : cameras) {
      for (const Scene::Vector3 &p : points) {
        for (const float lift : {kChipLift, kRingLift}) {
          const double steps = stepsAbove(camera, p, lift);
          if (steps < DisplayList::kSafeDepthSteps) {
            ADD_FAILURE() << "hex (" << hex.q << ", " << hex.r << "): " << steps
                          << " depth steps at a lift of " << lift;
            return;
          }
        }
      }
    }
  }
}

TEST(BoardViewTest, TheGridLiesOnlyBetweenTheTiles) {
  // Which way the tiles' triangles turn, seen from above
  const auto turning = [](Scene::Vector3 a, Scene::Vector3 b, Scene::Vector3 c) {
    return static_cast<double>((c.z - a.z) * (b.x - a.x) - (c.x - a.x) * (b.z - a.z));
  };
  const BoardPieces pieces;
  const Scene::MeshData tile = pieces.hexTile.data();
  const double tileTurn =
      turning(tile.vertices[tile.indices[0]].position, tile.vertices[tile.indices[1]].position,
              tile.vertices[tile.indices[2]].position);
  const auto tiles = radiusFourBoard();
  const Scene::MeshBuilder gaps = BoardPieces::gapsBetween(tiles);
  const Scene::MeshData data = gaps.data();
  double area = 0;
  for (std::size_t t = 0; t + 2 < data.indices.size(); t += 3) {
    const Scene::Vector3 a = data.vertices[data.indices[t]].position,
                         b = data.vertices[data.indices[t + 1]].position,
                         c = data.vertices[data.indices[t + 2]].position;
    // In the tiles' plane, and none of it inside a tile
    EXPECT_FLOAT_EQ(static_cast<float>(a.y + b.y + c.y), 0);
    const Scene::Vector3 middle = (a + b + c) * (1.0f / 3);
    for (const Hex hex : tiles) {
      if (insideTile(hex, middle)) {
        ADD_FAILURE() << "a gap triangle under the tile at (" << hex.q << ", " << hex.r << ")";
        return;
      }
    }
    // Facing up, as the tiles do (so back-face culling keeps both)
    const double turn = turning(a, b, c);
    EXPECT_GT(turn * tileTurn, 0);
    area += std::fabs(turn) / 2;
  }
  // and all of each hex the tile doesn't cover
  const double hexArea = 3 * std::sqrt(3.0) / 2;
  EXPECT_NEAR(area, static_cast<double>(tiles.size()) * hexArea * (1 - kTileInset * kTileInset),
              1e-3);
}

// Following a chosen corner: the camera slides (eye and target together,
// no zoom) to centre it, eased, no further than kFurthest; and back
TEST(BoardViewTest, TheCameraFollowsTheChosenCorner) {
  CameraFollow follow;
  const auto start = follow.camera(0.3f, 0);
  EXPECT_NEAR((start.eye - gameCamera(0.3f).eye).length(), 0, 1e-5f);
  follow.aim(ScratchPadd::Scene::Vector3{2, 0, 1}, 10);
  const auto half = follow.camera(0.3f, 10 + CameraFollow::kSeconds / 2);
  const auto there = follow.camera(0.3f, 11);
  EXPECT_NEAR(
      (there.target - gameCamera(0.3f).target - ScratchPadd::Scene::Vector3{2, 0, 1}).length(), 0,
      1e-4f);
  EXPECT_NEAR(((there.eye - there.target) - (start.eye - start.target)).length(), 0, 1e-4f);
  EXPECT_GT((half.target - start.target).length(), 0.1f);
  EXPECT_LT((half.target - start.target).length(), (there.target - start.target).length());
  follow.aim(ScratchPadd::Scene::Vector3{100, 0, 0}, 20); // (an edge: no further than kFurthest)
  EXPECT_NEAR(follow.offsetAt(21).length(), CameraFollow::kFurthest, 1e-3f);
  follow.aim(std::nullopt, 30);
  EXPECT_NEAR(follow.offsetAt(31).length(), 0, 1e-5f);
  EXPECT_FALSE(follow.moving(31));
}

// Fitted to a view narrower than a 3DS's screen, the camera sees as much
// across as it did (its field of view widened); in one as wide or wider,
// it's as it was
TEST(BoardViewTest, ANarrowViewWidensTheFieldOfView) {
  const ScratchPadd::Scene::Camera camera = gameCamera(0);
  EXPECT_FLOAT_EQ(static_cast<float>(fittedTo(camera, kDesignAspect).fieldOfView), 50);
  EXPECT_FLOAT_EQ(static_cast<float>(fittedTo(camera, 2.5f).fieldOfView), 50);
  const float aspect = 1.2f;
  const float wider = static_cast<float>(fittedTo(camera, aspect).fieldOfView);
  EXPECT_GT(wider, 50);
  // (as wide across: the half-widths' tangents times each aspect agree)
  constexpr float kRadians = 3.14159265f / 360;
  EXPECT_NEAR(std::tan(wider * kRadians) * aspect, std::tan(50 * kRadians) * kDesignAspect, 1e-4);
}

// A console's screen is fitted as the cameras were made for: the DS's 4:3
// sees the board through the same field of view as a 3DS, its board as big
// on the screen as before the desktop's fitting came (the whole board's
// height in it the same), where fitting it as its own 4:3 drew the board at
// 0.8 of that. A desktop window's board is still fitted as its own
TEST(BoardViewTest, AConsolesScreenSeesTheBoardAsTheCamerasWereMadeFor) {
  const ScratchPadd::Scene::Camera camera = gameCamera(0);
  const auto fov = [&](float width, float height, bool desktop) {
    return static_cast<float>(fittedTo(camera, fittedAspect(width, height, desktop)).fieldOfView);
  };
  EXPECT_FLOAT_EQ(fov(256, 192, false), 50); // (a DS: the camera as made)
  EXPECT_FLOAT_EQ(fov(400, 240, false), 50); // (a 3DS)
  // (how big the board is on the screen, against the camera as made: a
  // point's height on it goes as one over the half view's tangent)
  constexpr float kRadians = 3.14159265f / 360;
  const auto size = [&](float degrees) {
    return std::tan(50 * kRadians) / std::tan(degrees * kRadians);
  };
  EXPECT_FLOAT_EQ(size(fov(256, 192, false)), 1);
  // (the DS's screen fitted as its own, as a desktop window that shape is:
  // the board at 0.8 of its size)
  EXPECT_NEAR(size(fov(256, 192, true)), 0.8f, 1e-3f);
  EXPECT_GT(fov(1104, 900, true), 50); // (a 1440 x 900 window's board, beside the dock)
}

// The player's own look (ViewControl): as the game's until moved; the wheel
// in and out between its limits, toward the point under the mouse; orbit
// within its turn and tilt; Home back to the game's
TEST(BoardViewTest, ThePlayersLookIsTheGamesUntilMoved) {
  const ScratchPadd::Scene::Camera game = gameCamera(0.3f);
  ViewControl view;
  EXPECT_FALSE(view.moved());
  EXPECT_EQ(view.apply(game).eye, game.eye);
  view.zoom(game, 0);
  view.home();
  EXPECT_FALSE(view.moved());
}

TEST(BoardViewTest, TheWheelZoomsBetweenTheWholeBoardAndAFewHexes) {
  const ScratchPadd::Scene::Camera game = gameCamera(0);
  const auto distance = [](const ScratchPadd::Scene::Camera &c) {
    return static_cast<float>((c.eye - c.target).length());
  };
  ViewControl view;
  view.zoom(game, 2);
  EXPECT_TRUE(view.moved());
  EXPECT_NEAR(distance(view.apply(game)), distance(game) * 0.85f * 0.85f, 1e-3);
  view.zoom(game, 40);
  EXPECT_NEAR(distance(view.apply(game)), ViewControl::kNearest, 1e-3);
  view.zoom(game, -80);
  EXPECT_NEAR(distance(view.apply(game)), ViewControl::kFarthest, 1e-3);
}

// Zooming toward a point moves the pivot toward it, as far as the distance
// shrinks, and never off the board's middle by more than kMostPan
TEST(BoardViewTest, TheWheelZoomsTowardThePointer) {
  const ScratchPadd::Scene::Camera game = gameCamera(0);
  ViewControl view;
  view.zoom(game, 1, ScratchPadd::Scene::Vector3{3, 0, 1.2f});
  const ScratchPadd::Scene::Camera camera = view.apply(game);
  EXPECT_NEAR(camera.target.x, 3 * (1 - 0.85f), 1e-3);
  EXPECT_NEAR(camera.target.y, 0, 1e-4);
  for (int i = 0; i < 40; ++i)
    view.zoom(game, 1, ScratchPadd::Scene::Vector3{20, 0, 20});
  EXPECT_LE(view.apply(game).target.length(), ViewControl::kMostPan + 1e-3);
}

TEST(BoardViewTest, OrbitStaysWithinItsTurnAndTilt) {
  const ScratchPadd::Scene::Camera game = gameCamera(0);
  constexpr float kDegrees = 180 / 3.14159265f;
  const auto tiltOf = [&](const ScratchPadd::Scene::Camera &c) {
    const auto back = c.eye - c.target;
    return std::asin(static_cast<float>(back.y) / static_cast<float>(back.length())) * kDegrees;
  };
  const auto turnOf = [&](const ScratchPadd::Scene::Camera &c) {
    const auto back = c.eye - c.target;
    return std::atan2(static_cast<float>(back.x), static_cast<float>(back.z)) * kDegrees;
  };
  ViewControl view;
  view.orbit(game, 10, 5);
  EXPECT_NEAR(turnOf(view.apply(game)), turnOf(game) + 10, 1e-2);
  EXPECT_NEAR(tiltOf(view.apply(game)), tiltOf(game) + 5, 1e-2);
  view.orbit(game, 100, 100);
  EXPECT_NEAR(turnOf(view.apply(game)), turnOf(game) + ViewControl::kMostTurn, 1e-2);
  EXPECT_NEAR(tiltOf(view.apply(game)), ViewControl::kMostTilt, 1e-2);
  view.orbit(game, -200, -200);
  EXPECT_NEAR(turnOf(view.apply(game)), turnOf(game) - ViewControl::kMostTurn, 1e-2);
  EXPECT_NEAR(tiltOf(view.apply(game)), ViewControl::kLeastTilt, 1e-2);
  view.home();
  EXPECT_EQ(view.apply(game).eye, game.eye);
}
