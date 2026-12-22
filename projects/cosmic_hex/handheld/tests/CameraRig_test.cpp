// The board's show camera (CameraRig): it comes close to a point and goes
// back to the game's own camera within its speed limits, slow in and slow
// out, carrying its speed through a change of aim, at a DS's frame rate
// as at a desktop's; it looks the game's way, twice as close and lower;
// and each console's low angle keeps the board's pieces past its near
// plane
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/CameraRig.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

using namespace CosmicHex::Handheld;
using ScratchPadd::Scene::Camera;
using ScratchPadd::Scene::Vector3;

namespace {

constexpr double kFrame = 1.0 / 60;

// How a rig moved over some frames: its fastest slide (units a second),
// zoom (the log of its nearness a second) and tilt (radians a second), and
// the most its slide's speed changed in a frame
struct Moved {
  float slide = 0, zoom = 0, tilt = 0, slideChange = 0;
};
Moved stepFor(CameraRig &rig, double seconds, const Camera &game, double frame = kFrame) {
  Moved most;
  Vector3 at = rig.lookingAt();
  float nearness = rig.nearness(), tilt = rig.tilt(), slide = 0;
  for (double t = 0; t < seconds; t += frame) {
    rig.step(frame, game);
    const Vector3 now = rig.lookingAt();
    const auto f = static_cast<float>(frame);
    const float speed = (now - at).length() / f;
    most.slide = std::max(most.slide, speed);
    most.slideChange = std::max(most.slideChange, std::abs(speed - slide));
    most.zoom = std::max(most.zoom, std::abs(std::log(rig.nearness() / nearness)) / f);
    most.tilt = std::max(most.tilt, std::abs(rig.tilt() - tilt) / f);
    at = now;
    slide = speed;
    nearness = rig.nearness();
    tilt = rig.tilt();
  }
  return most;
}

// A rig that's come close to `at` from the game's camera and settled there
CameraRig settledAt(Vector3 at, float tilt, const Camera &game) {
  CameraRig rig;
  rig.aim(CameraRig::Close{.at = at, .tilt = tilt});
  stepFor(rig, 4, game);
  return rig;
}

float elevationOf(const Camera &camera) {
  const Vector3 back = camera.eye - camera.target;
  return std::atan2(back.y, std::hypot(back.x, back.z));
}

} // namespace

// From the whole board to twice as close to a ship's corner and lower:
// never faster than its limits, starting from a standstill and arriving
// without overshooting, there in about a second and a half
TEST(CameraRigTest, ComesCloseWithinItsSpeedLimits) {
  const Camera game = gameCamera(0);
  const Vector3 corner{3, 0, -2};
  CameraRig rig;
  EXPECT_FALSE(rig.away());
  rig.aim(CameraRig::Close{.at = corner, .tilt = kCloseUpTilt});
  rig.step(kFrame, game);
  EXPECT_TRUE(rig.away());
  EXPECT_LT((rig.lookingAt() - game.target).length() / kFrame, 1); // (from a standstill)
  const Moved moved = stepFor(rig, 1.5, game);
  EXPECT_LE(moved.slide, CameraRig::kMostPan * 1.01f);
  EXPECT_LE(moved.zoom, CameraRig::kMostZoom * 1.01f);
  EXPECT_LE(moved.tilt, CameraRig::kMostTilt * 1.01f);
  EXPECT_GT(moved.slide, CameraRig::kMostPan * 0.9f); // (a far corner: at its limit a while)
  EXPECT_NEAR((rig.lookingAt() - corner).length(), 0, 0.15f);
  EXPECT_NEAR(rig.nearness(), CameraRig::kZoom, 0.1f);
  stepFor(rig, 2, game);
  EXPECT_NEAR((rig.lookingAt() - corner).length(), 0, 0.01f);
  EXPECT_LE(rig.nearness(), CameraRig::kZoom * 1.001f); // (never past it)
  EXPECT_NEAR(rig.tilt(), kCloseUpTilt, 0.01f);
}

