#include <CosmicHex/Handheld/ScriptedPlayer.hpp>

#include <CosmicHex/Handheld/BuildMenu.hpp>
#include <CosmicHex/Handheld/Tips.hpp>
#include <CosmicHex/TradingRule.hpp>

#include <SeededRandom/Seed.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace CosmicHex::Handheld {

namespace {

using Key = BottomScreen::Key;
using Mode = BottomScreen::Mode;

ScriptedInput press(Key key) { return {.kind = ScriptedInput::Kind::Press, .key = key}; }
ScriptedInput tapAt(HexGrid::Point point) {
  return {.kind = ScriptedInput::Kind::Tap,
          .x = static_cast<int>(std::lround(point.x)),
          .y = static_cast<int>(std::lround(point.y))};
}
ScriptedInput tapAt(std::array<int, 2> at) {
  return {.kind = ScriptedInput::Kind::Tap, .x = at[0], .y = at[1]};
}

// A rough fingerprint of what's on the screen: the same for many inputs
// means they aren't getting anywhere (the D-pad's pointer and the trade
// room's picks counted: each press that moves them gets somewhere)
std::uint64_t lookOf(const TableSnapshot &snapshot, const BottomScreen &screen) {
  const State &state = snapshot.state;
  std::uint64_t look = static_cast<std::uint64_t>(state.round) * 1000003u;
  look = look * 31 + static_cast<std::uint64_t>(state.turn);
  look = look * 31 + static_cast<std::uint64_t>(state.phase);
  look = look * 31 + static_cast<std::uint64_t>(screen.mode());
  look = look * 31 + state.ships.size() * 7 + state.stations.size();
  for (const int n : state.player[static_cast<std::size_t>(std::max(0, snapshot.viewer))].resources)
    look = look * 31 + static_cast<std::uint64_t>(n);
  if (const auto &focus = screen.boardFocus()) {
    look = look * 31 + static_cast<std::uint64_t>(focus->button) + 1;
    look = look * 31 + static_cast<std::uint64_t>(focus->place.hex.q * 64 + focus->place.hex.r * 8 +
                                                  focus->place.index + 1000);
  }
  if (const auto chosen = screen.chosenPlacement())
    look = look * 31 + static_cast<std::uint64_t>(chosen->a) + 7;
  const ChoiceScreens::TradeFocus &trade = screen.tradeFocus();
  look = look * 31 + static_cast<std::uint64_t>(trade.row) * 16 +
         static_cast<std::uint64_t>(trade.card) * 4 + static_cast<std::uint64_t>(trade.button);
  for (int r = 0; r < kResources; ++r)
    look = look * 31 +
           static_cast<std::uint64_t>(screen.trade().give()[static_cast<std::size_t>(r)] +
                                      8 * screen.trade().get()[static_cast<std::size_t>(r)]);
  return look;
}

// What's worth building most first, in the bots' trading rule's order
// (tradeNeedsOf: a colony, a station, a ship, a card): the points, then
// what makes more of them
constexpr std::array<Buildable, 4> kBuildOrder = {Buildable::Colony, Buildable::Station,
                                                  Buildable::Ship, Buildable::Card};

// A trade with the bank that brings the next build closer, as the bots'
// trading rule reckons it (tradeNeedsOf): what's held most beyond the
// build, at the bank's rate, for what the build is shortest of; none when
// the build isn't near or can't be spared for
std::optional<ScriptedPlayer::BankDeal> bankDeal(const State &state, int player) {
  const TradeNeeds needs = tradeNeedsOf(state, player);
  if (!needs.wantsSomething)
    return std::nullopt;
  const auto most = [](const Resources &r) {
    return static_cast<int>(std::max_element(r.begin(), r.end()) - r.begin());
  };
  const ScriptedPlayer::BankDeal deal{.give = most(needs.spare), .get = most(needs.shortfall)};
  if (needs.spare[static_cast<std::size_t>(deal.give)] < tradeRateOf(state, player))
    return std::nullopt;
  return deal;
}

Key keyOf(BoardFocus::Direction direction) {
  using Direction = BoardFocus::Direction;
  return direction == Direction::Up     ? Key::Up
         : direction == Direction::Down ? Key::Down
         : direction == Direction::Left ? Key::Left
                                        : Key::Right;
}

} // namespace

