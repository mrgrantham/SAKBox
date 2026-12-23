// TopShowsDiscovery.cpp - tiles turned over (DiscoveryShow) and the two
// cards dealt after buying (DealtShow): TopShows.hpp
#include <CosmicHex/Handheld/TopShows.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

namespace Motion = ScratchPadd::Motion;

namespace {
// When a Settle curve first reaches its end (the "back" curve's, before
// its overshoot): a landing's touch, for its sound
constexpr float kSettleTouches = 0.37f;
} // namespace

// --------------------------------------------------------------- Discovery

void DiscoveryShow::arrived(const State &before, const State &after, double startAt,
                            std::optional<int> you) {
  you_ = you;
  shownBig_.clear();
  for (Discovery::Found &found : Discovery::between(before, after))
    queue_.push_back(std::move(found));
  if (!queue_.empty() && !startsAt_)
    startsAt_ = startAt;
}

bool DiscoveryShow::goingBack(double now) const {
  const auto m = moment(now);
  return m && m->down > 0;
}

DiscoveryShow::Step DiscoveryShow::update(double now,
                                          const std::function<void(Art::Face)> &closeUp) {
  Step step;
  if (queue_.empty() || !startsAt_ || now < *startsAt_)
    return step;
  if (!closeUpDrawn_) {
    if (closeUp)
      closeUp(queue_.front().face);
    closeUpDrawn_ = true;
    startsAt_ = now; // (the show starts after the drawing)
  }
  const Discovery::Moment m = Discovery::at(elapsed(now), beats());
  step.redrawMap = m.fade > 0;
  if (m.done) {
    shownBig_.push_back(queue_.front().hex);
    queue_.erase(queue_.begin());
    closeUpDrawn_ = released_ = false;
    waited_ = 0;
    if (queue_.empty()) {
      startsAt_.reset();
      step.redrawMap = true;
    } else {
      startsAt_ = now;
    }
  }
  // (held while a tile shows, but not while its choice is made in the game)
  const bool busy = !queue_.empty() && !waitingForChoice(now);
  if (busy != held_) {
    held_ = busy;
    (busy ? step.hold : step.letGo) = true;
  }
  return step;
}

void DiscoveryShow::waitFor(double until) {
  if (!queue_.empty() && !closeUpDrawn_ && (!startsAt_ || *startsAt_ < until))
    startsAt_ = until;
}

std::vector<SoundMark> DiscoveryShow::soundMarks() const {
  std::vector<SoundMark> marks;
  if (queue_.empty() || !startsAt_ || !closeUpDrawn_)
    return marks;
  const Discovery::Found &found = queue_.front();
  const Discovery::Beats &b = beats();
  const double at = *startsAt_, faceUp = at + b.up + b.turn;
  addMark(marks, {.at = at + b.liftsOff(), .moment = SoundMoment::CardFlip, .loudness = 0.8f});
  addMark(marks,
          {.at = faceUp, .moment = SoundMoment::Find, .pitch = found.planet ? 1 : kRarerFindPitch});
  if (found.number > 0)
    addMark(marks, {.at = faceUp + kSettleTouches * b.chip,
                    .moment = SoundMoment::CardLand,
                    .loudness = 0.7f});
  if (!found.choiceAfter || released_)
    addMark(marks, {.at = at + waited_ + b.toDown() + kSettleTouches * b.down,
                    .moment = SoundMoment::Seat,
                    .ending = true});
  return marks;
}

bool DiscoveryShow::started(double now) const {
  return !queue_.empty() && startsAt_ && now >= *startsAt_ && closeUpDrawn_;
}

float DiscoveryShow::elapsed(double now) const {
  const double since = now - startsAt_.value_or(now);
  if (!queue_.front().choiceAfter)
    return static_cast<float>(since);
  if (!released_)
    return static_cast<float>(std::min(since, static_cast<double>(beats().toDown())));
  return static_cast<float>(since - waited_);
}

