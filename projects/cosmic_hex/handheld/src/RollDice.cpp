#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/PlatformProfile.hpp>
#include <CosmicHex/Handheld/RollDice.hpp>

namespace CosmicHex::Handheld {

namespace {
// Pieces stand in the glass only on a desktop, its dice rolled on the board
// (a console's program leaves that out: the DS's memory is near full)
#if defined(COSMIC_HEX_CONSOLE)
constexpr bool kPiecesInTheGlass = false;
#else
constexpr bool kPiecesInTheGlass = true;
#endif
} // namespace

RollDice::RollDice(double stepSeconds, int mostStepsAFrame)
    : step_(stepSeconds), mostSteps_(mostStepsAFrame), tray_(std::make_unique<Dice::DiceTray>()) {}

void RollDice::throwFrom(std::uint64_t seed, double now, std::optional<std::pair<int, int>> faces,
                         std::vector<Dice::Obstacle> obstacles) {
  seed_ = seed;
  landOn_ = faces;
  obstacles_ = std::move(obstacles);
  // (pieces in the way: the roll the empty glass would throw, kept through
  // a watchdog's throw again)
  if (kPiecesInTheGlass && !obstacles_.empty() && !landOn_)
    landOn_ = rehearse({});
  throwTray(now);
}

std::pair<int, int> RollDice::rehearse(std::span<const Dice::Obstacle> obstacles) {
  std::pair<int, int> rehearsed{};
  const auto most = static_cast<int>(kMostSecondsRolling / step_);
  for (bool settled = false; !settled; ++seed_) {
    Dice::DiceTray rehearsal(obstacles);
    rehearsal.throwDice(seed_);
    for (int i = 0; i < most && !rehearsal.settled(); ++i)
      rehearsal.step(step_);
    settled = rehearsal.settled();
    rehearsed = rehearsal.faces();
    if (settled)
      break;
  }
  return rehearsed;
}

void RollDice::throwTray(double now) {
  // (a host's roll comes only between devices, pieces in the glass only
  // on a desktop: a console without a network leaves the rehearsal out)
  if ((kThisPlatform.network || (kPiecesInTheGlass && !obstacles_.empty())) && landOn_) {
    const std::pair<int, int> faces = *landOn_;
    const std::pair<int, int> rehearsed = rehearse(obstacles_);
    // (from the same start as the rehearsal's)
    tray_ = std::make_unique<Dice::DiceTray>(obstacles_);
    tray_->throwDice(seed_);
    tray_->showFaces(faces, rehearsed);
  } else {
    if (kPiecesInTheGlass && tray_->hasObstacles())
      tray_ = std::make_unique<Dice::DiceTray>(); // (the last roll's pieces gone)
    tray_->throwDice(seed_);
  }
  enter(Stage::Rolling, now);
  owed_ = rolledFor_ = 0;
  last_ = thrownAt_ = now;
  tray_->takeKnocks(knocks_); // (any from the last throw's end: not this one's)
  knocks_.clear();
}

void RollDice::enter(Stage stage, double now) {
  stage_ = stage;
  stageAt_ = now;
  stageSeconds_ = 0;
}

void RollDice::showNumber(double now) {
  rolled_ = tray_->faces();
  enter(Stage::Showing, now);
}

std::optional<std::pair<int, int>> RollDice::update(double now) {
  stageSeconds_ = now - stageAt_;
  // (from the exit on the physics stand still: each stage its time on the
  // clock, the number's from the frame it's first drawn)
  switch (stage_) {
  case Stage::Rolling:
  case Stage::Resting:
    break;
  case Stage::Leaving:
    knocks_.clear();
    if (stageSeconds_ >= RollExit::kSecondsToBadge)
      showNumber(now);
    return std::nullopt;
  case Stage::Showing:
    knocks_.clear();
    if (stageSeconds_ < kSecondsShowing)
      return std::nullopt;
    enter(Stage::Going, now);
    return rolled_;
  case Stage::Going:
    if (stageSeconds_ >= kSecondsGoing)
      stage_ = Stage::Idle;
    [[fallthrough]];
  case Stage::Idle:
    knocks_.clear();
    return std::nullopt;
  }
  // Fixed steps, as many as the clock has moved on (Gregory, Game Engine
  // Architecture 8.5: integrators want a constant step; Doom's tics, Black
  // Book 5.4): the same throw whatever the frame rate (the DS runs 41 to
  // 60), at most mostSteps a frame so a stall slows the dice rather than
  // snowballing
  owed_ += now - last_;
  last_ = now;
  const bool rolling = stage_ == Stage::Rolling;
  int steps = 0;
  for (; owed_ >= step_ && steps < mostSteps_; ++steps) {
    tray_->step(step_);
    owed_ -= step_;
    rolledFor_ += step_;
  }
  if (steps == mostSteps_)
    owed_ = 0; // (behind: let it go)
  // (the hits these steps heard, while rolling)
  tray_->takeKnocks(knocks_);
  if (!rolling)
    knocks_.clear();
  // A watchdog (White, Making Embedded Systems, "Watchdog"): dice still
  // moving after kMostSecondsRolling are thrown again (the next seed), so a
  // roll can't hold the game up (none of 2.4 million test throws needed it,
  // in the three arithmetics at 30 and 60 steps a second: they looked
  // still within 7.3 s)
  // (by the time they've been stepped, not the clock's: on a slow screen they
  // fall behind it, and were thrown again for ever)
  if (stage_ == Stage::Rolling && !tray_->looksStill() && rolledFor_ > kMostSecondsRolling) {
    ++seed_;
    throwTray(now);
    return std::nullopt;
  }
  // (at rest once they look still, about 0.4 s after they stop: settled
  // waited out their last creep, over a second, with the roll already on
  // top; DiceTray::looksStill)
  if (stage_ == Stage::Rolling && tray_->looksStill())
    enter(Stage::Resting, now);
  else if (stage_ == Stage::Resting && stageSeconds_ >= kSecondsResting)
    enter(Stage::Leaving, now);
  return std::nullopt;
}

void RollDice::skip(double now) {
  if (stage_ == Stage::Rolling) {
    const auto most = static_cast<int>(kMostSecondsRolling / step_);
    for (int i = 0; i < most && !tray_->looksStill(); ++i)
      tray_->step(step_);
    tray_->takeKnocks(knocks_); // (heard all at once: not played)
    knocks_.clear();
    if (!tray_->looksStill())
      return; // (the watchdog throws them again)
    showNumber(now);
  } else if (stage_ == Stage::Resting || stage_ == Stage::Leaving) {
    showNumber(now);
  } else if (stage_ == Stage::Showing) {
    stageAt_ = now - 2 * kSecondsShowing; // (long enough: sent next frame)
  } else {
    stage_ = Stage::Idle;
  }
}

} // namespace CosmicHex::Handheld
