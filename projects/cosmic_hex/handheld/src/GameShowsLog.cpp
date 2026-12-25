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
                     (top == OverBoard::HomePay && game_.homePay.waitingForGame(t)) ||
                     (saysWhomItWaitsFor() && top != OverBoard::OtherPlayers);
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
    pieces.on = pieces.moving = game_.latest && piecesMoving();
    pieces.visible = !covered;
    pieces.key = game_.motionStarted;
    pieces.elapsed = g - game_.motionStarted;
    pieces.rate = gameRate;
  }
  {
    ShowSeen &discovery = at(ShowKind::Discovery);
    discovery.on = game_.discovery.waiting();
    discovery.moving = game_.discovery.moving(t);
    discovery.visible = top == OverBoard::Discovery;
    if (const Discovery::Found *found = game_.discovery.current())
      discovery.key = (found->hex.q + 50) * 100 + (found->hex.r + 50);
    discovery.elapsed = t - game_.discovery.startsAt().value_or(t);
    discovery.rate = showsRate;
  }
  {
    ShowSeen &salvage = at(ShowKind::Salvage);
    salvage.on = game_.salvage.on();
    salvage.moving = game_.salvage.moving(t);
    salvage.visible = top == OverBoard::Discovery || top == OverBoard::Salvage;
    salvage.key = 1; // (one at a time, each from its start to its cards landed)
    salvage.rate = showsRate;
  }
  {
    ShowSeen &home = at(ShowKind::HomePay);
    home.on = game_.homePay.current() != nullptr;
    home.moving = game_.homePay.moving(t) && !game_.homePay.waitingForGame(t);
    home.visible = top == OverBoard::HomePay;
    home.key = game_.homePay.outAt();
    home.elapsed = t - game_.homePay.outAt();
    home.rate = showsRate;
  }
  {
    ShowSeen &flights = at(ShowKind::CardFlights);
    flights.moving = game_.rollPay.moving(t);
    flights.on = game_.rollPay.waiting() || flights.moving;
    flights.visible = flights.moving;
    flights.key = game_.rollPay.waiting() ? -1 : game_.rollPay.startAt();
    flights.elapsed = t - game_.rollPay.startAt();
    flights.rate = showsRate;
  }
  {
    ShowSeen &play = at(ShowKind::CardPlay);
    play.on = game_.cardPlay.current() != nullptr;
    play.moving = game_.cardPlay.moving(t);
    play.visible = top == OverBoard::CardPlay;
    play.key = game_.cardPlay.startedAt().value_or(-1);
    play.elapsed = t - game_.cardPlay.startedAt().value_or(t);
    play.rate = showsRate;
  }
  {
    ShowSeen &dealt = at(ShowKind::Dealt);
    dealt.on = game_.dealt.on();
    // (held at its start while the stage isn't its own: DealtShow::waitFor)
    dealt.moving = game_.dealt.on() && top == OverBoard::Dealt;
    dealt.visible = dealt.moving;
    dealt.elapsed = game_.dealt.seconds(t);
    dealt.key = game_.dealt.thrownAt();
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
    hand.moving = game_.hand.showing(t);
    hand.on = game_.hand.queued() || hand.moving;
    hand.visible = hand.moving && !cards_.showing(t);
    hand.key = game_.hand.startedAt().value_or(-1);
    hand.elapsed = t - game_.hand.startedAt().value_or(t);
    hand.rate = showsRate;
  }
  {
    ShowSeen &party = at(ShowKind::Celebration);
    party.on = party.moving = party.visible = game_.celebration.has_value();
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