// A second ship while it's close: it slides there still close, its speed
// carried through the change rather than stopped and started again
// (Lasseter 2.5: never brought to a stop before the next action), and at
// most a little faster or slower each frame
TEST(CameraRigTest, ANewAimCarriesItsSpeed) {
  const Camera game = gameCamera(0);
  CameraRig rig;
  rig.aim(CameraRig::Close{.at = {-2, 0, 0}, .tilt = kCloseUpTilt});
  stepFor(rig, 0.6, game);
  rig.aim(CameraRig::Close{.at = {2, 0, 2}, .tilt = kCloseUpTilt});
  const Moved moved = stepFor(rig, 2.5, game);
  EXPECT_LE(moved.slide, CameraRig::kMostPan * 1.01f);
  EXPECT_LT(moved.slideChange, 2.0f); // (units a second, from one frame to the next)
  EXPECT_NEAR((rig.lookingAt() - Vector3{2, 0, 2}).length(), 0, 0.05f);
  EXPECT_NEAR(rig.nearness(), CameraRig::kZoom, 0.01f);
}

// Back to the game's own camera, slowly, and exactly it once there: the
// rig lets go and the game's camera is drawn as it is
TEST(CameraRigTest, BackToTheGamesOwnCameraExactly) {
  const Camera game = gameCamera(0.4f);
  CameraRig rig = settledAt({1, 0, 2}, kCloseUpTilt, game);
  rig.aim(std::nullopt);
  const Moved out = stepFor(rig, 0.5, game);
  EXPECT_TRUE(rig.away()); // (half a second on, still easing out)
  EXPECT_LE(out.zoom, CameraRig::kMostZoom * 1.01f);
  stepFor(rig, 3, game);
  EXPECT_FALSE(rig.away());
  const Camera back = rig.over(game);
  EXPECT_EQ(back.eye.x, game.eye.x);
  EXPECT_EQ(back.eye.y, game.eye.y);
  EXPECT_EQ(back.target.z, game.target.z);
  EXPECT_EQ(back.nearPlane, game.nearPlane);
}

// ...wherever the game's camera has gone meanwhile (following a corner
// you chose: CameraFollow), and the slide there is within its limit too
TEST(CameraRigTest, BackToWhereTheGamesCameraIsNow) {
  CameraFollow follow;
  CameraRig rig = settledAt({-3, 0, 1}, 0, gameCamera(0));
  rig.aim(std::nullopt);
  follow.aim(Vector3{2, 0, 1}, 0);
  Moved most;
  for (double t = 0; t < 4; t += kFrame) {
    const Moved moved = stepFor(rig, kFrame, follow.camera(0, t));
    most.slide = std::max(most.slide, moved.slide);
  }
  EXPECT_FALSE(rig.away());
  EXPECT_LE(most.slide, CameraRig::kMostPan * 1.01f);
  EXPECT_NEAR((rig.over(follow.camera(0, 4)).target - follow.camera(0, 4).target).length(), 0,
              1e-6f);
}

// Close, it looks the game's way round the board from half as far, as
// much lower as its tilt, at the point it came to; never lower than
// kLowestElevation; and on a desktop it draws as near as a player's own
// look does, so the low view's foot isn't cut away
TEST(CameraRigTest, LooksTheGamesWayCloserAndLower) {
  const Camera game = gameCamera(0.3f);
  const Vector3 corner{2, 0, -1};
  const Camera close = settledAt(corner, kCloseUpTilt, game).over(game);
  EXPECT_NEAR((close.target - corner).length(), 0, 0.01f);
  const Vector3 back = game.eye - game.target, nearBack = close.eye - close.target;
  EXPECT_NEAR(nearBack.length(), back.length() / CameraRig::kZoom, 0.01f);
  EXPECT_NEAR(std::atan2(nearBack.x, nearBack.z), std::atan2(back.x, back.z), 1e-4f);
  EXPECT_NEAR(elevationOf(game) - elevationOf(close), kCloseUpTilt, 0.01f);
  EXPECT_EQ(close.nearPlane, ViewControl::kNearPlane); // (the tests run as a desktop)
  const Camera lowest = settledAt(corner, 1.2f, game).over(game);
  EXPECT_NEAR(elevationOf(lowest), CameraRig::kLowestElevation, 1e-3f);
}

// Over a desktop player's own look (ViewControl: zoomed and orbited), it
// comes close the way they look and goes back to their look, not the game's
TEST(CameraRigTest, OverThePlayersOwnLook) {
  const Camera game = gameCamera(0);
  ViewControl view;
  view.zoom(game, 3);
  view.orbit(game, 12, 8);
  const Camera theirs = view.apply(game);
  CameraRig rig = settledAt({1, 0, 1}, 0, theirs);
  const Camera during = rig.over(theirs);
  EXPECT_NEAR((during.eye - during.target).length(), (theirs.eye - theirs.target).length() / 2,
              0.01f);
  EXPECT_NEAR(
      (during.eye - during.target).normalised().dot((theirs.eye - theirs.target).normalised()), 1,
      1e-4f);
  rig.aim(std::nullopt);
  stepFor(rig, 4, theirs);
  EXPECT_FALSE(rig.away());
  EXPECT_NEAR((rig.over(theirs).eye - theirs.eye).length(), 0, 1e-6f);
}

