#include "ScriptedSeat.hpp"

#include <algorithm>
#include <memory>

namespace CosmicHex::NetPlay {

namespace {
constexpr int kWidth = 256, kHeight = 192; // (a DS's touch panel)
// The most inputs for one move (the player backs out and ends its turn
// long before)
constexpr int kMostInputs = 400;
constexpr double kSecondsAnInput = 0.5;
} // namespace

ScriptedSeat::ScriptedSeat(std::uint64_t seed)
    : player_(seed), screen_(kWidth, kHeight),
      map_(kWidth, kHeight, ScratchPadd::TextureRecipe::Smoothing::Coarse) {
  screen_.setMap(&map_);
}

namespace {
// One of the seat's moves, or an offer (too many to list: the rules say)
bool allowed(const Handheld::TableSnapshot &snapshot, const Action &move) {
  return move.kind == Action::Kind::OfferTrade || move.kind == Action::Kind::CounterTrade ||
         std::ranges::find(snapshot.moves, move) != snapshot.moves.end();
}
} // namespace

std::optional<Action> ScriptedSeat::choose(const SeatTable &seat) {
  const bool rollWaits = seat.yourRollWaits();
  if (!seat.yourMove() && !rollWaits)
    return std::nullopt;
  using Kind = Handheld::ScriptedInput::Kind;
  using Mode = Handheld::BottomScreen::Mode;
  const Handheld::TableSnapshot snapshot = seat.snapshot();
  screen_.update(snapshot.state, snapshot.moves, snapshot.yourMove, rollWaits);
  screen_.setChoiceWaits(false); // (no shows here: a choice opens at once)
  // (the rest of a choice made already, queued on the panel: sent next, as
  // the app's shows send it: salvage's second pick, a bank trade's)
  if (const std::optional<Action> queued = screen_.nextQueued();
      queued && allowed(snapshot, *queued))
    return queued;
  const Action roll{.kind = Action::Kind::Roll};
  for (int i = 0; i < kMostInputs; ++i) {
    // (an input every half second, as the scripted games' person: the
    // panel's buttons fade in on its clock)
    seconds_ += kSecondsAnInput;
    screen_.setTime(seconds_, seconds_);
    const Handheld::ScriptedInput input = player_.next(snapshot, screen_, map_, rollWaits);
    Handheld::BottomScreen::Outcome outcome;
    if (input.kind == Kind::Tap) {
      // (as the app's: the board's spot under a touch, when the board shows)
      const bool board = screen_.mode() == Mode::Board || screen_.mode() == Mode::Placing;
      outcome = screen_.tap(input.x, input.y, board ? map_.at(input.x, input.y) : std::nullopt);
    } else if (input.kind == Kind::Press) {
      if (rollWaits && input.key == Handheld::BottomScreen::Key::Confirm && screen_.confirmRolls())
        return roll;
      outcome = screen_.press(input.key);
    } else {
      break;
    }
    // (a move the rules wouldn't take now, as the app's table refuses it:
    // the player goes on, and backs out if it gets nowhere)
    if (outcome.play && allowed(snapshot, *outcome.play))
      return outcome.play;
    if (outcome.roll && rollWaits)
      return roll;
  }
  ++stalls_;
  if (rollWaits)
    return roll;
  return snapshot.moves.empty() ? std::nullopt : std::optional<Action>(snapshot.moves.front());
}

SeatTablePadd::Chooser ScriptedSeat::chooser(std::uint64_t seed) {
  auto seat = std::make_shared<ScriptedSeat>(seed);
  return [seat](const SeatTable &table) { return seat->choose(table); };
}

} // namespace CosmicHex::NetPlay
