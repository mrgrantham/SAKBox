// TopShowsHomePay.cpp - a home's pay on the home die (HomePayShow) and
// salvage's cards over its find (SalvageShow): TopShows.hpp
#include <CosmicHex/Handheld/TopShows.hpp>

#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>

#include <algorithm>
#include <cmath>

namespace CosmicHex::Handheld {

namespace Motion = ScratchPadd::Motion;

// --------------------------------------------------------------- Home pay

namespace {
constexpr float kWholeTurn = 2 * kPi;
// A part's progress at `seconds`: 0 before `from`, 1 after `from + length`
float partOf(double seconds, double from, float length) {
  return std::clamp(static_cast<float>((seconds - from) / length), 0.0f, 1.0f);
}
} // namespace

void HomePayShow::saw(const std::vector<TableGame::Played> &moves, const State &state, int you,
                      double now) {
  you_ = you;
  for (const TableGame::Played &move : moves) {
    if (move.action.kind == Action::Kind::RollHomeDie) {
      Pay pay{.player = move.player, .face = move.action.a, .seenAt = now, .paidUpAt = now};
      if (move.action.a >= 0 && move.action.a < kResources)
        pay.resource = static_cast<Resource>(move.action.a);
      if (pays_.empty()) {
        outAt_ = now;
        out_ = false;
      }
      pays_.push_back(pay);
    } else if (move.action.kind == Action::Kind::ChooseHome) {
      // (the star's choice, made: the latest of the player's still open)
      for (auto it = pays_.rbegin(); it != pays_.rend(); ++it)
        if (it->player == move.player && !it->resource) {
          it->resource = static_cast<Resource>(move.action.a);
          it->chosenAt = now;
          break;
        }
    }
  }
  if (pays_.empty())
    return;
  // Whether the home that paid last pays again: the dealer rolls its die
  // next (its die then waits out for it)
  Pay &last = pays_.back();
  const bool more = state.phase == Phase::HomeDieDraw && state.turn == last.player;
  if (last.moreAfter && !more)
    last.paidUpAt = now;
  last.moreAfter = more;
}

double HomePayShow::Timeline::cardLeaves(std::size_t i) const {
  // (read its whole hold, the first; a later one its shorter read)
  // (only asked of a card that has come: cardAt known)
  const double read = spins[i].cardAt.value_or(0.0) + beats->card + beats->turn +
                      (i == 0 ? beats->hold : beats->againHold);
  if (i + 1 < spins.size())
    if (const std::optional<double> next = spins[i + 1].cardAt)
      return std::min(read, *next);
  return read;
}

std::optional<double> HomePayShow::Timeline::leavesAt() const {
  if (spins.size() < pays || spins.empty() || !spins.back().cardAt)
    return std::nullopt;
  return cardLeaves(spins.size() - 1);
}

std::optional<double> HomePayShow::Timeline::endAt() const {
  if (!backAt)
    return std::nullopt;
  return *backAt + beats->home();
}

const HomePayShow::Beats &HomePayShow::beats() const {
  return !pays_.empty() && pays_.front().player != you_ ? kBots : kYours;
}

HomePayShow::Timeline HomePayShow::timeline() const {
  Timeline t{.beats = &beats(), .outAt = outAt_};
  const Beats &b = *t.beats;
  if (pays_.empty())
    return t;
  const int player = pays_.front().player;
  while (t.pays < pays_.size() && pays_[t.pays].player == player)
    ++t.pays;
  // The first spin once the die's out; each after it, quicker, as soon as
  // the card before has turned over (under its read: overlap), and none
  // before its roll came; its card once it's landed and its resource is
  // known
  std::optional<double> due = outAt_ + b.out();
  for (std::size_t i = 0; i < t.pays && due; ++i) {
    const Pay &pay = pays_[i];
    Spin spin{.at = std::max(*due, pay.seenAt), .length = i == 0 ? b.spin : b.again};
    const double landed = spin.at + spin.length;
    if (pay.resource)
      spin.cardAt = pay.chosenAt ? std::max(landed, *pay.chosenAt) : landed;
    t.spins.push_back(spin);
    due = spin.cardAt ? std::optional(*spin.cardAt + b.card + b.turn) : std::nullopt;
  }
  // Back as the last card leaves, once it's known no more come: another
  // home's pay queued, or the game said so
  const std::optional<double> leaves = t.leavesAt();
  if (!leaves)
    return t;
  const Pay &last = pays_[t.pays - 1];
  if (t.pays < pays_.size())
    t.backAt = std::max(*leaves, pays_[t.pays].seenAt);
  else if (!last.moreAfter)
    t.backAt = std::max(*leaves, last.paidUpAt);
  return t;
}

bool HomePayShow::waitingForGame(const Timeline &t, double now) const {
  // (the star landed, its choice to make)
  for (const Spin &spin : t.spins)
    if (!spin.cardAt)
      return now >= spin.at + spin.length;
  if (t.backAt || t.spins.empty() || t.spins.size() < t.pays)
    return false;
  // (the last card turned over and the game saying its home pays again:
  // the game let go for the next roll as the card is read, so its spin
  // comes as soon as it may)
  const Pay &last = pays_[t.pays - 1];
  const double turned = t.spins.back().cardAt.value_or(now) + t.beats->card + t.beats->turn;
  if (t.pays == pays_.size() && last.moreAfter && now >= turned)
    return true;
  // (the last card gone, the next roll to come)
  const std::optional<double> leaves = t.leavesAt();
  return leaves && now >= *leaves;
}

void HomePayShow::update(double now) {
  // The homes whose dice are back and settled, done with (the next home's
  // die out once the last is back)
  for (Timeline t = timeline(); !pays_.empty(); t = timeline()) {
    const std::optional<double> end = t.endAt();
    if (!end || now < *end)
      break;
    pays_.erase(pays_.begin(), pays_.begin() + static_cast<std::ptrdiff_t>(t.pays));
    out_ = false;
    // (from now, not from the last one's end: on a clock B jumped past
    // that end, the next home's die was out long ago, never seen)
    if (!pays_.empty())
      outAt_ = now;
  }
  out_ = out_ || moving(now);
}

void HomePayShow::waitFor(double until) {
  if (!pays_.empty() && !out_ && outAt_ < until)
    outAt_ = until;
}

bool HomePayShow::goingBack(double now) const {
  const Timeline t = timeline();
  return t.backAt && now >= *t.backAt;
}

bool HomePayShow::moving(double now) const {
  if (pays_.empty() || now < outAt_)
    return false;
  const std::optional<double> end = timeline().endAt();
  return !end || now < *end;
}

std::optional<int> HomePayShow::dieOutOf(double now) const {
  const auto die = this->die(now);
  return die && die->out ? std::optional(pays_.front().player) : std::nullopt;
}

float HomePayShow::spinEnd(float from, int face) {
  // (the side's turn, a whole turn at a time below where it's from, till
  // it's at least a whole turn on)
  float to = homeDieTurn(face);
  while (to > from - kWholeTurn)
    to -= kWholeTurn;
  while (to < from - 2 * kWholeTurn)
    to += kWholeTurn;
  return to;
}

float HomePayShow::spinAt(float from, int face, float seconds, float length) {
  using Motion::Curve;
  const float to = spinEnd(from, face);
  const float t = seconds / length;
  const float windUpEnds = std::min(kSecondsWindBack / length, 0.5f), landsAt = 1 - kSettleShare;
  // Anticipation: back a little first, slowly, and held a moment
  const float wound = from + kWindTurn;
  if (t <= 0)
    return from;
  if (t < windUpEnds)
    return from + kWindTurn * Motion::along(Curve::EaseInOut, t / windUpEnds);
  // Off fast, slowing to the side (slow in) and carried past it a little
  const float past = to - kOvershoot;
  if (t < landsAt)
    return wound + (past - wound) *
                       Motion::along(Curve::EaseOut, (t - windUpEnds) / (landsAt - windUpEnds));
  // Follow-through: back to it, settling
  if (t < 1)
    return past + kOvershoot * Motion::along(Curve::EaseInOut, (t - landsAt) / (1 - landsAt));
  return to;
}

float HomePayShow::turnAt(const Timeline &t, double now) const {
  float turn = 0;
  for (std::size_t i = 0; i < t.spins.size() && now >= t.spins[i].at; ++i)
    turn = spinAt(turn, pays_[i].face, static_cast<float>(now - t.spins[i].at), t.spins[i].length);
  return turn;
}

std::optional<HomePayShow::Die> HomePayShow::die(double now) const {
  if (!moving(now))
    return std::nullopt;
  using Motion::Curve;
  const Timeline t = timeline();
  const Beats &b = *t.beats;
  Die die{.turn = turnAt(t, now), .out = true};
  // (space rippling where it leaves, from the wind-up into the lift)
  if (now < t.outAt + b.ripple)
    die.ripple = partOf(now, t.outAt, b.ripple);
  const double lifting = t.outAt + b.windUp;
  if (now < lifting) {
    // Anticipation: down into the board first, slow in and out, held a
    // moment at the bottom before it leaps (a crouch)
    die.sink = kDip * Motion::along(Curve::EaseInOut, partOf(now, t.outAt, b.windUp));
    return die;
  }
  if (!t.backAt || now < *t.backAt) {
    // Up out of its place and along its arc to face you, slow out and slow
    // in (Gentle); the dip taken back up as it rises
    die.lifted = Motion::along(Curve::Gentle, partOf(now, lifting, b.lift));
    die.sink = kDip * (1 - std::min(1.0f, die.lifted / kHomeDieRisen));
    return die;
  }
  // Back: along the arc to over its place, turning face up, its spin
  // unwound to the nearest whole turn (its tile lies as it did); slow out
  // and in
  const double dropping = *t.backAt + b.back, touches = dropping + b.drop;
  if (now < dropping) {
    const float back = Motion::along(Curve::Gentle, partOf(now, *t.backAt, b.back));
    const float home = std::round(die.turn / kWholeTurn) * kWholeTurn;
    die.lifted = 1 - (1 - kHomeDieRisen) * back;
    die.turn += (home - die.turn) * back;
    return die;
  }
  die.turn = std::round(die.turn / kWholeTurn) * kWholeTurn;
  if (now < touches) {
    // Dropping into its place, faster and faster (timing: a heavy thing falls)
    die.lifted = kHomeDieRisen * (1 - Motion::along(Curve::EaseIn, partOf(now, dropping, b.drop)));
    return die;
  }
  // Follow-through: a sink a hair past its place and back (a thud, not a
  // bounce: it's heavy), and space rippling where it seats
  const float seated = partOf(now, touches, b.seat);
  die.sink = kSeatSink * std::sin(kPi * seated);
  die.out = seated < 1;
  if (now < touches + b.ripple)
    die.ripple = partOf(now, touches, b.ripple);
  return die;
}

std::vector<HomePayShow::Card> HomePayShow::cards(double now) const {
  const Timeline t = timeline();
  const Beats &b = *t.beats;
  std::vector<Card> shown;
  for (std::size_t i = 0; i < t.spins.size(); ++i) {
    const std::optional<double> at = t.spins[i].cardAt;
    const std::optional<Resource> resource = pays_[i].resource; // (known: it has a card)
    if (!at || !resource)
      continue;
    const double leaves = t.cardLeaves(i), over = *at + b.card + b.turn;
    if (now < *at || now >= leaves + b.away)
      continue;
    shown.push_back(
        {.order = static_cast<int>(i),
         .resource = *resource,
         .grown = partOf(now, *at, b.card),
         .turned = Motion::along(Motion::Curve::EaseInOut, partOf(now, *at + b.card, b.turn)),
         .away = partOf(now, leaves, b.away),
         .words = partOf(now, over, kSecondsWordsIn)});
  }
  return shown;
}

std::optional<HomePayShow::Card> HomePayShow::card(double now) const {
  const std::vector<Card> shown = cards(now);
  return shown.empty() ? std::nullopt : std::optional(shown.back());
}

bool HomePayShow::waitingForChoice(double now) const {
  const Timeline t = timeline();
  for (const Spin &spin : t.spins)
    if (!spin.cardAt)
      return now >= spin.at + spin.length;
  return false;
}

void HomePayShow::soundMarks(std::vector<SoundMark> &marks) const {
  if (pays_.empty())
    return;
  const Timeline t = timeline();
  const Beats &b = *t.beats;
  for (const Spin &spin : t.spins) {
    // (off once wound back, and landing past its side: its follow-through)
    addMark(marks, {.at = spin.at + std::min(kSecondsWindBack, spin.length / 2),
                    .moment = SoundMoment::DieSpin});
    addMark(marks,
            {.at = spin.at + spin.length * (1 - kSettleShare), .moment = SoundMoment::DieSettle});
    if (spin.cardAt)
      addMark(marks, {.at = *spin.cardAt + b.card, .moment = SoundMoment::CardFlip});
  }
  if (t.backAt)
    addMark(marks,
            {.at = *t.backAt + b.back + b.drop, .moment = SoundMoment::Seat, .ending = true});
}

// (a pay with no resource yet is a star's; the game waits for its choice,
// so it's the last queued, and its home's die shows once those before it
// are done)
bool HomePayShow::choiceStillToShow(double now) const {
  const bool starToChoose =
      std::ranges::any_of(pays_, [](const Pay &pay) { return !pay.resource.has_value(); });
  return starToChoose && !waitingForChoice(now);
}

// ---------------------------------------------------------------- Salvage

void SalvageShow::start(int player, int howMany, int you) {
  player_ = player;
  howMany_ = std::max(1, howMany);
  you_ = you;
  picks_.clear();
  begunAt_.reset();
}

void SalvageShow::saw(const std::vector<TableGame::Played> &moves, const State &state, int you,
                      double now) {
  // (a salvage takes the picks still to come: every one, seen from its start;
  // fewer found part way through, by an app opened between two, or as another's
  // cards have only just landed. Those before are never seen, and it's over
  // without them: nothing else has the stage till it is)
  const auto leftTo = [&](int player) {
    return state.phase == Phase::Salvage && state.turn == player ? state.salvageLeft : 0;
  };
  for (std::size_t i = 0; i < moves.size(); ++i) {
    const TableGame::Played &move = moves[i];
    if (move.action.kind != Action::Kind::TakeSalvage)
      continue;
    if (!on()) {
      const auto toCome = std::ranges::count_if(
          moves.begin() + static_cast<std::ptrdiff_t>(i), moves.end(),
          [&](const TableGame::Played &later) {
            return later.action.kind == Action::Kind::TakeSalvage && later.player == move.player;
          });
      start(
          move.player,
          std::min(static_cast<int>(toCome) + leftTo(move.player), state.settings.salvageResources),
          you);
    }
    if (move.player != player_)
      continue;
    const auto resource = static_cast<Resource>(move.action.a);
    // (the first pick not taken yet: yours, as picked, unless it differs;
    // else a new one)
    const auto open = std::ranges::find_if(picks_, [](const Pick &p) { return !p.takenAt; });
    if (open != picks_.end()) {
      if (open->resource != resource)
        *open = Pick{.resource = resource, .at = now};
      open->takenAt = now;
    } else if (static_cast<int>(picks_.size()) < howMany_) {
      picks_.push_back({.resource = resource, .at = now, .takenAt = now});
    }
  }
  if (state.phase == Phase::Salvage && !on())
    start(state.turn, leftTo(state.turn), you);
}

void SalvageShow::begin(double now) {
  if (on() && !begunAt_)
    begunAt_ = now;
}

void SalvageShow::choosing(const std::vector<Resource> &picked, double now) {
  if (!on() || player_ != you_ ||
      std::ranges::any_of(picks_, [](const Pick &p) { return p.takenAt.has_value(); }))
    return;
  // (those still picked as they were stay; from the first changed on, afresh)
  std::size_t same = 0;
  while (same < picks_.size() && same < picked.size() && picks_[same].resource == picked[same])
    ++same;
  picks_.erase(picks_.begin() + static_cast<std::ptrdiff_t>(same), picks_.end());
  for (std::size_t i = same; i < picked.size() && static_cast<int>(i) < howMany_; ++i)
    picks_.push_back({.resource = picked[i], .at = now});
}

double SalvageShow::inAt(std::size_t pick) const {
  return std::max(picks_[pick].at, begunAt_.value_or(picks_[pick].at));
}

std::optional<double> SalvageShow::awayAt() const {
  if (!begunAt_ || static_cast<int>(picks_.size()) < howMany_)
    return std::nullopt;
  double away = 0;
  for (std::size_t i = 0; i < picks_.size(); ++i) {
    const std::optional<double> taken = picks_[i].takenAt;
    if (!taken)
      return std::nullopt;
    away = std::max({away, *taken, inAt(i) + paced(kSecondsIn + kSecondsTurnOver + kSecondsRead)});
  }
  return away;
}

std::optional<double> SalvageShow::endAt() const {
  const std::optional<double> away = awayAt();
  if (!away)
    return std::nullopt;
  return *away + paced(kStagger * static_cast<float>(howMany_ - 1) + kSecondsAway);
}

bool SalvageShow::waitingForChoice(double now) const {
  return on() && begunAt_ && now >= *begunAt_ && picks_.empty();
}

std::vector<SalvageShow::Card> SalvageShow::cards(double now) const {
  std::vector<Card> shown;
  if (!begunAt_)
    return shown;
  const std::optional<double> away = awayAt();
  for (std::size_t i = 0; i < picks_.size(); ++i) {
    const double in = inAt(i);
    const float gone = away ? partOf(now, *away + paced(kStagger * static_cast<float>(i)),
                                     static_cast<float>(paced(kSecondsAway)))
                            : 0.0f;
    if (now < in || gone >= 1)
      continue;
    const double turning = in + paced(kSecondsIn), over = turning + paced(kSecondsTurnOver);
    shown.push_back(
        {.slot = static_cast<int>(i),
         .resource = picks_[i].resource,
         .in = partOf(now, in, static_cast<float>(paced(kSecondsIn))),
         .turned = Motion::along(Motion::Curve::EaseInOut,
                                 partOf(now, turning, static_cast<float>(paced(kSecondsTurnOver)))),
         .words = partOf(now, over, static_cast<float>(paced(kSecondsWordsIn))),
         .away = gone});
  }
  return shown;
}

float SalvageShow::dim(double now) const {
  if (!begunAt_ || picks_.empty())
    return 0;
  double first = inAt(0);
  for (std::size_t i = 1; i < picks_.size(); ++i)
    first = std::min(first, inAt(i));
  const float in = partOf(now, first, static_cast<float>(paced(kSecondsIn)));
  const std::optional<double> away = awayAt();
  const float gone = away ? partOf(now, *away + paced(kStagger * static_cast<float>(howMany_ - 1)),
                                   static_cast<float>(paced(kSecondsAway)))
                          : 0.0f;
  return kWordsDim * in * (1 - gone);
}

bool SalvageShow::moving(double now) const {
  if (!begunAt_ || picks_.empty())
    return false;
  for (std::size_t i = 0; i < picks_.size(); ++i)
    if (now < inAt(i) + paced(kSecondsIn + kSecondsTurnOver + kSecondsWordsIn))
      return true;
  const std::optional<double> end = endAt();
  return end && now < *end;
}

bool SalvageShow::holding() const { return on() && awayAt().has_value(); }

void SalvageShow::update(double now) {
  if (const std::optional<double> end = endAt(); end && now >= *end) {
    player_ = -1; // (landed: over)
    picks_.clear();
    begunAt_.reset();
  }
}

} // namespace CosmicHex::Handheld
