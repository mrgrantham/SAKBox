// CameraRig.cpp - the board's show camera (CameraRig.hpp)
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/CameraRig.hpp>
#include <CosmicHex/Handheld/Platform.hpp>

#include <algorithm>
#include <cmath>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;

namespace {
// Each step is cut into this many, so the spring stays steady at a DS's
// 20 frames a second as at a desktop's 120
constexpr int kSubsteps = 4;
const float kLogZoom = std::log(CameraRig::kZoom);
} // namespace

void CameraRig::pull(Channel &channel, float goal, float seconds) {
  // (critically damped: as fast as it can get there without overshooting)
  const float k = kStiffness;
  channel.speed += (k * k * (goal - channel.value) - 2 * k * channel.speed) * seconds;
}

void CameraRig::step(double seconds, const Scene::Camera &game) {
  homeX_ = static_cast<float>(game.target.x);
  homeZ_ = static_cast<float>(game.target.z);
  if (!away_) {
    if (!aim_)
      return; // (at home, and staying)
    // (leaving the game's own camera, from a standstill)
    away_ = true;
    lookX_ = {homeX_, 0};
    lookZ_ = {homeZ_, 0};
    logNearness_ = tilt_ = {};
  }
  const float goalX = aim_ ? static_cast<float>(aim_->at.x) : homeX_;
  const float goalZ = aim_ ? static_cast<float>(aim_->at.z) : homeZ_;
  const float goalNearness = aim_ ? kLogZoom : 0, goalTilt = aim_ ? aim_->tilt : 0;
  const float h = static_cast<float>(std::clamp(seconds, 0.0, kLongestStep)) / kSubsteps;
  for (int i = 0; i < kSubsteps; ++i) {
    pull(lookX_, goalX, h);
    pull(lookZ_, goalZ, h);
    // (the slide's speed limit is on its speed across the board, whichever way)
    const float across = std::hypot(lookX_.speed, lookZ_.speed);
    if (across > kMostPan) {
      lookX_.speed *= kMostPan / across;
      lookZ_.speed *= kMostPan / across;
    }
    pull(logNearness_, goalNearness, h);
    logNearness_.speed = std::clamp(logNearness_.speed, -kMostZoom, kMostZoom);
    pull(tilt_, goalTilt, h);
    tilt_.speed = std::clamp(tilt_.speed, -kMostTilt, kMostTilt);
    for (Channel *channel : {&lookX_, &lookZ_, &logNearness_, &tilt_})
      channel->value += channel->speed * h;
  }
  if (!aim_ && settledAtHome()) {
    rest(); // (home: the game's own camera, exactly)
    homeX_ = static_cast<float>(game.target.x);
    homeZ_ = static_cast<float>(game.target.z);
  }
}

// Close enough to the game's camera, and slow enough, that letting go of
// it can't be seen (a hundredth of a unit, a fifth of a percent nearer)
bool CameraRig::settledAtHome() const {
  return std::hypot(lookX_.value - homeX_, lookZ_.value - homeZ_) < 0.01f &&
         std::abs(logNearness_.value) < 0.002f && std::abs(tilt_.value) < 0.002f &&
         std::hypot(lookX_.speed, lookZ_.speed) < 0.05f;
}

Scene::Camera CameraRig::over(const Scene::Camera &game) const {
  if (!away_)
    return game;
  Scene::Camera camera = game;
  camera.target = Scene::Vector3{lookX_.value, game.target.y, lookZ_.value};
  // (the game's way of looking kept: the same direction round the board,
  // the eye nearer and lower)
  const Scene::Vector3 back = game.eye - game.target;
  const auto backX = static_cast<float>(back.x), backY = static_cast<float>(back.y),
             backZ = static_cast<float>(back.z);
  const float across = std::hypot(backX, backZ);
  const float distance = std::hypot(across, backY) / nearness();
  if (across < 1e-4f) { // (looking straight down: no way round to lower it)
    camera.eye = camera.target + back * (1 / nearness());
  } else {
    // (no lower than kLowestElevation, unless the game's camera already is)
    const float gameElevation = std::atan2(backY, across);
    const float elevation =
        std::max(gameElevation - tilt_.value, std::min(kLowestElevation, gameElevation));
    const float level = std::cos(elevation) * distance / across;
    camera.eye = camera.target +
                 Scene::Vector3{backX * level, std::sin(elevation) * distance, backZ * level};
  }
#if defined(COSMIC_HEX_DESKTOP)
  // (a desktop's depth buffer is fine: it draws as near as a player's own
  // look does, so the low close-up's foot is never cut away; the shows
  // over the board follow its near plane, TopViews' nearness)
  camera.nearPlane = std::min(camera.nearPlane, ViewControl::kNearPlane);
#endif
  return camera;
}

double CameraRig::secondsToFrame(Scene::Vector3 at, float tilt) const {
  const float fromX = away_ ? lookX_.value : homeX_, fromZ = away_ ? lookZ_.value : homeZ_;
  const float slide =
      std::hypot(static_cast<float>(at.x) - fromX, static_cast<float>(at.z) - fromZ) / kMostPan;
  const float zoom = std::abs(kLogZoom - logNearness_.value) / kMostZoom;
  const float lower = std::abs(tilt - tilt_.value) / kMostTilt;
  return std::max({slide, zoom, lower});
}

float CameraRig::nearness() const { return std::exp(logNearness_.value); }

} // namespace CosmicHex::Handheld
