#include <CosmicHex/Dice/TrayObstacles.hpp>

#include <algorithm>

namespace CosmicHex::Dice {

namespace {
using cyclone::real;
using cyclone::Vector3;

// The obstacles' filter: a category of their own, touching everything but
// each other (the dice are in the default category, 1)
constexpr cyclone::CollisionFilter kObstacleFilter{.category = 2, .mask = ~std::uint32_t{2}};
// (as DiceInTurn's settled dice: heavy, not massless)
constexpr double kHeavy = 1000;
} // namespace

void TrayObstacles::addTo(cyclone::World &world, std::span<const Obstacle> obstacles, double width,
                          double depth, double height) {
#if defined(__NDS__) || defined(__3DS__)
  // (a desktop's alone: a console's dice are on the glass, where nothing
  // stands, and its program is the smaller without this)
  (void)world, (void)obstacles, (void)width, (void)depth, (void)height;
#else
  for (const Obstacle &o : obstacles) {
    // (cut to the tray, a hair inside its walls, floor and lid)
    const double left = std::max(o.x - o.halfWidth, -width / 2 + kClear);
    const double right = std::min(o.x + o.halfWidth, width / 2 - kClear);
    const double back = std::max(o.z - o.halfDepth, -depth / 2 + kClear);
    const double front = std::min(o.z + o.halfDepth, depth / 2 - kClear);
    const double top = std::min(o.height, height - kClear);
    if (right - left < 2 * kClear || front - back < 2 * kClear || top < 2 * kClear)
      continue;
    auto box = std::make_unique<Box>();
    box->body = &box->rigid;
    box->filter = kObstacleFilter;
    box->halfSize =
        Vector3(static_cast<real>((right - left) / 2), static_cast<real>((top - kClear) / 2),
                static_cast<real>((front - back) / 2));
    cyclone::RigidBody &body = box->rigid;
    body.setPosition(Vector3(static_cast<real>((left + right) / 2),
                             static_cast<real>((kClear + top) / 2),
                             static_cast<real>((back + front) / 2)));
    body.setOrientation(cyclone::Quaternion());
    body.setVelocity(Vector3());
    body.setRotation(Vector3());
    body.setAcceleration(Vector3());
    // (any speed a die's hit gives it gone by the next step: it stays put)
    body.setLinearDamping(0);
    body.setAngularDamping(0);
    body.clearAccumulators();
    body.setMass(static_cast<real>(kHeavy));
    cyclone::Matrix3 tensor;
    tensor.setBlockInertiaTensor(box->halfSize, static_cast<real>(kHeavy));
    body.setInertiaTensor(tensor);
    body.setCanSleep(true);
    body.calculateDerivedData();
    body.setAwake(false);
    world.addBody(&body);
    world.addShape(box.get());
    boxes_.push_back(std::move(box));
  }
#endif
}

} // namespace CosmicHex::Dice
