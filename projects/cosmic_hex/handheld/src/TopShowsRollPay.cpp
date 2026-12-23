// TopShowsRollPay.cpp - what a roll pays and other cards changing hands
// (RollPayShow), and an action card played (CardPlayShow): TopShows.hpp
#include <CosmicHex/Handheld/TopShows.hpp>

#include <CosmicHex/Handheld/CardsHeld.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

namespace Motion = ScratchPadd::Motion;

// --------------------------------------------------------------- Roll pay

void RollPayShow::saw(const std::vector<TableGame::Played> &moves, const State &before,
                      double now) {
  const std::size_t had = cards_.size();
  // (who's to be stolen from: as the game had it, then as the blockade
  // names them; the thief is the player whose turn it is)
  if (!moves.empty()) {
    victims_ = before.victims;
    offer_ = before.offer;
  }
  // (the starting hand's cards dealt before these moves: the next goes to
  // the next player round the table, as the rules deal them)
  int startCardsDealt = before.settings.startCards * before.players - before.startCardsLeft;
  for (const TableGame::Played &move : moves) {
    switch (move.action.kind) {
    // The starting hand: from the bank (the ROUND hexagon, the user's),
    // face down to everyone but its player, as at a table
    case Action::Kind::DealStartCard: {
      const int to = (before.first + startCardsDealt++) % std::max(1, before.players);
      cards_.push_back({.planet = -1,
                        .player = to,
                        .resource = static_cast<Resource>(move.action.a),
                        .from = kBank,
                        .secret = true});
      break;
    }
    case Action::Kind::OfferTrade:
      offer_ = {.give = move.action.a, .get = move.action.b, .to = move.action.c};
      counterer_ = -1;
      break;
    case Action::Kind::CounterTrade:
      offer_.counterGive = move.action.a;
      offer_.counterGet = move.action.b;
      counterer_ = move.player;
      break;
    case Action::Kind::DeclineTrade:
      offer_.counterGive = offer_.counterGet = 0;
      break;
    case Action::Kind::AcceptTrade:
      // (the offerer taking a counter, or the one asked taking the offer)
      if (offer_.counterGive != 0 && counterer_ >= 0) {
        cross(before.turn, counterer_, offer_.counterGet);
        cross(counterer_, before.turn, offer_.counterGive);
      } else {
        cross(before.turn, move.player, offer_.give);
        cross(move.player, before.turn, offer_.get);
      }
      offer_ = {};
      break;
    // Resources spent: to the bank (behind the ROUND hexagon, the user's)
    case Action::Kind::BuildShip:
      cross(before.turn, kBank, bundleOf(before.settings.shipCost));
      break;
    case Action::Kind::Settle:
      cross(before.turn, kBank, bundleOf(before.settings.stationCost));
      break;
    case Action::Kind::BuildColony:
      cross(before.turn, kBank, bundleOf(before.settings.colonyCost));
      break;
    case Action::Kind::BuyContract:
      cross(before.turn, kBank, bundleOf(before.settings.contractCost));
      break;
    case Action::Kind::Trade: { // (with the bank)
      Resources give{};
      give[static_cast<std::size_t>(move.action.a)] = tradeRateOf(before, before.turn);
      cross(before.turn, kBank, bundleOf(give));
      Resources get{};
      get[static_cast<std::size_t>(move.action.b)] = 1;
      cross(kBank, before.turn, bundleOf(get));
      break;
    }
    default:
      break;
    }
    if (move.action.kind == Action::Kind::MoveBlockade && move.action.b >= 0)
      victims_ = {move.action.b};
    if (move.action.kind == Action::Kind::Steal && !victims_.empty() && move.action.a >= 0 &&
        move.action.a < kResources) {
      cards_.push_back(
          {-1, before.turn, static_cast<Resource>(move.action.a), victims_.front(), true});
      victims_.erase(victims_.begin());
    }
    if (move.action.kind != Action::Kind::Roll)
      continue;
    const int roll = move.action.a + move.action.b;
    if (roll == 7)
      continue; // (the blockade's, not a pay)
    for (const Payout &pay : payouts(before, roll))
      for (int n = 0; n < pay.count; ++n)
        cards_.push_back({pay.planet, pay.player, pay.resource});
  }
  // (joining a flight under way: from now, each after the last, so none
  // is first seen part way along)
  if (started_)
    for (std::size_t i = had; i < cards_.size(); ++i)
      cards_[i].at = std::max(now, i == 0 ? now : cards_[i - 1].at + kStagger);
}

void RollPayShow::cross(int from, int to, int bundle) {
  const Resources cards = resourcesOf(bundle);
  for (int r = 0; r < kResources; ++r)
    for (int n = 0; n < cards[static_cast<std::size_t>(r)]; ++n)
      cards_.push_back({-1, to, static_cast<Resource>(r), from});
}

double RollPayShow::seconds() const {
  if (cards_.empty())
    return 0;
  if (started_)
    return endsAt() - startAt_;
  return kStagger * static_cast<double>(cards_.size() - 1) + kSecondsPop + kSecondsFly;
}

