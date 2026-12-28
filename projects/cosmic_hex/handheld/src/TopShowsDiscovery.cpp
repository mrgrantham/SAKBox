// TopShowsDiscovery.cpp - tiles turned over (DiscoveryShow) and the two
// cards dealt after buying (DealtShow): TopShows.hpp
#include <CosmicHex/Handheld/PlanetFlourish.hpp>
#include <CosmicHex/Handheld/TopShows.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

namespace Motion = ScratchPadd::Motion;

namespace {
// When a Settle curve first reaches its end (the "back" curve's, before
// its overshoot): a landing's touch, for its sound
constexpr float kSettleTouches = 0.37f;

// What a planet that gives something sounds like as its flourish starts; none
// for what has no flourish
std::optional<SoundMoment> soundOf(Art::Face face) {
  switch (face) {
  case Art::Face::PlanetWater:
    return SoundMoment::PlanetWater;
  case Art::Face::PlanetFuel:
    return SoundMoment::PlanetFuel;
  case Art::Face::PlanetCrystals:
    return SoundMoment::PlanetCrystals;
  case Art::Face::PlanetFood:
    return SoundMoment::PlanetFood;
  case Art::Face::PlanetMinerals:
    return SoundMoment::PlanetMinerals;
  default:
    return std::nullopt;
  }
}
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

bool DiscoveryShow::update(double now, const std::function<bool(Art::Face)> &closeUp) {
  if (queue_.empty() || !startsAt_ || now < *startsAt_)
    return false;
  if (!started_) {
    // (`now` is the frame's start: the drawing isn't in it, but is by the
    // next frame's)
    if (!closeUpDrawn_) {
      closeUpDrawn_ = true;
      if (closeUp && closeUp(queue_.front().face))
        return false;
    }
    started_ = true;
    startsAt_ = now;
  }
  const Discovery::Moment m = Discovery::at(elapsed(now), beats());
  bool redrawMap = m.fade > 0;
  if (m.done) {
    shownBig_.push_back(queue_.front().hex);
    queue_.erase(queue_.begin());
    closeUpDrawn_ = started_ = released_ = false;
    waited_ = 0;
    if (queue_.empty()) {
      startsAt_.reset();
      redrawMap = true;
    } else {
      startsAt_ = now;
    }
  }
  return redrawMap;
}

void DiscoveryShow::startIfAboutTo(double now) {
  if (!aboutToStart())
    return;
  started_ = true;
  startsAt_ = now;
}

void DiscoveryShow::waitFor(double until) {
  if (!queue_.empty() && !started_ && (!startsAt_ || *startsAt_ < until))
    startsAt_ = until;
}

void DiscoveryShow::soundMarks(std::vector<SoundMark> &marks) const {
  if (queue_.empty() || !startsAt_ || !started_)
    return;
  const Discovery::Found &found = queue_.front();
  const Discovery::Beats &b = beats();
  const double at = *startsAt_, faceUp = at + b.up + b.turn;
  addMark(marks, {.at = at + b.liftsOff(), .moment = SoundMoment::CardFlip, .loudness = 0.8f});
  // (a planet's own sound with its picture, from when its face first shows:
  // Discovery::Moment::sinceFaceUp; else the ping, once it faces you)
  if (const std::optional<SoundMoment> planets = soundOf(found.face))
    addMarks(marks, {.at = faceUp - b.turn / 2, .moment = *planets});
  else
    addMark(
        marks,
        {.at = faceUp, .moment = SoundMoment::Find, .pitch = found.planet ? 1 : kRarerFindPitch});
  if (found.number > 0)
    addMark(marks, {.at = faceUp + kSettleTouches * b.chip,
                    .moment = SoundMoment::CardLand,
                    .loudness = 0.7f});
  // (once the token's down, as its ring of gold starts: sinceNumber)
  if (Flourish::ringsGold(found.number))
    addMarks(marks, {.at = faceUp + b.chip, .moment = SoundMoment::GoldRing});
  if (!found.choiceAfter || released_)
    addMark(marks, {.at = at + waited_ + b.toDown() + kSettleTouches * b.down,
                    .moment = SoundMoment::Seat,
                    .ending = true});
}

bool DiscoveryShow::started(double now) const {
  return !queue_.empty() && startsAt_ && now >= *startsAt_ && started_;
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

void DealtShow::soundMarks(std::vector<SoundMark> &marks) const {
  if (!shown_.since)
    return;
  for (std::size_t i = 0; i < cards_.size(); ++i)
    addMark(marks, {.at = *shown_.since + kSecondsThrow + kTurnAfter +
                          kTurnStagger * static_cast<double>(i),
                    .moment = SoundMoment::CardFlip});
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