// The same move at a DS's 20 frames a second as at 60: the same path
// (a frame's step cut into four), and a long frame never jumps
TEST(CameraRigTest, TheSameMoveAtADsFrameRate) {
  const Camera game = gameCamera(0);
  CameraRig desktop, ds;
  for (CameraRig *rig : {&desktop, &ds}) {
    rig->aim(CameraRig::Close{.at = {2, 0, -2}, .tilt = kCloseUpTilt});
    rig->step(0, game); // (setting off from the game's camera)
  }
  stepFor(desktop, 0.8, game);
  const Moved dsMoved = stepFor(ds, 0.8, game, 1.0 / 20);
  EXPECT_NEAR((desktop.lookingAt() - ds.lookingAt()).length(), 0, 0.08f);
  EXPECT_NEAR(desktop.nearness(), ds.nearness(), 0.03f);
  EXPECT_LE(dsMoved.slide, CameraRig::kMostPan * 1.01f);
  CameraRig paused;
  paused.aim(CameraRig::Close{.at = {2, 0, -2}, .tilt = 0});
  paused.step(5, game); // (a frame five seconds long: a tenth of a second's move)
  EXPECT_LT((paused.lookingAt() - game.target).length(),
            CameraRig::kMostPan * CameraRig::kLongestStep + 1e-3f);
}

// How long it needs: the slowest of its three ways at its limit. From the
// whole board, the zoom's (ln 2 / 0.9 = 0.77 s) unless the slide's is
// longer; already close by, little
TEST(CameraRigTest, HowLongItNeedsToComeClose) {
  const Camera game = gameCamera(0);
  CameraRig rig;
  rig.step(kFrame, game); // (where the game's camera is)
  EXPECT_NEAR(rig.secondsToFrame(game.target + Vector3{1, 0, 0}, 0),
              std::log(CameraRig::kZoom) / CameraRig::kMostZoom, 1e-3);
  EXPECT_NEAR(rig.secondsToFrame(game.target + Vector3{6, 0, 0}, 0), 1, 1e-3);
  const CameraRig close = settledAt({1, 0, 1}, kCloseUpTilt, game);
  EXPECT_LT(close.secondsToFrame({1.3f, 0, 1}, kCloseUpTilt), 0.1);
  EXPECT_NEAR(close.secondsToFrame({1, 0, 1}, 0), kCloseUpTilt / CameraRig::kMostTilt, 0.02);
}

// Each console's low angle keeps a colony's top at the foot of its
// screen past the board's near plane (anything nearer is cut away), and
// one degree lower wouldn't: each is as low as its screen allows, the DS's
// as low as the 3DS's now its screen is fitted as the cameras were made for
TEST(CameraRigTest, EachConsolesLowAngleKeepsThePiecesPastTheNearPlane) {
  // (how far past the near plane a colony's top is at the screen's foot,
  // twice as close and `degrees` lower, on a console's screen `wide` by
  // `high`, fitted as the app fits it)
  const auto clearance = [](float degrees, float wide, float high) {
    const Camera game = gameCamera(0);
    const Camera close =
        fittedTo(settledAt(game.target, degrees * kRadiansADegree, game).over(game),
                 fittedAspect(wide, high, false));
    const float elevation = elevationOf(close);
    const float halfView = static_cast<float>(close.fieldOfView) / 2 * kRadiansADegree;
    const float height = close.eye.y;
    // (the ray through the screen's foot meets the board this far along
    // the camera's view: the same all along the foot, as the camera
    // doesn't roll)
    const float depth = height / std::sin(elevation + halfView) * std::cos(halfView);
    return depth - BoardPieces::kColonyTop * std::sin(elevation) - kBoardNearPlane;
  };
  EXPECT_GT(clearance(kConsoleCloseUpTiltDegrees, 256, 192), 0); // (a DS)
  EXPECT_LT(clearance(kConsoleCloseUpTiltDegrees + 1, 256, 192), 0);
  EXPECT_GT(clearance(kConsoleCloseUpTiltDegrees, 400, 240), 0); // (a 3DS)
  EXPECT_LT(clearance(kConsoleCloseUpTiltDegrees + 1, 400, 240), 0);
}
