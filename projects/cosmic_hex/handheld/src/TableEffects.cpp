// TableEffects.cpp - the touches on the 3D board (TableEffects.hpp)

// (a desktop's and a 3DS's: a DS's program leaves it out, its memory being
// near full, but in its measuring build; the app's COSMIC_HEX_TABLE_EFFECTS)
#if !defined(__NDS__) || defined(COSMIC_HEX_EFFECTS_METER)

#include <CosmicHex/Handheld/TableEffects.hpp>

#include <CosmicHex/Handheld/BoardPick.hpp>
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

#if !defined(__NDS__) && !defined(__3DS__)
Scene::Transform trayUnder(const Scene::Camera &camera, float width, float height, float top,
                           float dieSize, float scale) {
  const Scene::Transform looked = trayOnTable(camera, camera.target, scale);
  // The far side's place: where a die's top there shows at `top` (the board
  // seen from a die's height lower)
  Scene::Camera lowered = camera;
  lowered.eye.y -= dieSize * scale;
  lowered.target.y -= dieSize * scale;
  const auto far = BoardPick::onBoard(lowered, width, height, width / 2, top);
  if (!far)
    return looked;
  const auto [x, z] = *far;
  constexpr auto kHalfDepth = static_cast<float>(Dice::DiceTray::kDepth / 2);
  const Scene::Vector3 under = trayOnTable(camera, {x, 0, z}, scale).apply({0, 0, kHalfDepth});
  // (no farther from the viewer than where the camera looks)
  const Scene::Vector3 nearer = looked.applyToDirection({0, 0, 1});
  return (under - looked.position()).dot(nearer) > 0 ? trayOnTable(camera, under, scale) : looked;
}
#endif

Scene::Transform dieOnTable(const Scene::Transform &table, const Scene::Vector3 &position,
                            const std::array<float, 4> &turn, float gone) {
  const float size = 1 - std::clamp(gone, 0.0f, 1.0f);
  return dieOnGlass(table, position, turn, 0) * Scene::Transform::scaling({size, size, size});
}

std::vector<Dice::Obstacle> obstaclesInTray(std::span<const StandingPiece> pieces,
                                            const Scene::Transform &table, float scale) {
  // (the table's across and toward the viewer, `scale` long each, and its
  // middle: trayOnTable's axes)
  const auto column = [&](int c) {
    return Scene::Vector3{static_cast<float>(table.m[0][static_cast<std::size_t>(c)]),
                          static_cast<float>(table.m[1][static_cast<std::size_t>(c)]),
                          static_cast<float>(table.m[2][static_cast<std::size_t>(c)])};
  };
  const Scene::Vector3 across = column(0), toward = column(2), middle = column(3);
  const float squared = scale * scale;
  std::vector<Dice::Obstacle> obstacles;
  obstacles.reserve(pieces.size());
  for (const StandingPiece &piece : pieces) {
    const Scene::Vector3 from = piece.at - middle;
    const double reach = piece.reach / scale;
    obstacles.push_back({.x = static_cast<double>(from.dot(across)) / squared,
                         .z = static_cast<double>(from.dot(toward)) / squared,
                         .halfWidth = reach,
                         .halfDepth = reach,
                         .height = piece.height / scale});
  }
  return obstacles;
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

#endif // !defined(__NDS__) || defined(COSMIC_HEX_EFFECTS_METER)
