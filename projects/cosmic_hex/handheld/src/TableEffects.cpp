// TableEffects.cpp - a desktop's touches on the 3D board (TableEffects.hpp)

// (a desktop's alone: a console's program leaves it out, the DS's memory
// being near full; the app's COSMIC_HEX_ON_A_DESKTOP)
#if !defined(__NDS__) && !defined(__3DS__)

#include <CosmicHex/Handheld/TableEffects.hpp>

#include <CosmicHex/Handheld/DicePieces.hpp>

#include <algorithm>
#include <cmath>

namespace CosmicHex::Handheld {

Scene::Transform trayOnTable(const Scene::Camera &camera, Scene::Vector3 centre, float scale) {
  // The camera's right and its way toward the viewer, as they lie on the
  // board (looking straight down: its up is the way down the screen)
  Scene::Vector3 forward = camera.target - camera.eye;
  forward.y = 0;
  if (forward.length() < 1e-4f)
    forward = Scene::Vector3{camera.up.x, 0, camera.up.z};
  if (forward.length() < 1e-4f)
    forward = {0, 0, -1};
  forward = forward.normalised();
  const Scene::Vector3 up{0, 1, 0};
  const Scene::Vector3 right = forward.cross(up).normalised();
  centre.y = 0;
  return Scene::Transform::fromAxes(right * scale, up * scale, -forward * scale, centre);
}

Scene::Transform dieOnTable(const Scene::Transform &table, const Scene::Vector3 &position,
                            const std::array<float, 4> &turn, float gone) {
  const float size = 1 - std::clamp(gone, 0.0f, 1.0f);
  return dieOnGlass(table, position, turn, 0) * Scene::Transform::scaling({size, size, size});
}

float goneFromTable(double offset) {
  // (the pull's whole way, as long as it takes to leave the glass)
  const float t =
      std::clamp(static_cast<float>(offset / (Dice::DiceTray::kWidth * 1.2)), 0.0f, 1.0f);
  return t * t;
}

std::array<bool, 2> FloorHits::update(std::array<float, 2> heights, double now) {
  std::array<bool, 2> hit{};
  for (std::size_t d = 0; d < dice_.size(); ++d) {
    Die &die = dice_[d];
    const float height = heights[d];
    if (!die.height) {
      die = {.height = height, .speed = 0, .at = now, .hitAt = die.hitAt};
      continue;
    }
    if (height == *die.height || now <= die.at)
      continue; // (no step since: nothing new)
    const auto seconds = static_cast<float>(now - die.at);
    const float speed = (height - *die.height) / seconds;
    // (it was falling fast, and now it isn't, near the floor: it hit)
    if (die.speed < -kFastFall && speed > die.speed * 0.25f && height < kNearFloor &&
        now - die.hitAt >= kSecondsApart) {
      hit[d] = true;
      die.hitAt = now;
    }
    die.height = height;
    die.speed = speed;
    die.at = now;
  }
  return hit;
}

void TableEffects::diceRolling(const Dice::DiceTray &tray, const Scene::Transform &table,
                               double now) {
  const auto toFloat = [](cyclone::real r) { return static_cast<float>(static_cast<double>(r)); };
  const std::array<float, 2> heights{toFloat(tray.position(0).y), toFloat(tray.position(1).y)};
  const std::array<bool, 2> hits = hits_.update(heights, now);
  for (int d = 0; d < 2; ++d) {
    if (!hits[static_cast<std::size_t>(d)])
      continue;
    // (on the table, under the die)
    const cyclone::Vector3 at = tray.position(d);
    const Scene::Vector3 floor = table.apply({toFloat(at.x), 0, toFloat(at.z)});
    dust_.puff({floor.x, floor.y, floor.z}, kDiceDust);
  }
}

void TableEffects::shipMoving(double sinceLanded, std::optional<Scene::Vector3> landing) {
  if (landing && lastSinceLanded_ < 0 && sinceLanded >= 0)
    dust_.puff({landing->x, 0, landing->z}, kShipDust);
  lastSinceLanded_ = sinceLanded;
}

void TableEffects::update(double now) {
  // (a frame's time, but not a long pause's: the dust would vanish unseen)
  const double seconds = lastUpdate_ ? std::clamp(now - *lastUpdate_, 0.0, 0.1) : 0;
  lastUpdate_ = now;
  if (seconds > 0)
    dust_.update(static_cast<float>(seconds));
}

void TableEffects::clear() {
  dust_.clear();
  hits_.reset();
}

} // namespace CosmicHex::Handheld

#endif // !defined(__NDS__) && !defined(__3DS__)
