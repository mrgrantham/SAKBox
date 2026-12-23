// TopShowsFirstRoll.cpp - who goes first: every player's die thrown, ties
// again (FirstRollShow: TopShows.hpp)
#include <CosmicHex/Handheld/TopShows.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

namespace Motion = ScratchPadd::Motion;

// -------------------------------------------------------------- First roll

void FirstRollShow::start(const FirstRoll &roll, std::uint64_t seed, double stepSeconds, double now,
                          std::vector<Dice::Obstacle> obstacles) {
  roll_ = roll;
  obstacles_ = std::move(obstacles);
  seed_ = seed;
  step_ = stepSeconds;
  on_ = !roll.rounds.empty();
  shown_.assign(roll.rounds.size(), std::vector<int>(kMaxPlayers, 0));
  shownAt_.assign(roll.rounds.size(), std::vector<double>(kMaxPlayers, 0));
  finishedAt_.reset();
  leaving_.reset();
  nextRound_.reset();
  startedAt_ = now;
  if (on_) {
    beginRound(0, now);
    landedAt_ = now - kSecondsBetween + kSecondsIn; // (the first once it's faded in)
  }
}

float FirstRollShow::appeared(double now) const {
  return std::clamp(static_cast<float>(now - startedAt_) / kSecondsIn, 0.0f, 1.0f);
}

void FirstRollShow::stop() {
  on_ = false;
  dice_.reset();
  leaving_.reset();
  nextRound_.reset();
}

float FirstRollShow::gone(double now) const {
  if (!leaving_)
    return 1;
  return Motion::along(Motion::Curve::EaseIn,
                       std::clamp(static_cast<float>(now - leftAt_) / kSecondsShrink, 0.0f, 1.0f));
}

std::vector<int> FirstRollShow::throwersOf(std::size_t round) const {
  std::vector<int> throwers;
  const std::vector<int> &faces = roll_.rounds[round];
  for (std::size_t p = 0; p < faces.size(); ++p)
    if (faces[p] > 0)
      throwers.push_back(static_cast<int>(p));
  return throwers;
}

std::unique_ptr<Dice::DiceInTurn> FirstRollShow::newGlass() const {
  // (a lane each, the user's: each die down its own lane from the top,
  // walls between, so none hits another; smaller dice than the roll's)
  const auto lanes = static_cast<int>(roll_.rounds.front().size());
  return std::make_unique<Dice::DiceInTurn>(
      step_, Dice::DiceLanes{.count = lanes, .dieSize = kDieSize}, obstacles_);
}

std::uint64_t FirstRollShow::seedOf(std::size_t round, std::size_t i) const {
  return seed_ * 31 + round * 7 + i;
}

bool FirstRollShow::readyNextRound(bool all) {
  const std::size_t round = round_ + 1;
  const std::vector<int> throwers = throwersOf(round);
  if (!nextRound_) {
    nextRound_ = newGlass();
    readied_ = 0;
  }
  do {
    if (readied_ < throwers.size()) {
      const int player = throwers[readied_];
      nextRound_->ready(player, seedOf(round, readied_),
                        roll_.rounds[round][static_cast<std::size_t>(player)]);
      ++readied_;
    }
  } while (all && readied_ < throwers.size());
  return readied_ >= throwers.size();
}

void FirstRollShow::beginRound(std::size_t round, double now) {
  if (round == 0) {
    dice_ = newGlass();
  } else {
    // (the last round's dice shrink away, where they vanished; the tie's
    // glass, its dice readied, in its place)
    leaving_ = std::move(dice_);
    leftAt_ = now;
    dice_ = std::move(nextRound_);
  }
  round_ = round;
  next_ = 0;
  throwers_ = throwersOf(round);
  simulated_ = now;
  landedAt_ = now - kSecondsBetween; // (the first thrown at once)
}

void FirstRollShow::throwNext(double now) {
  if (!dice_ || next_ >= throwers_.size())
    return;
  const int player = throwers_[next_];
  dice_->throwDie(player, seedOf(round_, next_),
                  roll_.rounds[round_][static_cast<std::size_t>(player)]);
  ++next_;
  landedAt_.reset();
  simulated_ = now;
}

