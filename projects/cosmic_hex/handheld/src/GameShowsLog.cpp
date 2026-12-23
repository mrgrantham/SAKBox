// GameShowsLog.cpp - what the shows say of each frame for the show
// tables (GameShows::seen and log: ShowLog, the scripted player's --shows)
#include <CosmicHex/Handheld/GameShows.hpp>

#include <array>
#include <chrono>

namespace CosmicHex::Handheld {

std::array<ShowSeen, kShowKinds> GameShows::seen() const {
  const double t = showsNow(), g = gameNow();
  const double gameRate = gameClock_.paused() ? 0 : gameClock_.rate();
  const double showsRate = showClock_.rate();
  const OverBoard top = overBoard();
  const bool covered = others_.inPlace(t); // (the board itself under a panel)
  std::array<ShowSeen, kShowKinds> seen{};
  const auto at = [&](ShowKind kind) -> ShowSeen & {
    ShowSeen &one = seen[static_cast<std::size_t>(kind)];
    one.kind = kind;
    return one;
  };
  {
    ShowSeen &banner = at(ShowKind::Banner);
    banner.on = banner_.showing(g);
    banner.moving = banner.on;
    banner.visible = top == OverBoard::Hud || top == OverBoard::Pick ||
                     (top == OverBoard::HomePay && homePay_.waitingForGame(t));
    banner.key = banner_.startedAt().value_or(0);
    banner.elapsed = g - banner.key;
    banner.rate = gameRate;
  }
  {
    ShowSeen &dice = at(ShowKind::Dice);
    dice.on = dice.moving = !roll_.idle();
    // (under a show drawn over the board, a discovery's dimming, it's hidden)
    dice.visible = !others_.showing(t) && (top == OverBoard::Hud || top == OverBoard::Pick);
    dice.key = roll_.thrownAt();
    dice.elapsed = g - dice.key;
    dice.rate = gameRate;
  }
  {
    ShowSeen &pieces = at(ShowKind::Pieces);
    pieces.on = pieces.moving = latest_ && piecesMoving();
    pieces.visible = !covered;
    pieces.key = motionStarted_;
    pieces.elapsed = g - motionStarted_;
    pieces.rate = gameRate;
  }
  {
    ShowSeen &discovery = at(ShowKind::Discovery);
    discovery.on = discovery_.waiting();
    discovery.moving = discovery_.moving(t);
    discovery.visible = top == OverBoard::Discovery;
    if (const Discovery::Found *found = discovery_.current())
      discovery.key = (found->hex.q + 50) * 100 + (found->hex.r + 50);
    discovery.elapsed = t - discovery_.startsAt().value_or(t);
    discovery.rate = showsRate;
  }
  {
    ShowSeen &salvage = at(ShowKind::Salvage);
    salvage.on = salvage_.on();
    salvage.moving = salvage_.moving(t);
    salvage.visible = top == OverBoard::Discovery || top == OverBoard::Salvage;
    salvage.key = 1; // (one at a time, each from its start to its cards landed)
    salvage.rate = showsRate;
  }
  {
    ShowSeen &home = at(ShowKind::HomePay);
    home.on = homePay_.current() != nullptr;
    home.moving = homePay_.moving(t) && !homePay_.waitingForGame(t);
    home.visible = top == OverBoard::HomePay;
    home.key = homePay_.outAt();
    home.elapsed = t - homePay_.outAt();
    home.rate = showsRate;
  }
  {
    ShowSeen &flights = at(ShowKind::CardFlights);
    flights.moving = rollPay_.moving(t);
    flights.on = rollPay_.waiting() || flights.moving;
    flights.visible = flights.moving;
    flights.key = rollPay_.waiting() ? -1 : rollPay_.startAt();
    flights.elapsed = t - rollPay_.startAt();
    flights.rate = showsRate;
  }
  {
    ShowSeen &play = at(ShowKind::CardPlay);
    play.on = cardPlay_.current() != nullptr;
    play.moving = cardPlay_.moving(t);
    play.visible = top == OverBoard::CardPlay;
    play.key = cardPlay_.startedAt().value_or(-1);
    play.elapsed = t - cardPlay_.startedAt().value_or(t);
    play.rate = showsRate;
  }
  {
    ShowSeen &dealt = at(ShowKind::Dealt);
    dealt.on = dealt_.on();
    // (held at its start while the stage isn't its own: DealtShow::waitFor)
    dealt.moving = dealt_.on() && top == OverBoard::Dealt;
    dealt.visible = dealt.moving;
    dealt.elapsed = dealt_.seconds(t);
    dealt.key = dealt_.thrownAt();
    dealt.rate = showsRate;
  }
  {
    ShowSeen &first = at(ShowKind::FirstRoll);
    first.on = first.moving = firstRoll_.on();
    first.visible = top == OverBoard::FirstRoll;
    first.key = firstRoll_.startedAt();
    first.elapsed = t - first.key;
    first.rate = showsRate;
  }
  {
    ShowSeen &hand = at(ShowKind::Hand);
    hand.moving = hand_.showing(t);
    hand.on = hand_.queued() || hand.moving;
    hand.visible = hand.moving && !cards_.showing(t);
    hand.key = hand_.startedAt().value_or(-1);
    hand.elapsed = t - hand_.startedAt().value_or(t);
    hand.rate = showsRate;
  }
  {
    ShowSeen &party = at(ShowKind::Celebration);
    party.on = party.moving = party.visible = celebration_.has_value();
    party.key = 1;
    party.rate = showsRate;
  }
  return seen;
}

void GameShows::log() {
  if (!log_)
    return;
  const auto seconds = [](RealClock::duration d) {
    return std::chrono::duration<double>(d).count();
  };
  const double now = seconds(now_.time_since_epoch());
  const double step = seconds(now_ - lastFrame_);
  ShowKind onTop = ShowKind::Banner;
  switch (overBoard()) {
  case OverBoard::FirstRoll:
    onTop = ShowKind::FirstRoll;
    break;
  case OverBoard::Discovery:
    onTop = ShowKind::Discovery;
    break;
  case OverBoard::Salvage:
    onTop = ShowKind::Salvage;
    break;
  case OverBoard::HomePay:
    onTop = ShowKind::HomePay;
    break;
  case OverBoard::CardPlay:
    onTop = ShowKind::CardPlay;
    break;
  case OverBoard::Dealt:
    onTop = ShowKind::Dealt;
    break;
  case OverBoard::OtherPlayers:
  case OverBoard::Pick:
  case OverBoard::Hud:
    break;
  }
  const auto all = seen();
  log_->frame(now, step, all, onTop);
}

} // namespace CosmicHex::Handheld
