// ShipCloseUp.cpp - a ship's move made a moment (ShipCloseUp.hpp)
#include <CosmicHex/Handheld/ShipCloseUp.hpp>

#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
using ScratchPadd::Motion::along;
using ScratchPadd::Motion::Curve;

double ShipCloseUp::boardMoving() const {
  return std::max(seconds(),
                  lead + std::max(flight + kSecondsChipDrop, BoardMotion::kLandingEnds * flight));
}

float ShipCloseUp::flightAt(double elapsed) const {
  return static_cast<float>(std::max(0.0, elapsed - lead) / flight);
}

float ShipCloseUp::nearness(double elapsed) const {
  if (nearest <= 0 || elapsed <= 0 || elapsed >= seconds())
    return 0;
  // A quick move: in and out again over its flight
  if (lead <= 0 && back <= 0) {
    const auto t = static_cast<float>(elapsed / flight);
    return nearest * along(Curve::Gentle, t < 0.5f ? 2 * t : 2 - 2 * t);
  }
  // Your own: in before it flies, there while it flies and lands, then out
  if (elapsed < lead)
    return nearest * along(Curve::Gentle, static_cast<float>(elapsed / lead));
  const double out = elapsed - lead - flight - hold;
  if (out <= 0)
    return nearest;
  return nearest * (1 - along(Curve::Gentle, static_cast<float>(out / back)));
}

Scene::Camera ShipCloseUp::camera(const Scene::Camera &game, Scene::Vector3 ship,
                                  double elapsed) const {
  const float closer = nearness(elapsed);
  if (closer <= 0)
    return game;
  ship.y = 0; // (the board's plane under it)
  Scene::Camera camera = game;
  camera.target = game.target + (ship - game.target) * closer;
  camera.eye = camera.target + (game.eye - game.target) * (1 - kCloser * closer);
  return camera;
}

} // namespace CosmicHex::Handheld