void FirstRollShow::throwTies(double now) {
  if (!dice_ || next_ >= throwers_.size())
    return;
  leaving_.reset();
  dice_->throwReady();
  next_ = throwers_.size();
  landedAt_.reset();
  simulated_ = now;
}

void FirstRollShow::stepTo(double now) {
  for (int steps = 0; simulated_ + step_ <= now && steps < 4; ++steps) {
    dice_->step();
    simulated_ += step_;
  }
  if (simulated_ + step_ <= now)
    simulated_ = now;
}

void FirstRollShow::noteLanded(double now) {
  for (const int thrower : throwers_) {
    const auto player = static_cast<std::size_t>(thrower);
    if (dice_->settled(thrower) && shown_[round_][player] == 0) {
      shown_[round_][player] = roll_.rounds[round_][player];
      shownAt_[round_][player] = now;
    }
  }
}

void FirstRollShow::update(double now) {
  if (!on_ || !dice_)
    return;
  // The physics stepped to now, a fixed step at a time (a few at most a
  // frame, so a slow frame doesn't stall)
  stepTo(now);
  // A die has landed: its number by its player's name (a tie's each as it
  // lands)
  noteLanded(now);
  if (leaving_ && gone(now) >= 1)
    leaving_.reset();
  if (dice_->moving())
    return;
  if (!landedAt_)
    landedAt_ = now;
  const double sinceLanded = now - *landedAt_;
  if (next_ < throwers_.size()) {
    // (the first round's one at a time; a tie's together, once the last
    // round's dice have gone)
    if (round_ == 0 && sinceLanded >= kSecondsBetween)
      throwNext(now);
    else if (round_ > 0 && gone(now) >= 1)
      throwTies(now);
    return;
  }
  if (round_ + 1 < roll_.rounds.size()) {
    // (the tie's dice readied while the numbers are read, one a frame, so
    // the last round's dice shrink away smoothly after)
    if (readyNextRound(false) && sinceLanded >= kSecondsBetweenRounds)
      beginRound(round_ + 1, now);
    return;
  }
  if (!finishedAt_)
    finishedAt_ = now;
}

void FirstRollShow::hurry(double now) {
  if (!on_)
    return;
  if (finishedAt_) {
    finishedAt_ = now - kSecondsRead; // (read already: on to the game)
    return;
  }
  if (next_ < throwers_.size()) {
    // (the moving die set down where it lands; a tie's thrown at once)
    if (round_ == 0)
      throwNext(now);
    else
      throwTies(now);
    return;
  }
  // (the round's dice moving, or the round done: the next round now)
  if (dice_)
    for (const int thrower : throwers_)
      dice_->settleNow(thrower);
  if (round_ + 1 < roll_.rounds.size())
    readyNextRound(true);
  landedAt_ = now - kSecondsBetweenRounds;
  update(now);
}

float FirstRollShow::sorted(double now, int order) const {
  if (!finishedAt_)
    return 0;
  constexpr float kPause = 0.4f; // (the last number read first)
  const float t =
      (static_cast<float>(now - *finishedAt_) - kPause - kSortStagger * static_cast<float>(order)) /
      kSecondsSort;
  return std::clamp(t, 0.0f, 1.0f);
}

float FirstRollShow::sortedWords(double now, int order) const {
  if (!finishedAt_)
    return 0;
  constexpr float kPause = 0.4f; // (as sorted's)
  const float since = static_cast<float>(now - *finishedAt_) - kPause -
                      kSortStagger * static_cast<float>(order) - kSecondsSort;
  return std::clamp(since / kSecondsWordsIn, 0.0f, 1.0f);
}

bool FirstRollShow::done(double now) const {
  return on_ && finishedAt_ && now - *finishedAt_ >= kSecondsRead;
}

double FirstRollShow::shownAt(std::size_t round, int player) const {
  if (round >= shownAt_.size() || player < 0 || player >= kMaxPlayers)
    return 0;
  return shownAt_[round][static_cast<std::size_t>(player)];
}

int FirstRollShow::shown(std::size_t round, int player) const {
  if (round >= shown_.size() || player < 0 || player >= kMaxPlayers)
    return 0;
  return shown_[round][static_cast<std::size_t>(player)];
}

} // namespace CosmicHex::Handheld
