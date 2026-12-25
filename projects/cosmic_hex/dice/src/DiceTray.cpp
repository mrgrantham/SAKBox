#include <CosmicHex/Dice/DiceInTurn.hpp>
#include <CosmicHex/Dice/DiceTray.hpp>

#include <SeededRandom/Generator.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <utility>

namespace CosmicHex::Dice {

namespace {
using cyclone::real;
using cyclone::Vector3;

constexpr real kGravity = -9.81 * 2; // (a die 1 unit across is about 2 cm: heavier feel)
constexpr double kStillSpeed = 0.05; // barely moving: slower than this...
constexpr double kStillFor = 0.5;    // ...for this long
// Looking still: each die lying flat on a face on the floor (its up axis
// within about 11 degrees of straight up), its middle and corners slower than this to
// the eye (a die is 1.2 across)...
constexpr double kLyingFlat = 0.98;
constexpr double kLooksStillSpeed = 0.25;
constexpr double kLooksStillFor = 0.3; // ...for this long
// Dice as still as that but one not flat on the floor (on the other, or
// propped on its edge against it or the glass): it's knocked off (knockOver),
// this fast across and up, and turning over that way, each try harder than
// the last by this much of it, to land about kKnockLands away
constexpr double kKnockAcross = 4, kKnockUp = 2.5, kKnockSpin = 9;
constexpr double kKnockHarder = 0.25;
constexpr double kKnockLands = 2;
constexpr int kMostKnocks = 8; // (then it rests as it is)
// The contacts' sweeps stop once none changes by more than this (a die's
// speed by three thousandths of a unit a second): the dice at rest
// spent most of a DS's physics time on sweeps that changed nothing
constexpr double kSweepTolerance = 0.003;

cyclone::CollisionPlane plane(Vector3 direction, real offset) {
  cyclone::CollisionPlane p;
  p.direction = direction;
  p.offset = offset;
  return p;
}

// A number from low to high, from the generator
real between(SeededRandom::Generator &random, double low, double high) {
  return static_cast<real>(low + (high - low) * random.below(1u << 16) / double((1u << 16) - 1));
}
} // namespace

DiceTray::DiceTray(std::span<const Obstacle> obstacles)
    : world_(cyclone::World::Settings{.maxContacts = 64,
                                      .subSteps = 4,
                                      .friction = static_cast<real>(kFriction),
                                      .restitution = static_cast<real>(kBounce),
                                      .iterations = 64 * 8,
                                      .sweepTolerance = static_cast<real>(kSweepTolerance)}) {
  // The glass: a floor, a lid, and walls at the screen's edges (each plane
  // facing in)
  world_.addPlane(plane({0, 1, 0}, 0));
  world_.addPlane(plane({0, -1, 0}, static_cast<real>(-kHeight)));
  world_.addPlane(plane({1, 0, 0}, static_cast<real>(-kWidth / 2)));
  world_.addPlane(plane({-1, 0, 0}, static_cast<real>(-kWidth / 2)));
  world_.addPlane(plane({0, 0, 1}, static_cast<real>(-kDepth / 2)));
  world_.addPlane(plane({0, 0, -1}, static_cast<real>(-kDepth / 2)));
  // The hits, heard as the world finds them (each sub-step's contacts):
  // looked at from above, across the screen is x (ImpactKnocks' camera a
  // quarter turn round)
  knocks_.setCameraAngle(90);
  world_.contactsFound = [this](std::span<const cyclone::Contact> contacts,
                                cyclone::real_duration seconds) {
    knocks_.hear(contacts, static_cast<float>(seconds));
  };
  for (Die &die : dice_) {
    die.body = &die.rigid;
    die.halfSize = Vector3(kDieSize / 2, kDieSize / 2, kDieSize / 2);
    world_.addBody(&die.rigid);
    world_.addShape(&die);
  }
  // (after the dice: an empty tray is as it always was; a console's dice
  // are on the glass, where nothing stands: TrayObstacles)
#if !defined(__NDS__) && !defined(__3DS__)
  if (!obstacles.empty())
    obstacles_.addTo(world_, obstacles, kWidth, kDepth, kHeight);
#else
  (void)obstacles;
#endif
}

void DiceTray::throwDice(std::uint64_t seed) {
  SeededRandom::Generator random(seed);
  settled_ = pulling_ = looksStill_ = false;
  numbersTurned_ = {};
  shown_.reset();
  still_ = time_ = settleTime_ = offset_ = pullSpeed_ = lookedStill_ = 0;
  leaned_ = 0;
  knocksOver_ = 0;
  for (std::size_t i = 0; i < dice_.size(); ++i) {
    cyclone::RigidBody &body = dice_[i].rigid;
    // In from the left, one nearer the bottom of the screen and one nearer
    // the top, each at its own height, speed, angle and spin, turned at random
    // (in braces, which draw a seed's numbers in the order written: in
    // brackets the compiler picks, and clang-cl drew them last to first, so
    // a seed threw one way on Windows and another on a Mac)
    const real z = (i == 0 ? -1 : 1) * between(random, 0.6, 1.8);
    body.setPosition(Vector3(static_cast<real>(-kWidth / 2 + 0.8), between(random, 1.5, 3.2), z));
    cyclone::Quaternion turn{between(random, -1, 1), between(random, -1, 1), between(random, -1, 1),
                             between(random, -1, 1)};
    turn.normalise();
    body.setOrientation(turn);
    body.setVelocity(
        Vector3{between(random, 9, 16), between(random, -2, 3), between(random, -3, 3)});
    body.setRotation(
        Vector3{between(random, -25, 25), between(random, -25, 25), between(random, -25, 25)});
    const real mass = 1;
    body.setMass(mass);
    cyclone::Matrix3 tensor;
    tensor.setBlockInertiaTensor(dice_[i].halfSize, mass);
    body.setInertiaTensor(tensor);
    body.setLinearDamping(static_cast<real>(0.99));
    body.setAngularDamping(static_cast<real>(0.9));
    body.clearAccumulators();
    body.setAcceleration(0, kGravity, 0);
    body.setCanSleep(true);
    body.setAwake();
    body.calculateDerivedData();
  }
}

void DiceTray::step(double seconds) {
  time_ += seconds;
  world_.startFrame();
  if (pulling_) {
    // The container speeds off to the left: in its frame, the dice feel
    // pushed the other way (as you do when a car pulls away), and the
    // floor's friction drags them along with it
    pullSpeed_ += DiceTray::kPullAcceleration * seconds;
    offset_ += pullSpeed_ * seconds;
    for (Die &die : dice_) {
      die.rigid.setAwake();
      die.rigid.addForce(
          Vector3(static_cast<real>(DiceTray::kPullAcceleration * die.rigid.getMass()), 0, 0));
    }
  }
  world_.runPhysics(static_cast<real>(seconds));
  if (settled_ || pulling_)
    return;
  bool still = true;
  for (const Die &die : dice_) {
    const auto speed = die.rigid.getVelocity().magnitude();
    const auto spin = die.rigid.getRotation().magnitude();
    if (die.rigid.getAwake() && (speed > kStillSpeed || spin > kStillSpeed))
      still = false;
  }
  still_ = still ? still_ + seconds : 0;
  if (still_ >= kStillFor) {
    settled_ = looksStill_ = true;
    settleTime_ = time_;
  }
  // (still to the eye: no die can turn over now, so what's on top stays)
  bool slow = true;
  for (const Die &die : dice_)
    if (die.rigid.getVelocity().magnitude() > kLooksStillSpeed ||
        die.rigid.getRotation().magnitude() * (kDieSize / 2) > kLooksStillSpeed)
      slow = false;
  const bool flat = lyingFlat(dice_[0]) && lyingFlat(dice_[1]);
  lookedStill_ = slow && flat ? lookedStill_ + seconds : 0;
  if (lookedStill_ >= kLooksStillFor)
    looksStill_ = true;
  // (still but not flat: about one throw in sixty. Not waited out: a die
  // can creep down the other for seconds. Never once the roll shows; nor
  // among pieces, where dice often rest on one or against it, and the roll
  // is rehearsed in the empty glass: RollDice)
  leaned_ = slow && !flat ? leaned_ + seconds : 0;
  if (leaned_ >= kLooksStillFor && !looksStill_ && obstacles_.empty() &&
      knocksOver_ < kMostKnocks) {
    knockOver();
    still_ = leaned_ = 0;
  }
}

// Each die not flat on the floor given a knock, as a cocked die on a table
// is, hopping and turning over the way with the most room to land: clear of
// the other die and the glass (always knocked away from the other, one
// leaning on it in a corner bounced off the glass and back onto it). All
// from where the dice are: the same throw knocks the same
void DiceTray::knockOver() {
  constexpr double kSlant = 0.7071;
  constexpr std::array<std::pair<double, double>, 8> kWays{{{-1, 0},
                                                            {1, 0},
                                                            {0, -1},
                                                            {0, 1},
                                                            {-kSlant, -kSlant},
                                                            {-kSlant, kSlant},
                                                            {kSlant, -kSlant},
                                                            {kSlant, kSlant}}};
  const double harder = 1 + kKnockHarder * knocksOver_++;
  for (std::size_t i = 0; i < dice_.size(); ++i) {
    if (lyingFlat(dice_[i]))
      continue;
    cyclone::RigidBody &body = dice_[i].rigid;
    const Vector3 at = body.getPosition(), other = dice_[1 - i].rigid.getPosition();
    const auto roomThatWay = [&at, &other](const std::pair<double, double> &way) {
      const double x = static_cast<double>(at.x) + kKnockLands * way.first;
      const double z = static_cast<double>(at.z) + kKnockLands * way.second;
      const double toGlass = std::min(kWidth / 2 - std::abs(x), kDepth / 2 - std::abs(z));
      const double toOther =
          std::hypot(x - static_cast<double>(other.x), z - static_cast<double>(other.z));
      return std::min(toOther, 2 * toGlass);
    };
    const auto [x, z] = *std::ranges::max_element(kWays, {}, roomThatWay);
    body.setAwake();
    body.setVelocity(Vector3(static_cast<real>(x * kKnockAcross * harder),
                             static_cast<real>(kKnockUp * harder),
                             static_cast<real>(z * kKnockAcross * harder)));
    body.setRotation(Vector3(static_cast<real>(z * kKnockSpin * harder), 0,
                             static_cast<real>(-x * kKnockSpin * harder)));
  }
}

bool DiceTray::lyingFlat(const Die &die) const {
  // (on the floor: one lying on the other die can slide off it)
  if (static_cast<double>(die.rigid.getPosition().y) > kDieSize / 2 + 0.05)
    return false;
  const cyclone::Matrix4 &transform = die.rigid.getTransform();
  for (int axis = 0; axis < 3; ++axis)
    if (std::abs(static_cast<double>(transform.getAxisVector(axis).y)) >= kLyingFlat)
      return true;
  return false;
}

int DiceTray::topFace(const Die &die) const {
  // The die's own axes in the world: whichever points most nearly up is on
  // top. +x 1, -x 6, +y 2, -y 5, +z 3, -z 4 (opposites add to 7)
  const cyclone::Matrix4 &transform = die.rigid.getTransform();
  const std::array<std::pair<Vector3, int>, 3> axes{std::pair{transform.getAxisVector(0), 1},
                                                    std::pair{transform.getAxisVector(1), 2},
                                                    std::pair{transform.getAxisVector(2), 3}};
  int face = 0;
  real best = -2;
  for (const auto &[axis, positive] : axes) {
    if (axis.y > best) {
      best = axis.y;
      face = positive;
    }
    if (-axis.y > best) {
      best = -axis.y;
      face = 7 - positive;
    }
  }
  return face;
}

void DiceTray::showFaces(std::pair<int, int> shown, std::pair<int, int> rehearsed) {
  numbersTurned_ = {turnFaceTo(shown.first, rehearsed.first),
                    turnFaceTo(shown.second, rehearsed.second)};
  shown_ = shown;
}

std::pair<int, int> DiceTray::faces() const {
  return shown_.value_or(std::pair{topFace(dice_[0]), topFace(dice_[1])});
}

void DiceTray::startPull() { pulling_ = true; }

cyclone::Vector3 DiceTray::position(int die) const {
  return dice_[static_cast<std::size_t>(die)].rigid.getPosition();
}

cyclone::Quaternion DiceTray::orientation(int die) const {
  cyclone::Quaternion turn = dice_[static_cast<std::size_t>(die)].rigid.getOrientation();
  turn *= numbersTurned_[static_cast<std::size_t>(die)]; // (the body's, then its numbers')
  return turn;
}

} // namespace CosmicHex::Dice
