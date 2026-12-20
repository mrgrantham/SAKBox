#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/MoveSpots.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PlayersPanel.hpp>
#include <CosmicHex/Handheld/RecipePixels.hpp>

#include <algorithm>
#include <cmath>

namespace CosmicHex::Handheld {

namespace {
using Kind = Action::Kind;
using Colour = Canvas::Colour;
constexpr Colour kButton{31, 42, 64, 255};
constexpr Colour kButtonEdge{58, 74, 106, 255};
constexpr Colour kRollButton{32, 51, 74, 255};
constexpr Colour kRollEdge{106, 168, 255, 255};
constexpr Colour kHintBand = Palette::kBand;
constexpr Colour kHint = Palette::kHighlight;

// A choosing screen's touch on its Back, go or Decline button, remembered
// with when, for that button to glow and sink a moment
void rememberActionTouch(ChoiceScreens::Press &press,
                         const std::optional<ChoiceScreens::Touch> &touch, double now) {
  using What = ChoiceScreens::Touch::What;
  if (touch && touch->what == What::Back)
    press = {ChoiceScreens::ActionButton::Back, now};
  else if (touch && touch->what == What::Confirm)
    press = {ChoiceScreens::ActionButton::Confirm, now};
}
void rememberActionTouch(ChoiceScreens::Press &press,
                         const std::optional<ChoiceScreens::TradeTouch> &touch, double now) {
  using What = ChoiceScreens::TradeTouch::What;
  // (Counter is in Back's place, and glows as it does)
  if (touch && (touch->what == What::Back || touch->what == What::Counter))
    press = {ChoiceScreens::ActionButton::Back, now};
  else if (touch && touch->what == What::Confirm)
    press = {ChoiceScreens::ActionButton::Confirm, now};
  else if (touch && touch->what == What::Decline)
    press = {ChoiceScreens::ActionButton::Decline, now};
}
} // namespace

BottomScreen::BottomScreen(int width, int height)
    : width_(width), height_(height), cards_(pickerCardWidth(width)),
      tradeCards_(ChoiceScreens::tradeLayout(width, height).cardWidth),
      bigCards_(ChoiceScreens::cardsLayout(width, height, 1).cardWidth),
      costIcons_(costIconSize(width)) {}

void BottomScreen::update(const State &state, const std::vector<Action> &legal, bool yourMove,
                          bool yourRollWaits) {
  // A screen you're looking at (your cards, the other players) stays while
  // the game moves on under it (opening one holds the game, which itself
  // brings a new look at it); everything else is brought up to date
  const Mode looking = mode_;
  follow(state, legal, yourMove, yourRollWaits);
  if (looking == Mode::Cards || looking == Mode::Others || looking == Mode::Log)
    mode_ = looking;
  dropStaleFocus();
  letGoOfClosedCards();
}

// The cards screen's and the keep screen's cards only while one of them
// shows: each kind of card drawn there is about 19 KB on a DS, and kept
// until the game's end they helped fill its heap by the results. (The
// picker's and the trade room's, the resources and the backs, are kept:
// they're drawn ahead in spare frames, so those screens open at once.)
void BottomScreen::letGoOfClosedCards() {
  if (mode_ != Mode::Cards && mode_ != Mode::Keep)
    bigCards_.release();
}

void BottomScreen::follow(const State &state, const std::vector<Action> &legal, bool yourMove,
                          bool yourRollWaits) {
  state_ = state;
  legal_ = legal;
  yourMove_ = yourMove;
  yourRollWaits_ = yourRollWaits;
  situation_ = BoardButtons::situationOf(state, legal, yourMove, yourRollWaits);
  situation_.moveListButton = moveListButton_;
  situation_.turnsLogged = !turns_.empty();
  // (before the roll too: each row then says it waits for the roll)
  rows_ = yourMove ? buildRows(state) : std::vector<BuildRow>{};
  // (the other players, as everyone sees them: from the one after you)
  others_.clear();
  for (const int p : othersOf(state, you()))
    others_.push_back(viewOf(state, p));
  trade_.update(state, legal, yourMove);
  // (your cards: those of the person holding the console)
  held_ = heldCards(state, legal, you(), yourMove);
  if (heldChosen_ >= static_cast<int>(held_.size()))
    heldChosen_ = -1;
  if (!yourMove) {
    // (the cards screen and the other players stay open to look at,
    // whoever's move it is)
    if (!looking())
      mode_ = Mode::Board;
    startPlacing_ = false;
    chosen_.reset();
    return;
  }
  // An offer to you, or a counter to yours: the trade room, by itself, to
  // answer it
  if (trade_.answering()) {
    // (its D-pad back on Accept, from the offer being made, if it was)
    if (mode_ != Mode::Trade || tradeFocus_.row != ChoiceScreens::TradeFocus::Row::Tabs)
      openTrade();
    return;
  }
  // A choice of resources the rules ask for now: the picker, by itself
  if (auto choice = Pickers::resourceChoiceOf(state, legal)) {
    // (the rest of a choice made already, queued: sent next, nothing to
    // open; and while what brings it still shows on the top screen, it waits)
    if (queuedReady() || (choiceWaits_ && mode_ != Mode::Resources))
      return;
    // (each choice its own: the next of two in a row opens afresh)
    if (mode_ != Mode::Resources || !resources_ || !resources_->sameAs(*choice))
      openPicker(std::move(*choice), false);
    return;
  }
  if (mode_ == Mode::Resources && !resourcesCanGoBack_)
    mode_ = Mode::Board; // (that choice made)
  // After buying: the two cards dealt, to keep one of, by itself (once
  // they've been dealt on the top screen)
  if (auto keep = keepChoiceOf(state, legal)) {
    if (mode_ != Mode::Keep && !choiceWaits_) {
      keep_ = std::move(keep);
      keepChosen_ = -1;
      mode_ = Mode::Keep;
    }
    return;
  }
  if (mode_ == Mode::Keep)
    mode_ = Mode::Board; // (kept)
  // The blockade (a 7, or an Enforcer): placed as everything else is
  if (state.phase == Phase::Blockade) {
    followBlockade(state, legal);
    return;
  }
  if (blockadePlacing_ || blockadeSaid_) {
    blockadePlacing_ = blockadeSaid_ = false;
    chosen_.reset();
    if (mode_ == Mode::Placing)
      mode_ = Mode::Board;
  }
  // The start's placing: every place marked, a touch to choose, Confirm
  // (or A) to place, as every placing; the start move (Settings::startMove)
  // the same, the ship's moves marked as in a turn, a fuel's too
  const bool starting = state.phase == Phase::PlaceColony || state.phase == Phase::PlaceShip ||
                        state.phase == Phase::StartMove;
  if (starting) {
    placing_.clear();
    placingFuel_.clear();
    placingShip_ = -1; // (not a ship's moves, but for the start move)
    if (state.phase == Phase::StartMove && !legal.empty()) {
      placingShip_ = legal.front().a;
      placing_ = shipMoves(placingShip_, &placingFuel_);
    }
    for (const Action &a : legal)
      if (a.kind == Kind::PlaceColony || a.kind == Kind::PlaceShip)
        placing_.push_back(a);
    if (chosen_ && std::find(placing_.begin(), placing_.end(), *chosen_) == placing_.end())
      chosen_.reset();
    startPlacing_ = true;
    mode_ = Mode::Placing;
    return;
  }
  if (startPlacing_) {
    startPlacing_ = false;
    chosen_.reset();
    mode_ = Mode::Board;
  }
  if (chosen_ && std::find(placing_.begin(), placing_.end(), *chosen_) == placing_.end())
    chosen_.reset();
  // Placing what was chosen: only while those moves are still the rules'
  // (or will be, once the turn's offers to players end)
  if (mode_ == Mode::Placing && !placingEndsTrading_ &&
      std::none_of(placing_.begin(), placing_.end(), [&](const Action &a) {
        return std::find(legal.begin(), legal.end(), a) != legal.end();
      }))
    mode_ = Mode::Board;
}

BottomScreen::Outcome BottomScreen::tap(int x, int y,
                                        const std::optional<BoardPicture::Spot> &spot) {
  // (a touch takes the place of the D-pad's pointer: the next press steps
  // from what it chose)
  focus_.reset();
  refused_ = false;
  Outcome outcome = touch(x, y, spot);
  outcome.refused = refused_;
  dropStaleFocus();
  return outcome;
}

// (a touch or a button that can't do that now: why, and "no")
void BottomScreen::refuse(std::string why) {
  buttons_.say(std::move(why));
  refused_ = true;
}

BottomScreen::Outcome BottomScreen::touch(int x, int y,
                                          const std::optional<BoardPicture::Spot> &spot) {
  using What = ChoiceScreens::Touch::What;
  switch (mode_) {
  case Mode::Board:
  case Mode::Placing: {
    // Any button, usable or not: it flashes, and says why when it can't
    layOutButtons();
    if (const std::optional<int> touched = buttons_.at(x, y)) {
      const auto button = static_cast<BoardButtons::Button>(*touched);
      const bool usable = buttons_.find(*touched)->usable;
      buttons_.press(*touched, now_);
      switch (button) {
      case BoardButtons::Button::Build:
        if (yourMove_) {
          mode_ = Mode::Build;
          buildChosen_ = -1;
          buttons_.say({});
        } else {
          refuse("Build: on your turn");
        }
        break;
      case BoardButtons::Button::Confirm:
        if (!chosen_) {
          refuse("Touch a marked corner first");
          break;
        }
        buttons_.say({});
        return confirmChosen();
      case BoardButtons::Button::EndTurn:
        if (situation_.newShipMustMove) {
          refuse("Move your new ship off its colony first");
          break;
        }
        for (const Action &a : legal_)
          if (a.kind == Kind::EndTurn || a.kind == Kind::EndTrading) {
            buttons_.say({});
            return {a, true};
          }
        break;
      case BoardButtons::Button::Trade:
        if (usable) {
          openTrade();
          buttons_.say({});
        } else {
          refuse(yourMove_ ? "Trade: after your roll" : "Trade: on your turn");
        }
        break;
      case BoardButtons::Button::ShowResources:
        info_ = info_ == Info::Resources ? Info::None : Info::Resources;
        buttons_.say({});
        break;
      case BoardButtons::Button::OtherPlayers:
        if (others_.empty())
          break;
        mode_ = Mode::Others;
        info_ = Info::Player;
        if (othersChosen_ < 0)
          othersChosen_ = others_.front().player;
        buttons_.say({});
        break;
      case BoardButtons::Button::Cards:
        if (held_.empty()) {
          refuse("Cards: none yet (buy one from Build)");
        } else {
          mode_ = Mode::Cards;
          buttons_.say({});
        }
        break;
      case BoardButtons::Button::Log:
        if (turns_.empty()) {
          refuse("Log: once a turn has ended");
        } else {
          mode_ = Mode::Log;
          info_ = Info::Log;
          logFirst_ = 0;
          buttons_.say({});
        }
        break;
      case BoardButtons::Button::MoveList:
        moveList_ = !moveList_;
        buttons_.say(moveList_ ? "Move list: on (debug)" : "Move list: off");
        break;
      case BoardButtons::Button::Roll:
        buttons_.say({});
        return {std::nullopt, true, true};
      }
      return {std::nullopt, true};
    }
    // A marked corner touched while placing: chosen, for Confirm to place;
    // it again: taken back. False if the touch wasn't on one
    const auto chooseMarkedCorner = [&] {
      if (spot)
        for (const Action &a : placing_) {
          const MoveSpot where = spotOf(state_, a);
          if (!where.corners.empty() && where.corners.back() == spot->corner) {
            if (chosen_ == a)
              chosen_.reset();
            else
              chosen_ = a;
            buttons_.say({});
            return true;
          }
        }
      return false;
    };
    if (mode_ == Mode::Placing && startPlacing_) {
      // (a marked corner: shown there, for Confirm to place; anywhere else:
      // nothing)
      if (chooseMarkedCorner())
        return {std::nullopt, true};
      chosen_.reset();
      return {std::nullopt, false}; // (elsewhere: the app's, its pointer goes there)
    }
    if (mode_ == Mode::Placing && blockadePlacing_) {
      // (a marked planet: chosen, for Confirm; it again: put down; it has
      // to go somewhere, so a touch elsewhere only says so)
      if (spot)
        for (const Action &a : placing_)
          if (state_.planets[static_cast<std::size_t>(a.a)].hex == spot->hex) {
            if (chosen_ == a)
              chosen_.reset();
            else
              chosen_ = a;
            buttons_.say({});
            return {std::nullopt, true};
          }
      refuse("Touch a marked planet for the blockade");
      return {std::nullopt, true};
    }
    if (mode_ == Mode::Placing) {
      // (a marked corner: chosen, for Confirm; it again: put down)
      if (chooseMarkedCorner())
        return {std::nullopt, true};
      // (anywhere else: the ship or build put down, and the touch goes on:
      // another of your ships, or the app's pointer)
      mode_ = Mode::Board;
      chosen_.reset();
    }
    // One of your ships touched: where it can go, marked, to touch. While
    // the turn's offers to players are open (the trading phase, after the
    // roll), its moves as they'll be once they end: choosing one ends them
    // first, as a build does (the user's: touching the ship did nothing)
    if (yourMove_ && spot) {
      // (two of your ships on one corner: the one that can still move,
      // else the first: a new ship on its colony under one that's moved)
      const auto yoursHere = [&](const Ship &ship) {
        return ship.owner == state_.turn && ship.corner == spot->corner;
      };
      const auto canMove = [&](std::size_t index) {
        return !shipMoves(static_cast<int>(index)).empty();
      };
      auto shipHere = std::find_if(state_.ships.begin(), state_.ships.end(), yoursHere);
      for (auto it = shipHere; it != state_.ships.end(); ++it)
        if (yoursHere(*it) && canMove(static_cast<std::size_t>(it - state_.ships.begin()))) {
          shipHere = it;
          break;
        }
      if (shipHere != state_.ships.end()) {
        const auto index = static_cast<int>(shipHere - state_.ships.begin());
        std::vector<bool> fuel;
        std::vector<Action> moves = shipMoves(index, &fuel);
        if (!moves.empty()) {
          placing_ = std::move(moves);
          placingFuel_ = std::move(fuel);
          placingShip_ = index;
          placingEndsTrading_ = state_.phase == Phase::Trading;
          mode_ = Mode::Placing;
          buttons_.say({});
          return {std::nullopt, true};
        }
        // (why not, rather than nothing)
        const bool beforeRoll = state_.phase == Phase::HomeIncome ||
                                state_.phase == Phase::HomeDieDraw ||
                                state_.phase == Phase::RollDraw;
        refuse(beforeRoll        ? "Roll first, then move"
               : shipHere->moved ? "That ship has moved this turn"
                                 : "That ship can't move now");
        return {std::nullopt, true};
      }
    }
    // The blockade beside more than one player: whom to steal from
    if (yourMove_ && state_.phase == Phase::Blockade && spot) {
      for (std::size_t p = 0; p < state_.planets.size(); ++p)
        if (state_.planets[p].hex == spot->hex)
          if (auto choice = Pickers::stealChoiceOf(state_, legal_, static_cast<int>(p))) {
            players_ = std::move(choice);
            playerChosen_ = -1;
            cardChosen_ = -1;
            mode_ = Mode::Players;
            return {std::nullopt, true};
          }
    }
    return {};
  }
  case Mode::Build: {
    const auto touch = ChoiceScreens::buildTouch(width_, rows_.size(), x, y);
    rememberActionTouch(actionPress_, touch, now_);
    if (!touch)
      return {std::nullopt, true};
    if (touch->what == What::Back) {
      mode_ = Mode::Board;
    } else if (touch->what == What::Item) {
      buildChosen_ = touch->item;
    } else if (buildChosen_ >= 0 && buildChosen_ < static_cast<int>(rows_.size())) {
      const BuildRow &row = rows_[static_cast<std::size_t>(buildChosen_)];
      if (row.canBuild)
        return startBuilding(row);
    }
    return {std::nullopt, true};
  }
  case Mode::Resources: {
    const auto touch = ChoiceScreens::resourcesTouch(width_, x, y);
    rememberActionTouch(actionPress_, touch, now_);
    if (!touch || !resources_)
      return {std::nullopt, true};
    if (touch->what == What::Back && resourcesCanGoBack_) {
      mode_ = Mode::Cards; // (opened from the cards screen: back to it)
    } else if (touch->what == What::Item) {
      const auto resource = static_cast<Resource>(touch->item);
      if (resources_->offers(resource)) {
        resourceFocus_ = touch->item;
        if (resources_->howMany == 1 || static_cast<int>(picked_.size()) >= resources_->howMany)
          picked_.clear();
        picked_.push_back(resource);
      }
    } else if (touch->what == What::Confirm) {
      return takePicked();
    }
    return {std::nullopt, true};
  }
  case Mode::Players: {
    const auto touch = players_
                           ? ChoiceScreens::playersTouch(width_, players_->options.size(), x, y)
                           : std::nullopt;
    rememberActionTouch(actionPress_, touch, now_);
    if (!touch)
      return {std::nullopt, true};
    if (touch->what == What::Item) {
      playerChosen_ = touch->item;
      const int cards = players_->options[static_cast<std::size_t>(playerChosen_)].cards;
      cardChosen_ = std::clamp(touch->card, 0, std::max(0, std::min(cards, 16) - 1));
    } else if (touch->what == What::Confirm && playerChosen_ >= 0 && cardChosen_ >= 0) {
      mode_ = Mode::Board;
      return {players_->options[static_cast<std::size_t>(playerChosen_)].action, true};
    }
    return {std::nullopt, true};
  }
  case Mode::Cards: {
    const auto touch = ChoiceScreens::cardsTouch(width_, height_, held_.size(), x, y);
    rememberActionTouch(actionPress_, touch, now_);
    if (!touch)
      return {std::nullopt, true};
    if (touch->what == What::Item)
      heldChosen_ = touch->item;
    else if (touch->what == What::Back)
      mode_ = Mode::Board;
    else if (touch->what == What::Confirm)
      return useChosenCard();
    return {std::nullopt, true};
  }
  case Mode::Trade: {
    using TradeWhat = ChoiceScreens::TradeTouch::What;
    const auto touch = ChoiceScreens::tradeTouch(width_, height_, trade_, x, y);
    rememberActionTouch(actionPress_, touch, now_);
    if (!touch)
      return {std::nullopt, true};
    switch (touch->what) {
    case TradeWhat::Partner:
      // (a closed one says why)
      if (trade_.open(touch->partner))
        trade_.choosePartner(touch->partner);
      break;
    case TradeWhat::Add:
      trade_.add(touch->side, touch->resource);
      break;
    case TradeWhat::Remove:
      trade_.remove(touch->side, touch->resource);
      break;
    case TradeWhat::Back:
      backFromTrade();
      break;
    case TradeWhat::Confirm:
      return confirmTrade();
    case TradeWhat::Decline:
      if (const auto decline = trade_.decline())
        return {decline, true};
      break;
    case TradeWhat::Counter:
      trade_.startCountering();
      break;
    }
    return {std::nullopt, true};
  }
  case Mode::Others: {
    const auto touch = ChoiceScreens::othersTouch(width_, others_, x, y);
    rememberActionTouch(actionPress_, touch, now_);
    if (touch && touch->what == What::Item)
      othersChosen_ = touch->item;
    else if (touch && touch->what == What::Back)
      closeView();
    return {std::nullopt, true};
  }
  case Mode::Log: {
    const auto touch = ChoiceScreens::logTouch(width_, x, y);
    rememberActionTouch(actionPress_, touch, now_);
    if (touch && touch->what == What::Back)
      closeView();
    return {std::nullopt, true};
  }
  case Mode::Keep: {
    const auto touch =
        keep_ ? ChoiceScreens::keepTouch(width_, height_, keep_->cards.size(), x, y) : std::nullopt;
    rememberActionTouch(actionPress_, touch, now_);
    if (!touch)
      return {std::nullopt, true};
    if (touch->what == What::Item)
      keepChosen_ = touch->item;
    else if (touch->what == What::Confirm && keepChosen_ >= 0)
      return {keep_->actions[static_cast<std::size_t>(keepChosen_)], true};
    return {std::nullopt, true};
  }
  }
  return {};
}

BottomScreen::Outcome BottomScreen::build(const Action &action, bool endsTrading) {
  placingEndsTrading_ = false;
  if (!endsTrading)
    return {action, true};
  // (the turn's offers to players end first; the build once that's done:
  // nextQueued)
  queued_ = {action};
  return {Action{Action::Kind::EndTrading}, true};
}

BottomScreen::Outcome BottomScreen::startBuilding(const BuildRow &row) {
  // (every place a build goes is on the board but a card's: the user's,
  // a build played the moment Build was pressed gave no say in where)
  const bool onTheBoard = std::ranges::all_of(
      row.actions, [&](const Action &a) { return !spotOf(state_, a).corners.empty(); });
  if (row.actions.empty() || !onTheBoard) {
    mode_ = Mode::Board;
    return row.actions.empty() ? Outcome{std::nullopt, true}
                               : build(row.actions.front(), row.endsTrading);
  }
  placeOnBoard(row.actions, row.endsTrading);
  return {std::nullopt, true};
}

void BottomScreen::placeOnBoard(std::vector<Action> places, bool endsTrading) {
  placing_ = std::move(places);
  placingEndsTrading_ = endsTrading;
  placingShip_ = -1; // (not a ship's moves)
  // (one place: chosen already, so Confirm or A builds it there)
  chosen_ = placing_.size() == 1 ? std::optional(placing_.front()) : std::nullopt;
  mode_ = Mode::Placing;
}

// The trade room's Back: from countering, the offer again; else the board
void BottomScreen::backFromTrade() {
  if (trade_.countering())
    trade_.stopCountering();
  else if (!trade_.answering())
    mode_ = Mode::Board;
}

BottomScreen::Outcome BottomScreen::confirmTrade() {
  if (trade_.showingOffer()) {
    if (const auto accept = trade_.accept())
      return {accept, true};
    return {std::nullopt, true};
  }
  std::vector<Action> moves = trade_.moves();
  if (moves.empty())
    return {std::nullopt, true};
  // (the first now, the rest once the rules allow them: nextQueued)
  const Action first = moves.front();
  queued_.assign(moves.begin() + 1, moves.end());
  return {first, true};
}

bool BottomScreen::queuedReady() const {
  return !queued_.empty() &&
         std::find(legal_.begin(), legal_.end(), queued_.front()) != legal_.end();
}

std::optional<Action> BottomScreen::nextQueued() {
  if (!queuedReady())
    return std::nullopt;
  const Action next = queued_.front();
  queued_.erase(queued_.begin());
  return next;
}

void BottomScreen::closeView() {
  mode_ = Mode::Board;
  info_ = Info::None;
}

void BottomScreen::lookAway() {
  if (looking())
    mode_ = Mode::Board;
  info_ = Info::None; // (Show resources, theirs, put away too)
  heldChosen_ = -1;
}

BottomScreen::Outcome BottomScreen::useChosenCard() {
  if (heldChosen_ < 0 || heldChosen_ >= static_cast<int>(held_.size()))
    return {std::nullopt, true};
  const HeldCard &held = held_[static_cast<std::size_t>(heldChosen_)];
  if (!held.playable)
    return {std::nullopt, true};
  // The Cartel's resource or the Supply drop's two: the picker, which can go
  // back to the cards
  if (auto choice = Pickers::cardChoiceOf(legal_, held.kind)) {
    openPicker(std::move(*choice), true);
    return {std::nullopt, true};
  }
  // Shipyard Surplus: your colonies marked, one touched for the ships
  if (held.kind == Kind::PlayShipyard) {
    std::vector<Action> colonies;
    for (const Action &a : legal_)
      if (a.kind == Kind::PlayShipyard)
        colonies.push_back(a);
    placeOnBoard(std::move(colonies), false);
    return {std::nullopt, true};
  }
  // The Enforcer (then the blockade's moved on the board) or a Charter shown
  for (const Action &a : legal_)
    if (a.kind == held.kind && (!held.charter || a.a == held.contract)) {
      mode_ = Mode::Board;
      heldChosen_ = -1;
      return {a, true};
    }
  return {std::nullopt, true};
}

BottomScreen::Outcome BottomScreen::confirmChosen() {
  if (!chosen_)
    return {std::nullopt, true};
  const Action chosen = *chosen_;
  chosen_.reset();
  if (blockadePlacing_) {
    // (more than one player there: whom to steal from, next)
    if (auto choice = Pickers::stealChoiceOf(state_, legal_, chosen.a)) {
      players_ = std::move(choice);
      playerChosen_ = -1;
      cardChosen_ = -1;
      mode_ = Mode::Players;
      return {std::nullopt, true};
    }
    for (const Action &a : legal_)
      if (a.kind == Kind::MoveBlockade && a.a == chosen.a)
        return {a, true};
    return {std::nullopt, true};
  }
  if (startPlacing_)
    return {chosen, true};
  mode_ = Mode::Board;
  return build(chosen, placingEndsTrading_);
}

void BottomScreen::followBlockade(const State &state, const std::vector<Action> &legal) {
  // One place a planet it can go to (whom to steal from comes after)
  placing_.clear();
  for (const Action &a : legal)
    if (a.kind == Kind::MoveBlockade && a.a >= 0 &&
        std::none_of(placing_.begin(), placing_.end(), [&](const Action &p) { return p.a == a.a; }))
      placing_.push_back(a);
  if (placing_.empty()) {
    // (nowhere to go, no planet turned over yet: it stays, said once, and
    // the game goes on by itself: the only move, made for you)
    if (!blockadeSaid_) {
      blockadeSaid_ = true;
      queued_.push_back({Kind::MoveBlockade, -1, -1});
      refuse("No planet turned over yet: the blockade stays");
    }
    return;
  }
  if (chosen_ && std::none_of(placing_.begin(), placing_.end(),
                              [&](const Action &p) { return p.a == chosen_->a; }))
    chosen_.reset();
  blockadePlacing_ = true;
  startPlacing_ = false;
  placingShip_ = -1;
  placingEndsTrading_ = false;
  if (mode_ != Mode::Players) // (choosing whom to steal from: stays)
    mode_ = Mode::Placing;
}

std::vector<Hex> BottomScreen::placingHexes() const {
  std::vector<Hex> out;
  if (!blockadePlacing_ || mode_ != Mode::Placing)
    return out;
  for (const Action &a : placing_)
    out.push_back(state_.planets[static_cast<std::size_t>(a.a)].hex);
  return out;
}

BottomScreen::Outcome BottomScreen::press(Key key) {
  refused_ = false;
  Outcome outcome = pressKey(key);
  outcome.refused = refused_;
  return outcome;
}

BottomScreen::Outcome BottomScreen::pressKey(Key key) {
  const auto step = [](int at, int by, int count) {
    return count <= 0 ? -1 : std::clamp(at + by, 0, count - 1);
  };
  switch (mode_) {
  case Mode::Board:
  case Mode::Placing: {
    const Outcome outcome = pressOnBoard(key);
    dropStaleFocus();
    return outcome;
  }
  case Mode::Build: {
    const int count = static_cast<int>(rows_.size());
    if (key == Key::Up || key == Key::Down) {
      buildChosen_ = buildChosen_ < 0 ? 0 : step(buildChosen_, key == Key::Up ? -1 : 1, count);
    } else if (key == Key::Back) {
      mode_ = Mode::Board;
    } else if (key == Key::Confirm && buildChosen_ < 0) {
      buildChosen_ = 0;
    } else if (key == Key::Confirm) {
      // (as touching Build: the same outcome)
      const float k = static_cast<float>(width_) / 256;
      return touch(static_cast<int>(220 * k), static_cast<int>(178 * k), std::nullopt);
    }
    return {std::nullopt, true};
  }
  case Mode::Resources: {
    if (!resources_)
      return {std::nullopt, true};
    if (key == Key::Left || key == Key::Right) {
      focusNextResource(key == Key::Left ? -1 : 1);
    } else if (key == Key::Back && resourcesCanGoBack_) {
      mode_ = Mode::Cards; // (opened from the cards screen: back to it)
    } else if (key == Key::Confirm) {
      // A picks the card in focus; once enough are picked, A takes them
      const int howMany = resources_->howMany;
      const auto resource = static_cast<Resource>(resourceFocus_);
      const bool offered = resources_->offers(resource);
      if (static_cast<int>(picked_.size()) == howMany)
        if (Outcome taken = takePicked(); taken.play)
          return taken;
      if (offered) {
        if (static_cast<int>(picked_.size()) >= howMany)
          picked_.clear();
        picked_.push_back(resource);
      }
    }
    return {std::nullopt, true};
  }
  case Mode::Players: {
    if (!players_)
      return {std::nullopt, true};
    const int count = static_cast<int>(players_->options.size());
    if (playerChosen_ < 0) {
      playerChosen_ = 0;
      cardChosen_ = 0;
    }
    const int cards =
        std::max(1, std::min(players_->options[static_cast<std::size_t>(playerChosen_)].cards, 16));
    if (key == Key::Up || key == Key::Down) {
      playerChosen_ = step(playerChosen_, key == Key::Up ? -1 : 1, count);
      cardChosen_ = 0;
    } else if (key == Key::Left || key == Key::Right) {
      cardChosen_ = step(cardChosen_, key == Key::Left ? -1 : 1, cards);
    } else if (key == Key::Confirm) {
      mode_ = Mode::Board;
      return {players_->options[static_cast<std::size_t>(playerChosen_)].action, true};
    }
    return {std::nullopt, true};
  }
  case Mode::Cards: {
    // (the D-pad across and down the grid of four a row; A uses the chosen)
    const int count = static_cast<int>(held_.size());
    if (key == Key::Back) {
      mode_ = Mode::Board;
    } else if (key == Key::Confirm && heldChosen_ >= 0) {
      return useChosenCard();
    } else if (count > 0) {
      const int at = std::max(heldChosen_, 0);
      const int by = key == Key::Left ? -1 : key == Key::Right ? 1 : key == Key::Up ? -4 : 4;
      heldChosen_ = heldChosen_ < 0 ? 0 : std::clamp(at + by, 0, count - 1);
    }
    return {std::nullopt, true};
  }
  case Mode::Trade:
    return pressInTrade(key);
  case Mode::Others: {
    // (left and right through the tabs; B back)
    if (key == Key::Back) {
      closeView();
    } else if ((key == Key::Left || key == Key::Right) && !others_.empty()) {
      const auto at = std::find_if(others_.begin(), others_.end(),
                                   [&](const PlayerView &v) { return v.player == othersChosen_; });
      const int i = at == others_.end() ? 0 : static_cast<int>(at - others_.begin());
      othersChosen_ = others_[static_cast<std::size_t>(step(i, key == Key::Left ? -1 : 1,
                                                            static_cast<int>(others_.size())))]
                          .player;
    }
    return {std::nullopt, true};
  }
  case Mode::Log:
    // (up and down through the turns, the latest first; A or B back)
    if (key == Key::Back || key == Key::Confirm) {
      closeView();
    } else if (key == Key::Up || key == Key::Down) {
      logFirst_ = std::clamp(logFirst_ + (key == Key::Down ? 1 : -1), 0,
                             std::max(0, static_cast<int>(turns_.size()) - 1));
    }
    return {std::nullopt, true};
  case Mode::Keep: {
    if (!keep_)
      return {std::nullopt, true};
    const int count = static_cast<int>(keep_->cards.size());
    if (key == Key::Left || key == Key::Right)
      keepChosen_ = keepChosen_ < 0 ? 0 : step(keepChosen_, key == Key::Left ? -1 : 1, count);
    else if (key == Key::Confirm && keepChosen_ >= 0)
      return {keep_->actions[static_cast<std::size_t>(keepChosen_)], true};
    return {std::nullopt, true};
  }
  }
  return {};
}

void BottomScreen::clearFeedback() { buttons_.clearFeedback(); }

ChoiceScreens::Press BottomScreen::actionPress() const {
  ChoiceScreens::Press press = actionPress_;
  press.now = now_;
  return press;
}

std::optional<std::array<int, 2>> BottomScreen::buttonAt(BoardButtons::Button button) const {
  if (mode_ != Mode::Board && mode_ != Mode::Placing)
    return std::nullopt;
  BoardButtons::Situation situation = situation_;
  situation.placing = mode_ == Mode::Placing;
  situation.placeChosen = chosen_.has_value();
  for (const BoardButtons::Place &place : BoardButtons::layout(width_, height_, situation))
    if (place.button == button && place.usable)
      return std::array<int, 2>{static_cast<int>(place.x + place.size / 2),
                                static_cast<int>(place.y + place.size / 2)};
  return std::nullopt;
}

void BottomScreen::layOutButtons() {
  situation_.placing = mode_ == Mode::Placing;
  situation_.placeChosen = chosen_.has_value();
  // (buttons that came or went since fade in or out: Roll giving way to
  // End Turn, Confirm while placing)
  fades_.update(BoardButtons::layout(width_, height_, situation_), now_);
  std::vector<ScratchPadd::Buttons::Button> buttons;
  for (const auto &[place, opacity] : fades_.shown(now_)) {
    // Its icon (art/icons), drawn at the button's size the first time
    const int icon = static_cast<int>(BoardButtons::iconOf(place.button));
    const int inner = static_cast<int>(place.size) - 4;
    if (iconSize_ != inner) {
      for (auto &sprite : icons_)
        sprite.clear();
      iconSize_ = inner;
    }
    auto &sprite = icons_[static_cast<std::size_t>(icon)];
    if (sprite.empty())
      sprite = recipePixels(Art::iconRecipeOf(static_cast<Art::Icon>(icon)), inner);
    const bool roll = place.button == BoardButtons::Button::Roll; // (Roll stands out)
    buttons.push_back(
        {.id = static_cast<int>(place.button),
         .area = {place.x, place.y, place.size, place.size},
         .icon = &sprite,
         .iconSize = inner,
         .usable = place.usable,
         // (the toggles, while what they show is open)
         .on = (place.button == BoardButtons::Button::ShowResources && info_ == Info::Resources) ||
               (place.button == BoardButtons::Button::MoveList && moveList_),
         .face = roll ? std::optional(kRollButton) : std::nullopt,
         .edge = roll ? std::optional(kRollEdge) : std::nullopt,
         .shown = opacity});
  }
  buttons_.set(std::move(buttons));
  buttons_.setFocus(focusedButton() ? std::optional(static_cast<int>(*focusedButton()))
                                    : std::nullopt);
  // (a tapped button's message in a band at the bottom; while placing, the
  // placing's band shows it)
  const float k = static_cast<float>(width_) / 256;
  buttons_.setMessageArea(mode_ == Mode::Board ? std::optional(ScratchPadd::Buttons::Area{
                                                     30 * k, static_cast<float>(height_) - 18 * k,
                                                     static_cast<float>(width_) - 60 * k, 14 * k})
                                               : std::nullopt);
}

std::vector<Corner> BottomScreen::placingCornersWithFuel() const {
  std::vector<Corner> out;
  if (mode_ != Mode::Placing || placingShip_ < 0)
    return out;
  for (std::size_t i = 0; i < placing_.size() && i < placingFuel_.size(); ++i)
    if (placingFuel_[i]) {
      const MoveSpot spot = spotOf(state_, placing_[i]);
      if (!spot.corners.empty())
        out.push_back(spot.corners.back());
    }
  return out;
}

std::optional<int> BottomScreen::selectedShip() const {
  if (mode_ != Mode::Placing || placingShip_ < 0)
    return std::nullopt;
  return placingShip_;
}

std::vector<Corner> BottomScreen::placingCorners() const {
  std::vector<Corner> out;
  if (mode_ != Mode::Placing)
    return out;
  for (const Action &a : placing_) {
    const MoveSpot spot = spotOf(state_, a);
    // (a ship's build or move: where it goes, the last corner the move names)
    if (!spot.corners.empty())
      out.push_back(spot.corners.back());
  }
  return out;
}

void BottomScreen::draw(Canvas &canvas) {
  letGoOfClosedCards();
  drawChoosing(canvas);
  if (tip_)
    drawTip(canvas, *tip_);
}

void BottomScreen::drawChoosing(Canvas &canvas) {
  switch (mode_) {
  case Mode::Build:
    ChoiceScreens::drawBuild(canvas, rows_, buildChosen_, costIcons_, actionPress());
    return;
  case Mode::Resources:
    if (resources_) {
      ChoiceScreens::CardsIn in{};
      for (int r = 0; r < kResources; ++r)
        in[static_cast<std::size_t>(r)] = resourcesIn_.arrived(r, showsNow_);
      ChoiceScreens::drawResources(canvas, *resources_, picked_,
                                   state_.player[static_cast<std::size_t>(state_.turn)].resources,
                                   resourcesCanGoBack_, cards_, resourceFocus_, actionPress(), in);
    }
    return;
  case Mode::Players:
    if (players_)
      ChoiceScreens::drawPlayers(canvas, *players_, trade_.names(), playerChosen_, cardChosen_,
                                 Art::kResourceBack, cards_, actionPress());
    return;
  case Mode::Cards:
    ChoiceScreens::drawCards(canvas, held_, heldChosen_, bigCards_, actionPress());
    return;
  case Mode::Keep:
    if (keep_)
      ChoiceScreens::drawKeep(canvas, *keep_, keepChosen_, bigCards_, actionPress());
    return;
  case Mode::Others:
    ChoiceScreens::drawOthers(canvas, others_, othersChosen_, trade_.names(), actionPress());
    return;
  case Mode::Trade:
    ChoiceScreens::drawTrade(canvas, trade_, tradeCards_, actionPress(), tradeFocus_);
    return;
  case Mode::Log:
    ChoiceScreens::drawLog(canvas, turns_, logFirst_, actionPress());
    return;
  case Mode::Board:
  case Mode::Placing:
    break;
  }
}

void BottomScreen::drawPanel(Panel panel, Canvas &canvas) {
  switch (panel) {
  case Panel::Players:
    drawPlayersPanel(canvas, others_, trade_.names(), state_.turn, state_.settings.winPoints,
                     panelBacks_);
    return;
  case Panel::Log:
    ChoiceScreens::drawLog(canvas, turns_, 0, {}, false);
    return;
  }
}

std::vector<int> BottomScreen::panelKey(Panel panel) const {
  switch (panel) {
  case Panel::Players:
    return playersPanelKey(others_, state_.turn, state_.settings.winPoints);
  case Panel::Log:
    return {static_cast<int>(turns_.size())};
  }
  return {};
}

void BottomScreen::drawOverBoard(Canvas &canvas) {
  // The buttons over the board, and a tapped one's message
  layOutButtons();
  buttons_.setTime(now_);
  buttons_.draw(canvas, {.face = kButton,
                         .edge = kButtonEdge,
                         .on = kHint,
                         .band = kHintBand,
                         .message = kHint,
                         .dimmed = 0.35f});
  const ScratchPadd::Buttons::Area band = footBand();
  const float bandMiddle = band.y + band.height / 2;
  if (const std::optional<int> turn = turnShown()) {
    canvas.fillRect(band.x, band.y, band.width, band.height, kHintBand);
    canvas.textCentred(band.x + band.width / 2, bandMiddle, trade_.names()[*turn] + "'s turn",
                       Palette::player(*turn));
  }
  if (mode_ == Mode::Placing) {
    canvas.fillRect(band.x, band.y, band.width, band.height, kHintBand);
    // (one word for putting it there, the start's too: Confirm, the
    // green check, or A)
    const char *hint = chosen_ ? "Confirm or A: there" : "Where to? Touch a marked corner";
    if (startPlacing_ && state_.phase == Phase::PlaceColony)
      hint = chosen_ ? "Confirm or A: your colony" : "Home colony: touch a corner";
    else if (startPlacing_ && state_.phase == Phase::StartMove)
      hint = chosen_ ? "Confirm or A: there" : "Its first move: touch a corner";
    else if (startPlacing_)
      hint = chosen_ ? "Confirm or A: your ship" : "Your ship: touch a corner";
    if (!buttons_.message().empty())
      hint = buttons_.message().c_str(); // (a tapped button's message, in the band's place)
    canvas.textCentred(band.x + band.width / 2, bandMiddle, hint, kHint);
  }
  if (idleHintShown()) {
    canvas.fillRect(band.x, band.y, band.width, band.height, kHintBand);
    canvas.textCentred(band.x + band.width / 2, bandMiddle, idleHintWords(), Palette::kSoftWords);
  }
  if (tip_)
    drawTip(canvas, *tip_);
}

bool BottomScreen::setIdleHint(bool shown) {
  const bool before = idleHintShown();
  idleHint_ = shown;
  return idleHintShown() != before;
}

bool BottomScreen::idleHintShown() const {
  return idleHint_ && yourMove_ && mode_ == Mode::Board && buttons_.message().empty() && !tip_;
}

std::string_view BottomScreen::idleHintWords() const {
  // (in turn: what most moves the game on, as the D-pad's pointer offers
  // it; End Turn last)
  bool ship = false;
  for (std::size_t i = 0; i < state_.ships.size() && !ship; ++i)
    ship = state_.ships[i].owner == state_.turn && !shipMoves(static_cast<int>(i)).empty();
  const bool build = std::ranges::any_of(rows_, [](const BuildRow &row) { return row.canBuild; });
  if (situation_.newShipMustMove)
    return "Move your new ship, then End turn";
  if (ship && build)
    return "Move a ship, build, or End turn";
  if (ship)
    return "Move a ship, or End turn";
  if (build)
    return "Build something, or End turn";
  return situation_.canTrade ? "Trade, or End turn" : "All done? End turn";
}

ScratchPadd::Buttons::Area BottomScreen::footBand() const {
  const float k = static_cast<float>(width_) / 256;
  return {28 * k, static_cast<float>(height_) - 16 * k, static_cast<float>(width_) - 56 * k,
          16 * k};
}

std::optional<int> BottomScreen::turnShown() const {
  const int turn = state_.turn;
  if (mode_ != Mode::Board || !buttons_.message().empty() || state_.phase == Phase::Over ||
      turn < 0 || turn >= state_.players || turn == trade_.names().person())
    return std::nullopt;
  return turn;
}

std::vector<BoardPicture::Area> BottomScreen::overBoardAreas() const {
  // (each a pixel or two bigger all round: a flashing button's outline is
  // outside it, and the rounding of fractional sizes)
  const auto area = [](float x, float y, float w, float h) {
    const int x0 = static_cast<int>(std::floor(x)) - 2, y0 = static_cast<int>(std::floor(y)) - 2;
    return BoardPicture::Area{x0, y0, static_cast<int>(std::ceil(x + w)) + 2 - x0,
                              static_cast<int>(std::ceil(y + h)) + 2 - y0};
  };
  std::vector<BoardPicture::Area> out;
  for (const auto &[place, opacity] : fades_.shown(now_)) // (fading ones too)
    out.push_back(area(place.x, place.y, place.size, place.size));
  const float k = static_cast<float>(width_) / 256;
  if (!buttons_.message().empty() && mode_ == Mode::Board)
    out.push_back(area(30 * k, static_cast<float>(height_) - 18 * k,
                       static_cast<float>(width_) - 60 * k, 14 * k));
  if (mode_ == Mode::Placing || turnShown() || idleHintShown()) {
    const ScratchPadd::Buttons::Area band = footBand();
    out.push_back(area(band.x, band.y, band.width, band.height));
  }
  if (tip_) {
    const TipLayout tip = tipLayout(*tip_, width_, height_);
    out.push_back(area(tip.x, tip.y, tip.w, tip.h));
  }
  return out;
}

bool BottomScreen::prepare() {
  if (!cards_.prepare() || !tradeCards_.prepare() || !costIcons_.prepare())
    return false;
  const int inner = static_cast<int>(22.0f * static_cast<float>(width_) / 256.0f) - 4;
  if (iconSize_ != inner) {
    for (auto &sprite : icons_)
      sprite.clear();
    iconSize_ = inner;
  }
  for (int i = 0; i < Art::kIcons; ++i)
    if (icons_[static_cast<std::size_t>(i)].empty()) {
      icons_[static_cast<std::size_t>(i)] =
          recipePixels(Art::iconRecipeOf(static_cast<Art::Icon>(i)), inner);
      return false;
    }
  return true;
}

void BottomScreen::openPicker(Pickers::ResourceChoice choice, bool canGoBack) {
  resources_ = std::move(choice);
  picked_.clear();
  resourcesCanGoBack_ = canGoBack;
  mode_ = Mode::Resources;
  resourcesIn_.open(showsNow_); // (its cards up into place, one after another)
  // (the focus on the first card it offers; for a single card, that card
  // picked: A takes it at once, the user's)
  resourceFocus_ = kResources - 1;
  focusNextResource(1);
}

void BottomScreen::focusNextResource(int direction) {
  if (!resources_)
    return;
  // (on to the next card offered, round and round; a single card's choice
  // follows the focus)
  for (int tries = 0; tries < kResources; ++tries) {
    resourceFocus_ = (resourceFocus_ + direction + kResources) % kResources;
    if (resources_->offers(static_cast<Resource>(resourceFocus_)))
      break;
  }
  if (resources_->howMany == 1)
    picked_ = {static_cast<Resource>(resourceFocus_)};
}

BottomScreen::Outcome BottomScreen::takePicked() {
  if (!resources_)
    return {std::nullopt, true};
  const std::vector<Action> moves = resources_->movesFor(picked_);
  if (moves.empty())
    return {std::nullopt, true};
  mode_ = Mode::Board;
  // (a move for each pick, salvage's: the first now, the rest in order as
  // the rules allow each: nextQueued)
  queued_.assign(moves.begin() + 1, moves.end());
  return {moves.front(), true};
}

bool BottomScreen::pickerArriving() const {
  return mode_ == Mode::Resources && resourcesIn_.arrived(kResources - 1, showsNow_) < 1;
}

const std::vector<Resource> &BottomScreen::resourcesPicked() const {
  static const std::vector<Resource> kNone;
  return mode_ == Mode::Resources ? picked_ : kNone;
}

bool BottomScreen::setChoiceWaits(bool waits) {
  if (waits == choiceWaits_)
    return false;
  choiceWaits_ = waits;
  // (let go: the game followed again, as it is, so a choice waiting opens)
  if (!waits) {
    const State state = state_;
    const std::vector<Action> legal = legal_;
    update(state, legal, yourMove_, yourRollWaits_);
  }
  return true;
}

std::optional<Resource> BottomScreen::resourceInFocus() const {
  if (mode_ != Mode::Resources || !resources_)
    return std::nullopt;
  return static_cast<Resource>(resourceFocus_);
}

// ------------------------------------------------------------ The D-pad on the board

namespace {
BoardFocus::Direction directionOf(BottomScreen::Key key) {
  using Key = BottomScreen::Key;
  using Direction = BoardFocus::Direction;
  return key == Key::Up     ? Direction::Up
         : key == Key::Down ? Direction::Down
         : key == Key::Left ? Direction::Left
                            : Direction::Right;
}
} // namespace

std::vector<Action> BottomScreen::shipMoves(int index, std::vector<bool> *fuel) const {
  // (in the trading phase, after the roll, its moves as they'll be once the
  // turn's offers to players end: choosing one ends them first, as a build
  // does; the user's: touching the ship did nothing)
  State from = state_;
  std::vector<Action> legal = legal_;
  if (state_.phase == Phase::Trading) {
    Game::apply(from, Action{Kind::EndTrading});
    legal = Game::legalActions(from);
  }
  const auto fuelOf = [](const State &s) {
    return s.player[static_cast<std::size_t>(s.turn)]
        .resources[static_cast<std::size_t>(Resource::Fuel)];
  };
  std::vector<Action> moves;
  for (const Action &a : legal)
    if (a.kind == Kind::Move && a.a == index) {
      moves.push_back(a);
      if (fuel) {
        // (the boost: moving there costs a fuel)
        State after = from;
        Game::apply(after, a);
        fuel->push_back(fuelOf(after) < fuelOf(from));
      }
    }
  return moves;
}

std::vector<BoardFocus::Target> BottomScreen::boardTargets() const {
  using Target = BoardFocus::Target;
  std::vector<Target> out;
  if (mode_ != Mode::Board && mode_ != Mode::Placing)
    return out;
  const auto place = [&](const Corner &corner, HexGrid::Point at) {
    if (std::none_of(out.begin(), out.end(), [&](const Target &t) { return t.place == corner; }))
      out.push_back({.kind = Target::Kind::Place, .place = corner, .at = at});
  };
  if (map_ && mode_ == Mode::Placing && blockadePlacing_) {
    for (const Hex &hex : placingHexes())
      place(Corner{hex, -1}, map_->where(hex));
  } else if (map_ && mode_ == Mode::Placing) {
    for (const Corner &corner : placingCorners())
      place(corner, map_->where(corner));
  } else if (map_ && yourMove_) {
    for (std::size_t i = 0; i < state_.ships.size(); ++i) {
      const Ship &ship = state_.ships[i];
      if (ship.owner == state_.turn && !shipMoves(static_cast<int>(i)).empty())
        place(ship.corner, map_->where(ship.corner));
    }
  }
  BoardButtons::Situation situation = situation_;
  situation.placing = mode_ == Mode::Placing;
  situation.placeChosen = chosen_.has_value();
  for (const BoardButtons::Place &button : BoardButtons::layout(width_, height_, situation))
    if (button.usable)
      out.push_back({.kind = Target::Kind::Button,
                     .button = button.button,
                     .at = {button.x + button.size / 2, button.y + button.size / 2}});
  return out;
}

std::optional<Corner> BottomScreen::focusedPlace() const {
  if (focus_ && focus_->kind == BoardFocus::Target::Kind::Place)
    return focus_->place;
  return std::nullopt;
}

std::optional<BoardButtons::Button> BottomScreen::focusedButton() const {
  if (focus_ && focus_->kind == BoardFocus::Target::Kind::Button)
    return focus_->button;
  return std::nullopt;
}

HexGrid::Point BottomScreen::focusOrigin() const {
  if (focus_)
    for (const BoardFocus::Target &target : boardTargets())
      if (target.same(*focus_))
        return target.at;
  if (map_ && chosen_) {
    if (blockadePlacing_)
      return map_->where(state_.planets[static_cast<std::size_t>(chosen_->a)].hex);
    if (const MoveSpot spot = spotOf(state_, *chosen_); !spot.corners.empty())
      return map_->where(spot.corners.back());
  }
  if (const auto ship = selectedShip(); map_ && ship)
    return map_->where(state_.ships[static_cast<std::size_t>(*ship)].corner);
  return {static_cast<float>(width_) / 2, static_cast<float>(height_) / 2};
}

std::optional<Action> BottomScreen::placingAt(const Corner &place) const {
  for (const Action &a : placing_) {
    if (blockadePlacing_) {
      if (state_.planets[static_cast<std::size_t>(a.a)].hex == place.hex)
        return a;
    } else if (const MoveSpot spot = spotOf(state_, a);
               !spot.corners.empty() && spot.corners.back() == place) {
      return a;
    }
  }
  return std::nullopt;
}

void BottomScreen::dropStaleFocus() {
  if (!focus_)
    return;
  const std::vector<BoardFocus::Target> targets = boardTargets();
  if (std::none_of(targets.begin(), targets.end(),
                   [&](const BoardFocus::Target &t) { return t.same(*focus_); }))
    focus_.reset();
}

BottomScreen::Outcome BottomScreen::pressOnBoard(Key key) {
  // (the debug builds' list of moves, while it shows: its keys)
  if (showingMoveList())
    return {};
  const auto touchAt = [&](const BoardFocus::Target &target,
                           const std::optional<BoardPicture::Spot> &spot) {
    return touch(static_cast<int>(std::lround(target.at.x)),
                 static_cast<int>(std::lround(target.at.y)), spot);
  };
  if (key == Key::Confirm) {
    // A: a touch where the pointer is (a button pressed, a ship taken up);
    // while placing, what's chosen placed (the pointer chose it)
    std::optional<BoardFocus::Target> target;
    for (const BoardFocus::Target &t : boardTargets())
      if (focus_ && t.same(*focus_))
        target = t;
    if (target && target->kind == BoardFocus::Target::Kind::Button)
      return touchAt(*target, std::nullopt);
    if (mode_ == Mode::Placing && chosen_)
      return confirmChosen();
    if (target && mode_ == Mode::Board)
      return touchAt(*target, BoardPicture::Spot{target->place.hex, target->place});
    return {};
  }
  if (key == Key::Back) {
    // B: what's chosen put down, and the pointer with it; then (placing a
    // build or a ship's move) the board again; then the pointer put away
    if (mode_ == Mode::Placing) {
      if (focusedPlace())
        focus_.reset();
      if (chosen_)
        chosen_.reset();
      else if (!startPlacing_ && !blockadePlacing_) // (those must be placed)
        mode_ = Mode::Board;
      return {std::nullopt, true};
    }
    if (!focus_)
      return {};
    focus_.reset();
    return {std::nullopt, true};
  }
  // The D-pad: the pointer to the nearest place or button that way; while
  // placing, a marked place it lands on chosen (shown there, for A)
  const std::vector<BoardFocus::Target> targets = boardTargets();
  if (const auto next = BoardFocus::step(targets, focusOrigin(), directionOf(key))) {
    focus_ = targets[*next];
    if (mode_ == Mode::Placing && focus_->kind == BoardFocus::Target::Kind::Place)
      chosen_ = placingAt(focus_->place);
    buttons_.say({});
  }
  return {std::nullopt, true};
}

// ------------------------------------------------------------ The trade room's D-pad

void BottomScreen::openTrade() {
  mode_ = Mode::Trade;
  tradeFocus_ = {};
}

BottomScreen::Outcome BottomScreen::pressInTrade(Key key) {
  using Row = ChoiceScreens::TradeFocus::Row;
  using ActionButton = ChoiceScreens::ActionButton;
  ChoiceScreens::TradeFocus &focus = tradeFocus_;
  if (trade_.showingOffer()) {
    // Answering: left and right between Counter (in Back's place), Decline
    // and Accept; A presses the one in focus (Accept at first); B declines,
    // as B goes back everywhere else
    std::vector<ActionButton> buttons;
    if (trade_.canCounter())
      buttons.push_back(ActionButton::Back);
    buttons.push_back(ActionButton::Decline);
    buttons.push_back(ActionButton::Confirm);
    const auto at = std::find(buttons.begin(), buttons.end(), focus.button);
    const int i = at == buttons.end() ? static_cast<int>(buttons.size()) - 1
                                      : static_cast<int>(at - buttons.begin());
    if (key == Key::Left || key == Key::Right)
      focus.button = buttons[static_cast<std::size_t>(
          std::clamp(i + (key == Key::Left ? -1 : 1), 0, static_cast<int>(buttons.size()) - 1))];
    else if (key == Key::Back || (key == Key::Confirm && focus.button == ActionButton::Decline))
      return {trade_.decline(), true};
    else if (key == Key::Confirm && focus.button == ActionButton::Back) {
      trade_.startCountering();
      focus = {.row = Row::Get};
    } else if (key == Key::Confirm) {
      return confirmTrade();
    }
    return {std::nullopt, true};
  }
  // Making an offer (or a counter): up and down between the rows (no tabs
  // while countering), left and right along one
  const Row top = trade_.countering() ? Row::Get : Row::Tabs;
  const auto side = [&] {
    return focus.row == Row::Get ? TradeRoom::Side::Get : TradeRoom::Side::Give;
  };
  const auto resource = [&] { return static_cast<Resource>(focus.card); };
  switch (key) {
  case Key::Up:
  case Key::Down: {
    const int row = std::clamp(static_cast<int>(focus.row) + (key == Key::Up ? -1 : 1),
                               static_cast<int>(top), static_cast<int>(Row::Buttons));
    focus.row = static_cast<Row>(row);
    // (on the buttons: the go button when the deal can be made, else Back)
    if (focus.row == Row::Buttons)
      focus.button = trade_.whyNot().empty() ? ActionButton::Confirm : ActionButton::Back;
    break;
  }
  case Key::Left:
  case Key::Right: {
    const int by = key == Key::Left ? -1 : 1;
    if (focus.row == Row::Tabs) {
      // (the open tabs)
      std::vector<int> open;
      for (const int p : trade_.partners())
        if (trade_.open(p))
          open.push_back(p);
      const auto at = std::find(open.begin(), open.end(), trade_.partner());
      const int i = at == open.end() ? 0 : static_cast<int>(at - open.begin());
      if (!open.empty())
        trade_.choosePartner(open[static_cast<std::size_t>(
            std::clamp(i + by, 0, static_cast<int>(open.size()) - 1))]);
    } else if (focus.row == Row::Buttons) {
      focus.button = by < 0 ? ActionButton::Back : ActionButton::Confirm;
    } else {
      focus.card = std::clamp(focus.card + by, 0, kResources - 1);
    }
    break;
  }
  case Key::Confirm:
    // (A: a card added; on the buttons, the one in focus; on the tabs,
    // the deal made, as ever)
    if (focus.row == Row::Get || focus.row == Row::Give) {
      trade_.add(side(), resource());
      break;
    }
    if (focus.row == Row::Buttons && focus.button == ActionButton::Back) {
      backFromTrade();
      break;
    }
    return confirmTrade();
  case Key::Back: {
    // (B: one of the card in focus taken back, if any; else back, from
    // countering to the offer)
    if (focus.row == Row::Get || focus.row == Row::Give) {
      const Resources &picked = side() == TradeRoom::Side::Get ? trade_.get() : trade_.give();
      if (picked[static_cast<std::size_t>(focus.card)] > 0) {
        trade_.remove(side(), resource());
        break;
      }
    }
    const bool countering = trade_.countering();
    backFromTrade();
    if (countering)
      focus = {}; // (the offer again: Accept in focus)
    break;
  }
  }
  return {std::nullopt, true};
}

} // namespace CosmicHex::Handheld
