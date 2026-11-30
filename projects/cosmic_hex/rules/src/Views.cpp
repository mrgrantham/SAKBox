// Views.cpp - the game as each player may see it, the actions as each sees
// them, and the checksum of what's open to all (Views.hpp).
#include <CosmicHex/Views.hpp>

#include <algorithm>
#include <vector>

namespace CosmicHex {

namespace {

using Kind = Action::Kind;

// Every card in the list unknown, as many as there were
void hide(std::vector<int> &cards) { std::ranges::fill(cards, kUnknownCard); }

// 32 bits over a list of ints: each mixed in by FNV-1a's step, taken a
// whole value at a time rather than a byte (a few hundred values a state,
// for every player after every move), with the high bits folded down so a
// change anywhere in a value reaches every bit of what follows
class Checksum {
public:
  void add(int value) {
    hash_ = (hash_ ^ static_cast<std::uint32_t>(value)) * 16777619u;
    hash_ ^= hash_ >> 15;
  }
  void add(bool value) { add(value ? 1 : 0); }
  void add(Hex hex) {
    add(hex.q);
    add(hex.r);
  }
  template <typename List> void addAll(const List &values) {
    add(static_cast<int>(values.size()));
    for (const auto &value : values)
      add(value);
  }
  std::uint32_t value() const { return hash_; }

private:
  std::uint32_t hash_ = 2166136261u;
};

} // namespace

State viewFor(const State &state, int player) {
  State view = state;
  for (int p = 0; p < view.players; ++p) {
    if (p == player)
      continue;
    Player &other = view.player[static_cast<std::size_t>(p)];
    hide(other.contracts);
    other.boughtThisTurn.clear(); // (which kind of card they bought this turn)
  }
  hide(view.deck);
  if (view.turn != player)
    for (int &dealt : view.offered)
      if (dealt >= 0)
        dealt = kUnknownCard;
  return view;
}

Action redactFor(const State &before, const Action &action, int player) {
  return redactFor(before.turn, action, player);
}

Action redactFor(int turn, const Action &action, int player) {
  if (turn == player)
    return action; // (the cards dealt to them, and the one they keep, are theirs to see)
  Action seen = action;
  switch (action.kind) {
  case Kind::DealContracts:
    seen.a = kUnknownCard;
    seen.b = action.b < 0 ? action.b : kUnknownCard; // (-1: only one was left)
    break;
  case Kind::KeepContract:
    seen.a = kUnknownCard;
    break;
  default:
    break;
  }
  return seen;
}

std::uint32_t publicChecksum(const State &state) {
  Checksum sum;
  sum.add(state.players);
  sum.add(state.turn);
  sum.add(state.round);
  sum.add(static_cast<int>(state.phase));
  for (const Planet &planet : state.planets) {
    sum.add(planet.hex);
    sum.add(planet.flipped);
    sum.add(static_cast<int>(planet.kind));
    sum.add(planet.number);
    sum.add(planet.core);
    sum.add(planet.homeOf);
    sum.add(planet.formerHomeOf);
    sum.addAll(planet.docks);
    sum.addAll(planet.colony);
  }
  for (const ZoneSite &site : state.zone) {
    sum.add(site.hex);
    sum.add(site.flipped);
    sum.add(static_cast<int>(site.find));
  }
  for (const Ship &ship : state.ships) {
    sum.add(ship.owner);
    sum.add(ship.at);
    sum.add(ship.moved);
    sum.add(ship.corner.hex);
    sum.add(ship.corner.index);
  }
  for (const Station &station : state.stations) {
    sum.add(station.at.hex);
    sum.add(station.at.index);
    sum.add(station.owner);
    sum.add(station.colony);
  }
  sum.add(state.first);
  sum.add(state.setupStep);
  sum.add(state.startCardsLeft);
  sum.addAll(state.turning);
  sum.add(state.placingShip);
  for (int p = 0; p < state.players; ++p) {
    const Player &player = state.player[static_cast<std::size_t>(p)];
    sum.addAll(player.resources);
    sum.add(player.badges);
    sum.add(player.badgesEarned);
    sum.add(player.badgePoints);
    sum.add(player.findsKept);
    sum.add(static_cast<int>(player.contracts.size())); // (how many, not which)
    sum.addAll(player.revealed);
    sum.add(player.enforcersPlayed);
  }
  sum.addAll(state.kindsLeft);
  sum.add(state.moonsLeft);
  sum.addAll(state.numbersLeft);
  sum.addAll(state.findsLeft);
  sum.add(static_cast<int>(state.deck.size()));
  sum.add(state.blockade);
  sum.add(state.coreHolder);
  sum.add(state.embargoHolder);
  sum.add(state.dominionHolder);
  sum.add(state.cardPlayed);
  sum.add(state.winner);
  sum.addAll(state.winners);
  sum.add(state.finalRound);
  sum.add(state.lastRoll);
  sum.add(state.pendingPlanet);
  sum.add(state.pendingSite);
  sum.addAll(state.victims);
  sum.add(state.salvageLeft);
  sum.add(state.homeIncomeLeft);
  sum.add(static_cast<int>(std::ranges::count_if(state.offered, [](int id) { return id >= 0; })));
  sum.add(state.tradingDone);
  const TradeOffer &offer = state.offer;
  for (int value :
       {offer.give, offer.get, offer.to, offer.replier, offer.counterGive, offer.counterGet})
    sum.add(value);
  sum.add(static_cast<int>(state.offersMade.size()));
  for (const auto &made : state.offersMade)
    sum.addAll(made);
  return sum.value();
}

} // namespace CosmicHex