ScriptedPlayer::ScriptedPlayer(std::uint64_t seed, bool buttonsOnly)
    : random_(SeededRandom::Seed::mixedFrom(seed).stream("scripted player")),
      buttonsOnly_(buttonsOnly) {}

bool ScriptedPlayer::chance(int percent) { return static_cast<int>(random_.below(100)) < percent; }

ScriptedInput ScriptedPlayer::next(const TableSnapshot &snapshot, const BottomScreen &screen,
                                   const BoardPicture &map, bool yourRollWaits) {
  // (the console passed to the next person: taken, by a touch anywhere or A)
  if (snapshot.passTo >= 0)
    return buttonsOnly_ ? press(Key::Confirm)
                        : tapAt(std::array<int, 2>{map.width() / 2, map.height() / 2});
  // (a first-time tip closed first, whoever's move it is: read, and on)
  if (const auto &tip = screen.tip()) {
    if (buttonsOnly_)
      return press(Key::Confirm);
    const TipLayout note = tipLayout(*tip, map.width(), map.height());
    return tapAt(HexGrid::Point{note.x + note.w / 2, note.y + note.h / 2});
  }
  // (screens to look at closed: this player doesn't look)
  if (screen.looking())
    return press(Key::Back);
  if (!snapshot.yourMove && !yourRollWaits)
    return {};
  const State &state = snapshot.state;
  if (state.round != round_ || state.turn != turn_) {
    round_ = state.round;
    turn_ = state.turn;
    tries_ = 0;
    goal_.reset();
  }
  // Getting nowhere: back out, then end the turn
  const std::uint64_t look = lookOf(snapshot, screen);
  sameLook_ = look == lastLook_ ? sameLook_ + 1 : 0;
  lastLook_ = look;
  if (sameLook_ > 12 && sameLook_ % 4 == 1) {
    tries_ = 0; // (and then the board afresh: a ship moved, or the turn ended)
    goal_.reset();
    ++stalls_;
    return press(Key::Back);
  }
  switch (screen.mode()) {
  case Mode::Board:
    return onTheBoard(snapshot, screen, map, yourRollWaits);
  case Mode::Placing:
    return placing(screen, map);
  case Mode::Build:
    return building();
  case Mode::Resources:
    // (the card in focus picked, or the next one along)
    return press(chance(35) ? Key::Right : Key::Confirm);
  case Mode::Players:
    return press(Key::Confirm);
  case Mode::Keep:
    return press(screen.keepChosen() < 0 ? Key::Right : Key::Confirm);
  case Mode::Trade:
    return trading(snapshot, screen);
  case Mode::Cards:
  case Mode::Others:
  case Mode::Log:
    break;
  }
  return press(Key::Back);
}