bool DiscoveryShow::choiceStillToShow(double now) const {
  for (std::size_t i = 0; i < queue_.size(); ++i)
    if (queue_[i].choiceAfter)
      return i > 0 || !started(now) || elapsed(now) < beats().toWords();
  return false;
}

bool DiscoveryShow::waitingForChoice(double now) const {
  return started(now) && queue_.front().choiceAfter && !released_ &&
         elapsed(now) >= beats().toWords();
}

void DiscoveryShow::release(double now) {
  if (!started(now) || !queue_.front().choiceAfter || released_)
    return;
  released_ = true;
  waited_ = std::max(0.0, now - startsAt_.value_or(now) - beats().toDown());
}

const Discovery::Found *DiscoveryShow::current() const {
  return queue_.empty() ? nullptr : &queue_.front();
}

const Discovery::Beats &DiscoveryShow::beats() const {
  const bool another = you_ && !queue_.empty() && queue_.front().by != *you_;
  return another ? Discovery::kBots : Discovery::kYours;
}

std::optional<Discovery::Moment> DiscoveryShow::moment(double now) const {
  if (!started(now))
    return std::nullopt;
  return Discovery::at(elapsed(now), beats());
}

bool DiscoveryShow::stillToShow(Hex hex, double now) const {
  for (std::size_t i = 0; i < queue_.size(); ++i) {
    if (queue_[i].hex != hex)
      continue;
    const auto m = i == 0 ? moment(now) : std::nullopt;
    return !m || !m->back;
  }
  return false;
}

bool DiscoveryShow::flying(Hex hex, double now) const {
  const auto m = moment(now);
  return m && queue_.front().hex == hex && !m->back;
}

bool DiscoveryShow::shownBig(Hex hex) const {
  return std::ranges::find(shownBig_, hex) != shownBig_.end() ||
         (!queue_.empty() && queue_.front().hex == hex);
}

std::vector<Hex> DiscoveryShow::waitingAfterCurrent() const {
  std::vector<Hex> hexes;
  for (std::size_t i = 1; i < queue_.size(); ++i)
    hexes.push_back(queue_[i].hex);
  return hexes;
}

std::optional<DiscoveryShow::Revealing> DiscoveryShow::revealing(double now) const {
  if (queue_.empty())
    return std::nullopt;
  const auto m = moment(now);
  return Revealing{queue_.front().hex, m ? m->fade : 0.0f};
}

// ------------------------------------------------------------------ Dealt

void DealtShow::deal(const std::vector<Art::Card> &cards, double now) {
  if (on() && cards == cards_)
    return;
  cards_ = cards;
  shown_.start(now);
}

float DealtShow::thrown(std::size_t i, double now) const {
  const auto since = static_cast<float>(shown_.seconds(now));
  return Motion::along(Motion::Curve::Settle,
                       (since - kThrowStagger * static_cast<float>(i)) / kSecondsThrow);
}

float DealtShow::words(std::size_t i, double now) const {
  const auto since = static_cast<float>(shown_.seconds(now));
  return std::clamp(
      (since - kSecondsThrow - kTurnAfter - kTurnStagger * static_cast<float>(i) - kSecondsTurn) /
          kSecondsWordsIn,
      0.0f, 1.0f);
}

std::vector<SoundMark> DealtShow::soundMarks() const {
  std::vector<SoundMark> marks;
  if (!shown_.since)
    return marks;
  for (std::size_t i = 0; i < cards_.size(); ++i)
    addMark(marks, {.at = *shown_.since + kSecondsThrow + kTurnAfter +
                          kTurnStagger * static_cast<double>(i),
                    .moment = SoundMoment::CardFlip});
  return marks;
}

bool DealtShow::dealing(double now) const {
  return on() && !cards_.empty() && turned(cards_.size() - 1, now) < 1;
}

float DealtShow::turned(std::size_t i, double now) const {
  const auto since = static_cast<float>(shown_.seconds(now));
  return std::clamp((since - kSecondsThrow - kTurnAfter - kTurnStagger * static_cast<float>(i)) /
                        kSecondsTurn,
                    0.0f, 1.0f);
}

} // namespace CosmicHex::Handheld
