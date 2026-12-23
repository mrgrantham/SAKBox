// TopShows.cpp - the smaller shows over the board (TopShows.hpp): a view
// sliding down (PanelShow), Show resources' cards (CardsShow), a picked
// resource (PickShow), the cards you gained (HandShow), the corner pointer
// and Fading. The bigger shows are each in a file of their own:
// TopShowsDiscovery.cpp, TopShowsFirstRoll.cpp, TopShowsHomePay.cpp and
// TopShowsRollPay.cpp
#include <CosmicHex/Handheld/TopShows.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

namespace Motion = ScratchPadd::Motion;

// ------------------------------------------------------------------ Panel

void PanelShow::open(int which, double now) {
  which_ = which;
  opened_.start(now);
  closing_.stop();
}

void PanelShow::choose(int which, double now, int direction) {
  if (which == which_)
    return;
  // (in place: the carousel turns; still coming down, it's a cut)
  last_ = inPlace(now) ? which_ : -1;
  which_ = which;
  direction_ = direction < 0 ? -1 : 1;
  switched_.start(now);
}

std::vector<PanelShow::Drawn> PanelShow::drawn(double now) const {
  if (last_ < 0 || !switched_.on() || closing_.on())
    return {{which_, down(now)}};
  const float t = static_cast<float>(switched_.seconds(now)) / kSecondsSwitch;
  if (t >= 1)
    return {{which_, down(now)}};
  // (both together, side by side: the last out one way, the next in from
  // the other, eased at both ends)
  const float moved = Motion::along(Motion::Curve::Gentle, t);
  const auto way = static_cast<float>(direction_);
  return {{last_, 1, -way * moved}, {which_, 1, way * (1 - moved)}};
}

void PanelShow::close(double now) {
  if (opened_.on() && !closing_.on())
    closing_.start(now);
}

bool PanelShow::showing(double now) const {
  if (!opened_.on())
    return false;
  return !closing_.on() || closing_.seconds(now) < seconds_;
}

bool PanelShow::inPlace(double now) const {
  return opened_.on() && !closing_.on() && opened_.seconds(now) >= seconds_;
}

float PanelShow::down(double now) const {
  if (!opened_.on())
    return 0;
  const Motion::Showing &from = closing_.on() ? closing_ : opened_;
  // (Gentle: its movement spread evenly over the middle. On a DS the board
  // under it holds the frame rate near 20 a second while it moves, so a
  // curve that moves most of the way early, as Settle does, shows as a few
  // big jumps)
  const float t = std::min(1.0f, static_cast<float>(from.seconds(now)) / seconds_);
  const float moved = Motion::along(Motion::Curve::Gentle, t);
  return closing_.on() ? 1 - moved : moved;
}

// ------------------------------------------------------------------ Cards

void CardsShow::open(double now) {
  opened_.start(now);
  closing_.stop();
}

void CardsShow::close(double now) {
  if (opened_.on() && !closing_.on())
    closing_.start(now);
}

bool CardsShow::showing(double now) const {
  if (!opened_.on())
    return false;
  return !closing_.on() ||
         closing_.seconds(now) < kSecondsCard + kStagger * static_cast<float>(kMostCards);
}

float CardsShow::arrived(int order, double now) const {
  const Motion::Showing &from = closing_.on() ? closing_ : opened_;
  const float since = static_cast<float>(from.seconds(now)) - kStagger * static_cast<float>(order);
  const float moved = Motion::along(Motion::Curve::EaseInOut, since / kSecondsCard);
  return closing_.on() ? 1 - moved : moved;
}

// ---------------------------------------------------------------- Picking

void PickShow::show(std::optional<Resource> resource, double now) {
  if (resource == shown_)
    return;
  if (!resource) { // (the choice made, or gone)
    shown_.reset();
    leaving_.reset();
    return;
  }
  // (the first: in from below the middle; then from the side moved to)
  direction_ = shown_ && static_cast<int>(*resource) < static_cast<int>(*shown_) ? -1 : 1;
  leaving_ = shown_;
  shown_ = resource;
  since_ = now;
}

std::optional<PickShow::Moment> PickShow::at(double now) const {
  if (!shown_)
    return std::nullopt;
  const float t = std::clamp(static_cast<float>(now - since_) / kSecondsSlide, 0.0f, 1.0f);
  const auto words =
      std::clamp(static_cast<float>(now - since_ - kSecondsSlide) / kSecondsWordsIn, 0.0f, 1.0f);
  return Moment{*shown_, t < 1 ? leaving_ : std::nullopt, Motion::along(Motion::Curve::EaseOut, t),
                words, direction_};
}

// (until its name has faded in: the screen's drawn again till then)
bool PickShow::moving(double now) const {
  return shown_ && now - since_ < kSecondsSlide + kSecondsWordsIn;
}

// ------------------------------------------------------------- Cards gained

void HandShow::gained(const Resources &added) {
  for (std::size_t r = 0; r < queued_.size(); ++r)
    queued_[r] += added[r];
}

bool HandShow::queued() const {
  return std::any_of(queued_.begin(), queued_.end(), [](int n) { return n > 0; });
}

void HandShow::start(double now) {
  if (!queued() || showing(now))
    return;
  added_ = queued_;
  queued_ = {};
  startedAt_ = now;
}

float HandShow::seconds() const {
  int cards = 0;
  for (const int n : added_)
    cards += n;
  return 2 * kSecondsPiles + kStagger * static_cast<float>(std::max(0, cards - 1)) + kSecondsCard +
         kSecondsHold;
}