// On the board: the dice thrown when they wait; else the most worth
// building built, or the bank traded with when it brings the next build
// closer, or a ship moved, or (three tries on, or nothing to do) the turn
// ended. Buttons only, the pointer on its way somewhere goes on there first
ScriptedInput ScriptedPlayer::onTheBoard(const TableSnapshot &snapshot, const BottomScreen &screen,
                                         const BoardPicture &map, bool yourRollWaits) {
  using Button = BoardButtons::Button;
  if (const auto onItsWay = reach(screen))
    return *onItsWay;
  // (buttons only: A throws the dice, as the banner says, unless the
  // pointer's on another button)
  if (yourRollWaits && buttonsOnly_ && screen.confirmRolls())
    return press(Key::Confirm);
  if (yourRollWaits)
    if (const auto roll = use(screen, Button::Roll))
      return *roll;
  const State &state = snapshot.state;
  if (tries_ < 3) {
    ++tries_;
    // Something to build: the build screen, and down to its row
    const std::vector<BuildRow> rows = buildRows(state);
    for (const Buildable what : kBuildOrder) {
      const auto row = std::ranges::find(rows, what, &BuildRow::what);
      if (row == rows.end() || !row->canBuild)
        continue;
      if (const auto build = use(screen, Button::Build)) {
        buildRow_ = static_cast<int>(row - rows.begin());
        buildSteps_ = 0;
        return *build;
      }
      break;
    }
    // Nothing to build yet: the bank, if a trade brings the next build closer
    if (const auto deal = bankDeal(state, state.turn))
      if (const auto trade = use(screen, Button::Trade)) {
        deal_ = deal;
        tradeMade_ = false;
        return *trade;
      }
    // A ship that can move: touched (its moves marked)
    std::vector<int> movable;
    for (const Action &move : snapshot.moves)
      if (move.kind == Action::Kind::Move)
        movable.push_back(move.a);
    if (!movable.empty() && chance(70)) {
      const int ship = movable[random_.below(movable.size())];
      if (const auto chosen =
              choose(screen, map, state.ships[static_cast<std::size_t>(ship)].corner))
        return *chosen;
    }
  }
  if (const auto end = use(screen, Button::EndTurn))
    return *end;
  // (End Turn not usable: a new ship must move first)
  for (const Action &move : snapshot.moves)
    if (move.kind == Action::Kind::Move)
      if (const auto chosen =
              choose(screen, map, state.ships[static_cast<std::size_t>(move.a)].corner))
        return *chosen;
  return {};
}

// Placing (the start's pieces, a build, a ship's move, the blockade): a
// marked place touched, then Confirm. Buttons only: the pointer taken to
// one (choosing each it lands on), then A
ScriptedInput ScriptedPlayer::placing(const BottomScreen &screen, const BoardPicture &map) {
  if (buttonsOnly_) {
    if (const auto onItsWay = reach(screen))
      return *onItsWay;
    std::vector<BoardFocus::Target> places;
    for (const BoardFocus::Target &target : screen.boardTargets())
      if (target.kind == BoardFocus::Target::Kind::Place)
        places.push_back(target);
    // (one place, chosen already: A; none: the game goes on by itself)
    if (screen.chosenPlacement() && !screen.focusedButton() && places.size() <= 1)
      return press(Key::Confirm);
    if (places.empty())
      return screen.placingBlockade() ? ScriptedInput{} : press(Key::Back);
    goal_ = places[random_.below(places.size())];
    if (const auto first = reach(screen))
      return *first;
    return {};
  }
  if (screen.chosenPlacement())
    return press(Key::Confirm);
  if (screen.placingBlockade()) {
    const std::vector<Hex> hexes = screen.placingHexes();
    if (!hexes.empty())
      return tapAt(map.where(hexes[random_.below(hexes.size())]));
    return {}; // (nowhere to go: the game goes on by itself)
  }
  const std::vector<Corner> corners = screen.placingCorners();
  if (corners.empty())
    return press(Key::Back);
  return tapAt(map.where(corners[random_.below(corners.size())]));
}

std::optional<ScriptedInput> ScriptedPlayer::use(const BottomScreen &screen,
                                                 BoardButtons::Button button) {
  if (!buttonsOnly_) {
    if (const auto at = screen.buttonAt(button))
      return tapAt(*at);
    return std::nullopt;
  }
  for (const BoardFocus::Target &target : screen.boardTargets())
    if (target.kind == BoardFocus::Target::Kind::Button && target.button == button) {
      goal_ = target;
      return reach(screen);
    }
  return std::nullopt;
}

