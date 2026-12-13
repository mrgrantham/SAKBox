// TrayObstacles.hpp - things standing on the dice's floor that the dice
// bounce off: on a desktop, where the dice are rolled on the board itself,
// the pieces standing there (stations, colonies, ships, the blockade), each
// a box as tall as its piece. They're for the look alone: a roll's numbers
// are decided as they'd be with nothing in the way, and the dice drawn
// bouncing off the pieces have their numbers turned to show them (DiceTray::
// showFaces; DiceInTurn's numbers are the game's anyway), so a piece can
// change how a die lands, never what it says.
//
// Each is a box too heavy to move (Cyclone's contacts went to NaN on a body
// with no mass; a body a thousand times a die's, whose speed is taken away
// each step, stays where it is), kept apart from the others (a collision
// filter) and a hair clear of the floor and walls, so it makes contacts only
// with the dice.
//
//   std::vector<Obstacle> pieces{{.x = 1, .z = 0.5, .height = 0.7}};
//   DiceTray tray(pieces);
#pragma once

#include <cyclone/collide_fine.h>
#include <cyclone/world.h>

#include <memory>
#include <span>
#include <vector>

namespace CosmicHex::Dice {

// A box standing on the floor at (x, z) in the tray's units (DiceTray's:
// x across, z toward the viewer, the floor at y = 0), its half width (x)
// and half depth (z), and its height
struct Obstacle {
  double x = 0, z = 0;
  double halfWidth = 0.3, halfDepth = 0.3, height = 0.5;
};

class TrayObstacles {
public:
  // How far clear of the floor and the walls they're kept
  static constexpr double kClear = 0.05;

  TrayObstacles() = default;
  TrayObstacles(const TrayObstacles &) = delete;
  TrayObstacles &operator=(const TrayObstacles &) = delete;

  // `obstacles` added to `world` (a tray `width` by `depth`, `height`
  // high): each as it is, cut to the tray (none that's outside it)
  void addTo(cyclone::World &world, std::span<const Obstacle> obstacles, double width, double depth,
             double height);
  bool empty() const { return boxes_.empty(); }
  std::size_t size() const { return boxes_.size(); }

private:
  struct Box : cyclone::CollisionBox {
    cyclone::RigidBody rigid;
  };
  std::vector<std::unique_ptr<Box>> boxes_;
};

} // namespace CosmicHex::Dice