double RollPayShow::endsAt() const {
  return cards_.empty() ? startAt_ : cards_.back().at + kSecondsPop + kSecondsFly;
}

void RollPayShow::start(double now) {
  if (!waiting())
    return;
  startAt_ = now;
  started_ = true;
  for (std::size_t i = 0; i < cards_.size(); ++i)
    cards_[i].at = now + kStagger * static_cast<double>(i);
}

std::optional<RollPayShow::Moment> RollPayShow::at(std::size_t i, double now) const {
  if (i >= cards_.size() || !started_)
    return std::nullopt;
  const auto t = static_cast<float>(now - cards_[i].at);
  if (t < 0 || t >= kSecondsPop + kSecondsFly)
    return std::nullopt;
  const float flown = std::clamp((t - kSecondsPop) / kSecondsFly, 0.0f, 1.0f);
  return Moment{Motion::along(Motion::Curve::Settle, std::min(1.0f, t / kSecondsPop)),
                Motion::along(Motion::Curve::Gentle, flown),
                Motion::along(Motion::Curve::EaseInOut, std::min(1.0f, 2 * flown))};
}

std::vector<SoundMark> RollPayShow::soundMarks(int you) const {
  std::vector<SoundMark> marks;
  if (!started_)
    return marks;
  for (const Card &card : cards_) {
    if (card.secret && card.from == you && you >= 0)
      addMark(marks, {.at = card.at, .moment = SoundMoment::Steal});
    addMark(marks, {.at = card.at + kSecondsPop, .moment = SoundMoment::CardFlip});
  }
  // (each landing where it flew, the last its show's end)
  for (std::size_t i = 0; i < cards_.size(); ++i)
    addMark(marks, {.at = cards_[i].at + kSecondsPop + kSecondsFly,
                    .moment = SoundMoment::CardLand,
                    .ending = i + 1 == cards_.size()});
  return marks;
}

bool RollPayShow::moving(double now) const {
  return started_ && !cards_.empty() && now >= startAt_ && now < endsAt() - kSlack;
}

RollPayShow::Step RollPayShow::update(double now) {
  Step step;
  if (!started_ || cards_.empty() || now < startAt_)
    return step;
  if (!held_) {
    held_ = true;
    step.hold = true;
  }
  if (now < endsAt() - kSlack)
    return step;
  cards_.clear();
  held_ = started_ = false;
  step.letGo = true;
  return step;
}

// --------------------------------------------------------------- Card play

void CardPlayShow::saw(const std::vector<TableGame::Played> &moves, double now) {
  for (const TableGame::Played &move : moves) {
    std::optional<Art::Card> card;
    switch (move.action.kind) {
    case Action::Kind::PlayEnforcer:
      card = Art::Card::Enforcer;
      break;
    case Action::Kind::PlayCartel:
      card = Art::Card::InterstellarCartel;
      break;
    case Action::Kind::PlayShipyard:
      card = Art::Card::ShipyardSurplus;
      break;
    case Action::Kind::PlaySupplyDrop:
      card = Art::Card::SupplyDrop;
      break;
    case Action::Kind::RevealContract:
      card = cardOf(move.action.a);
      break;
    default:
      break;
    }
    if (!card)
      continue;
    queue_.push_back({move.player, *card});
    if (!startedAt_)
      startedAt_ = now;
  }
}

void CardPlayShow::waitFor(double until) {
  if (!queue_.empty() && startedAt_ && !shown_ && *startedAt_ < until)
    startedAt_ = until;
}

std::optional<CardPlayShow::Moment> CardPlayShow::at(double now) const {
  if (queue_.empty() || !startedAt_ || now < *startedAt_)
    return std::nullopt;
  const auto s = static_cast<float>(now - *startedAt_);
  if (s >= kSeconds)
    return std::nullopt;
  const auto part = [s](float from, float length) {
    return std::clamp((s - from) / length, 0.0f, 1.0f);
  };
  return Moment{
      .up = Motion::along(Motion::Curve::Settle, part(0, kSecondsUp)),
      .turned = Motion::along(Motion::Curve::EaseInOut, part(kSecondsUp * 0.3f, kSecondsUp)),
      .away =
          Motion::along(Motion::Curve::Anticipate, part(kSecondsUp + kSecondsHold, kSecondsAway)),
      .words = part(kSecondsUp * 1.3f, kSecondsWordsIn)};
}

std::vector<SoundMark> CardPlayShow::soundMarks() const {
  if (queue_.empty() || !startedAt_)
    return {};
  return {{.at = *startedAt_ + kSecondsUp * 0.3f, .moment = SoundMoment::CardFlip}};
}

CardPlayShow::Step CardPlayShow::update(double now) {
  Step step;
  if (queue_.empty() || !startedAt_ || now < *startedAt_)
    return step;
  shown_ = true;
  if (!held_) {
    held_ = true;
    step.hold = true;
  }
  if (now - *startedAt_ < kSeconds)
    return step;
  queue_.erase(queue_.begin());
  shown_ = false;
  if (!queue_.empty()) {
    startedAt_ = now;
    return step;
  }
  startedAt_.reset();
  held_ = false;
  step.letGo = true;
  return step;
}

} // namespace CosmicHex::Handheld
