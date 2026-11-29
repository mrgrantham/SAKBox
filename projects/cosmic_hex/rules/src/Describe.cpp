#include <CosmicHex/Describe.hpp>

#include <string>

namespace CosmicHex {

std::string Cast::nameOf(int player, bool opening) const {
  if (player >= 0 && player == you)
    return opening ? "You" : "you";
  if (player >= 0 && player < kMaxPlayers && !names[static_cast<std::size_t>(player)].empty())
    return names[static_cast<std::size_t>(player)];
  return "Player " + std::to_string(player + 1);
}

std::string Cast::ownerOf(int player, bool opening) const {
  if (player >= 0 && player == you)
    return opening ? "Your" : "your";
  return nameOf(player) + "'s";
}

std::string whoActs(const State &before, const Cast &cast) {
  const int who = Game::currentPlayer(before);
  return who < 0 ? std::string("The dealer") : cast.nameOf(who);
}

std::string describe(const State &before, const Action &action, const Cast &cast) {
  using Kind = Action::Kind;
  const auto resource = [](int r) {
    return r >= 0 && r < kResources ? std::string(kResourceShown[static_cast<std::size_t>(r)])
                                    : std::string("?");
  };
  const int actor = Game::currentPlayer(before);
  const std::string who = whoActs(before, cast);
  // The actor and their verb, agreeing: "Lyra builds", "You build"
  const bool second = actor >= 0 && actor == cast.you;
  const auto acts = [&](std::string_view third, std::string_view secondPerson) {
    return who + " " + std::string(second ? secondPerson : third);
  };
  // Whose turn it is (the dealer's draws are for them: a steal, the home die)
  const int turn = before.turn;
  switch (action.kind) {
  case Kind::ChooseHome:
    return acts("takes ", "take ") + resource(action.a) + " from " + cast.ownerOf(actor, false) +
           " home.";
  case Kind::Roll: {
    const int sum = action.a + action.b;
    return "Roll: " + std::to_string(action.a) + " + " + std::to_string(action.b) + " = " +
           std::to_string(sum) + (sum == 7 ? ": the blockade moves." : ".");
  }
  case Kind::MoveBlockade:
    if (action.a < 0)
      return acts("has", "have") + " nowhere to put the blockade.";
    return acts("moves", "move") + " the blockade" +
           (action.b >= 0 ? " and steals from " + cast.nameOf(action.b, false) + "." : ".");
  case Kind::Steal: {
    // (the card is seen only by the two players: named to them, or to
    // everyone when no one's playing)
    const int victim = before.victims.empty() ? -1 : before.victims.front();
    const bool seen = cast.you < 0 || cast.you == turn || cast.you == victim;
    const bool thiefIsYou = turn >= 0 && turn == cast.you;
    return cast.nameOf(turn) + (thiefIsYou ? " steal " : " steals ") +
           (seen ? "1 " + resource(action.a) : std::string("a card")) +
           (victim >= 0 ? " from " + cast.nameOf(victim, false) : std::string()) + ".";
  }
  case Kind::Trade:
    return acts("trades ", "trade ") + std::to_string(tradeRateOf(before, actor)) + " " +
           resource(action.a) + " for 1 " + resource(action.b) + ".";
  case Kind::BuildShip:
    return acts("builds", "build") + " a ship.";
  case Kind::Move:
    return acts("moves", "move") + " a ship.";
  case Kind::RevealPlanet: {
    const auto kind = static_cast<std::size_t>(action.a);
    if (kind == static_cast<std::size_t>(PlanetKind::Moon))
      return "A planet turns over: a moon.";
    return "A planet turns over: " +
           std::string(kind < kKindShown.size() ? kKindShown[kind] : "?") + ", on " +
           std::to_string(action.b) + ".";
  }
  case Kind::RevealFind: {
    const auto find = static_cast<std::size_t>(action.a);
    return "An anomaly turns over: " +
           std::string(find < kFindShown.size() ? kFindShown[find] : "?") + ".";
  }
  case Kind::TakeSalvage:
    return acts("takes ", "take ") + resource(action.a) + " from the salvage.";
  case Kind::DealStartCard:
    return "A starting card is dealt.";
  case Kind::Settle:
    return acts("builds", "build") + " a station.";
  case Kind::BuildColony:
    return acts("makes", "make") + " a station a colony.";
  case Kind::BuyContract:
    return acts("buys", "buy") + " a contract.";
  case Kind::DealContracts:
    return "Two contracts are dealt.";
  case Kind::KeepContract:
    return acts("keeps", "keep") + " a contract.";
  case Kind::RevealContract: {
    const auto id = static_cast<std::size_t>(action.a);
    const auto &all = contracts();
    return acts("reveals", "reveal") + " a contract" +
           (id < all.size() ? ": " + std::string(all[id].name) + "." : ".");
  }
  case Kind::PlayEnforcer:
    return acts("plays", "play") + " an Enforcer.";
  case Kind::RollHomeDie:
    return action.a < kResources
               ? cast.ownerOf(turn) + " home die gives " + resource(action.a) + "."
               : cast.ownerOf(turn) +
                     " home die: " + (turn >= 0 && turn == cast.you ? "your" : "their") +
                     " choice.";
  case Kind::PlayShipyard:
    return acts("plays", "play") + " Shipyard Surplus: two ships for one.";
  case Kind::PlaySupplyDrop:
    return acts("plays", "play") + " a Supply drop: " + resource(action.a) + " and " +
           resource(action.b) + ".";
  case Kind::PlayCartel:
    return acts("plays", "play") + " an Interstellar Cartel: everyone's " + resource(action.a) +
           ".";
  case Kind::CashBadges:
    return acts("cashes", "cash") + " in badges.";
  case Kind::EndTurn:
    return acts("ends their", "end your") + " turn.";
  case Kind::PlaceColony:
    return acts("places their", "place your") + " home colony.";
  case Kind::PlaceShip:
    return acts("places their", "place your") + " starting ship.";
  case Kind::OfferTrade: {
    const Resources give = resourcesOf(action.a), get = resourcesOf(action.b);
    const auto list = [&](const Resources &r) {
      std::string text;
      for (int i = 0; i < kResources; ++i)
        if (r[static_cast<std::size_t>(i)] > 0)
          text += (text.empty() ? "" : ", ") + std::to_string(r[static_cast<std::size_t>(i)]) +
                  " " + resource(i);
      return text;
    };
    return acts("offers ", "offer ") + list(give) + " for " + list(get) +
           (action.c >= 0 ? " to " + cast.nameOf(action.c, false) + "." : " to anyone.");
  }
  case Kind::AcceptTrade:
    return acts("accepts", "accept") + " the trade.";
  case Kind::DeclineTrade:
    return acts("declines", "decline") + " the trade.";
  case Kind::CounterTrade:
    return acts("makes", "make") + " a counter-offer.";
  case Kind::EndTrading:
    return acts("is", "are") + " done trading.";
  case Kind::NumberHome:
    return "An exhausted home world becomes a planet, on " + std::to_string(action.a) + ".";
  }
  return acts("acts", "act") + ".";
}

} // namespace CosmicHex