std::optional<ScriptedInput> ScriptedPlayer::choose(const BottomScreen &screen,
                                                    const BoardPicture &map, const Corner &place) {
  if (!buttonsOnly_)
    return tapAt(map.where(place));
  for (const BoardFocus::Target &target : screen.boardTargets())
    if (target.kind == BoardFocus::Target::Kind::Place && target.place == place) {
      goal_ = target;
      return reach(screen);
    }
  return std::nullopt;
}

std::optional<ScriptedInput> ScriptedPlayer::reach(const BottomScreen &screen) {
  if (!goal_)
    return std::nullopt;
  const std::vector<BoardFocus::Target> targets = screen.boardTargets();
  const auto at = std::find_if(targets.begin(), targets.end(),
                               [&](const BoardFocus::Target &t) { return t.same(*goal_); });
  if (at == targets.end()) {
    goal_.reset(); // (gone: something else, afresh)
    return std::nullopt;
  }
  if (screen.boardFocus() && screen.boardFocus()->same(*goal_)) {
    goal_.reset();
    return press(Key::Confirm); // (there: A)
  }
  if (const auto way = BoardFocus::towards(targets, screen.focusOrigin(),
                                           static_cast<std::size_t>(at - targets.begin())))
    return press(keyOf(*way));
  // (the D-pad can't take the pointer there: a stall, and the pointer put
  // away)
  goal_.reset();
  ++stalls_;
  return press(Key::Back);
}

// The trade room: an offer to you accepted if the bots' trading rule
// would take it (tradingRuleMove) and it can be, else declined. The bank
// traded with when this player opened it for a deal (bankDeal): each row's
// card reached by the D-pad and added with A, then the go button (or, when
// the deal can't be made, Back); then out of the room
ScriptedInput ScriptedPlayer::trading(const TableSnapshot &snapshot, const BottomScreen &screen) {
  using Row = ChoiceScreens::TradeFocus::Row;
  using ActionButton = ChoiceScreens::ActionButton;
  const TradeRoom &room = screen.trade();
  if (room.answering()) {
    const bool take = tradingRuleMove(snapshot.state).kind == Action::Kind::AcceptTrade;
    return press(take && sameLook_ == 0 ? Key::Confirm : Key::Back);
  }
  if (!deal_ || tradeMade_)
    return press(Key::Back);
  const ChoiceScreens::TradeFocus &focus = screen.tradeFocus();
  // (a press toward a row and a card on it; none once there)
  const auto toward = [&](Row row, int card) -> std::optional<ScriptedInput> {
    if (focus.row != row)
      return press(focus.row < row ? Key::Down : Key::Up);
    if ((row == Row::Get || row == Row::Give) && focus.card != card)
      return press(focus.card < card ? Key::Right : Key::Left);
    return std::nullopt;
  };
  if (room.partner() != TradeRoom::kBank) {
    if (const auto step = toward(Row::Tabs, 0))
      return *step;
    return press(Key::Left); // (the bank's tab is the first)
  }
  const int give = deal_->give, get = deal_->get;
  if (room.get()[static_cast<std::size_t>(get)] == 0) {
    if (const auto step = toward(Row::Get, get))
      return *step;
    return press(Key::Confirm);
  }
  if (room.give()[static_cast<std::size_t>(give)] == 0) {
    if (const auto step = toward(Row::Give, give))
      return *step;
    return press(Key::Confirm);
  }
  if (const auto step = toward(Row::Buttons, 0))
    return *step;
  const ActionButton wanted = room.whyNot().empty() ? ActionButton::Confirm : ActionButton::Back;
  if (focus.button != wanted)
    return press(wanted == ActionButton::Back ? Key::Left : Key::Right);
  tradeMade_ = true;
  return press(Key::Confirm);
}

// The build screen: down to the row chosen on the board (the first press
// chooses the top row), then Build
ScriptedInput ScriptedPlayer::building() {
  if (buildSteps_++ <= buildRow_)
    return press(Key::Down);
  return press(Key::Confirm);
}

} // namespace CosmicHex::Handheld
