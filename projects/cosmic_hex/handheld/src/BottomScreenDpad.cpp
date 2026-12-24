// BottomScreenDpad.cpp - the bottom screen's D-pad (BottomScreen.hpp): on
// the board, a ship's moves and the focus stepped from spot to spot; and
// in the trade room
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/MoveSpots.hpp>

#include <algorithm>
#include <cmath>

namespace CosmicHex::Handheld {

namespace {
using Kind = Action::Kind;
} // namespace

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
      if (chosen_) {
        chosen_.reset();
        pointerAway_ = true;
      } else if (!startPlacing_ && !blockadePlacing_) // (those must be placed)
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