bool HandShow::showing(double now) const {
  return startedAt_ && now >= *startedAt_ && now - *startedAt_ < seconds();
}

float HandShow::piles(double now) const {
  if (!startedAt_ || !showing(now))
    return 0;
  const auto t = static_cast<float>(now - *startedAt_);
  if (t < kSecondsPiles)
    return Motion::along(Motion::Curve::EaseOut, t / kSecondsPiles);
  const float leaving = (t - (seconds() - kSecondsPiles)) / kSecondsPiles;
  return leaving > 0 ? 1 - Motion::along(Motion::Curve::EaseIn, leaving) : 1;
}

float HandShow::sinceCard(Resource r, int index, double now) const {
  if (!startedAt_)
    return 0;
  // (the gained cards in order: all of one resource, then the next)
  int order = 0;
  for (int q = 0; q < static_cast<int>(r); ++q)
    order += added_[static_cast<std::size_t>(q)];
  order += index;
  return static_cast<float>(now - *startedAt_) - kSecondsPiles -
         kStagger * static_cast<float>(order);
}

float HandShow::card(Resource r, int index, double now) const {
  if (!startedAt_ || index < 0)
    return 1;
  return Motion::along(Motion::Curve::Settle,
                       std::clamp(sinceCard(r, index, now) / kSecondsCard, 0.0f, 1.0f));
}

float HandShow::turned(Resource r, int index, double now) const {
  if (!startedAt_ || index < 0)
    return 1;
  // (landing face up: turned over through the last of its drop)
  const float turning = sinceCard(r, index, now) - (kSecondsCard - kSecondsTurnOver);
  return Motion::along(Motion::Curve::EaseInOut,
                       std::clamp(turning / kSecondsTurnOver, 0.0f, 1.0f));
}

// ------------------------------------------------------------ Corner pointer

float CornerPointer::shownAt(double now) const {
  const float t = std::clamp(static_cast<float>(now - fadedAt_) / kSecondsFade, 0.0f, 1.0f);
  const float target = on_ ? 1.0f : 0.0f;
  return fadeFrom_ + (target - fadeFrom_) * Motion::along(Motion::Curve::Gentle, t);
}

void CornerPointer::aim(std::optional<Corner> corner, double now) {
  // (fading in or away: from wherever the last fade had got to)
  if (corner.has_value() != on_) {
    fadeFrom_ = shownAt(now);
    fadedAt_ = now;
    on_ = corner.has_value();
  }
  if (!corner)
    return;
  if (!to_ || shownAt(now) == 0) { // (appearing: at its corner, no glide)
    from_ = to_ = corner;
    glidedAt_ = now - kSecondsGlide;
    return;
  }
  if (*corner != *to_) {
    // (from where it is now: the glide's end, close enough mid-glide)
    from_ = to_;
    to_ = corner;
    glidedAt_ = now;
  }
}

void CornerPointer::tap(double now) {
  // (once it's arrived: a tap mid-glide waits for the glide's end)
  tapAt_ = std::max(now, glidedAt_ + kSecondsGlide);
}

std::optional<CornerPointer::Look> CornerPointer::at(double now) const {
  const float shown = shownAt(now);
  if (!from_ || !to_ || shown <= 0) // (both set together, by aim)
    return std::nullopt;
  const float t = std::clamp(static_cast<float>(now - glidedAt_) / kSecondsGlide, 0.0f, 1.0f);
  Look look{*from_, *to_, Motion::along(Motion::Curve::EaseOut, t), shown};
  if (tapAt_ && now >= *tapAt_) {
    // A small lift, a quick drop to the touch, then back up settling
    const auto since = static_cast<float>(now - *tapAt_);
    const float dropFrom = kSecondsLift, touches = kSecondsLift + kSecondsDrop,
                settled = touches + kSecondsSettle;
    if (since < dropFrom)
      look.dip = -kLift * Motion::along(Motion::Curve::EaseOut, since / kSecondsLift);
    else if (since < touches)
      look.dip = -kLift + ((1 + kLift) *
                           Motion::along(Motion::Curve::EaseIn, (since - dropFrom) / kSecondsDrop));
    else if (since < settled)
      look.dip = 1 - Motion::along(Motion::Curve::Settle, (since - touches) / kSecondsSettle);
    // (the dust from the moment it touches, as long as a building's)
    const auto touched = static_cast<float>(now - *tapAt_) - kSecondsLift - kSecondsDrop;
    if (touched >= 0 && touched < kSecondsDust)
      look.dust = touched / kSecondsDust;
  }
  return look;
}

bool CornerPointer::moving(double now) const {
  const bool tapping = tapAt_ && now - *tapAt_ < kSecondsLift + kSecondsDrop +
                                                     std::max(kSecondsSettle, kSecondsDust);
  return now - fadedAt_ < kSecondsFade || now - glidedAt_ < kSecondsGlide || tapping;
}

// ----------------------------------------------------------------- Fading

void Fading::want(bool wanted, double now) {
  if (wanted == wanted_)
    return;
  from_ = linear(now);
  wanted_ = wanted;
  turnedAt_ = now;
}

float Fading::linear(double now) const {
  const auto moved = static_cast<float>(std::max(0.0, now - turnedAt_) / seconds_);
  return wanted_ ? std::min(1.0f, from_ + moved) : std::max(0.0f, from_ - moved);
}

float Fading::shown(double now) const {
  return Motion::along(Motion::Curve::EaseInOut, linear(now));
}

bool Fading::moving(double now) const {
  const float at = linear(now);
  return wanted_ ? at < 1 : at > 0;
}

} // namespace CosmicHex::Handheld
