#include <CosmicHex/Handheld/TurnLog.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

namespace {

// The start's placing and the starting hands: not turns of the game
bool settingUp(Phase phase) {
  return phase == Phase::PlaceColony || phase == Phase::PlaceShip || phase == Phase::StartCardsDraw;
}

} // namespace

void TurnLog::record(const State &before, const Action &move, const State &after) {
  if (Game::isOver(before) || settingUp(before.phase))
    return;
  if (open_ && open_->player != before.turn)
    end(); // (a turn passed on without its end seen: closed as it stood)
  if (!open_)
    open_ = Turn{.player = before.turn, .round = before.round, .who = cast_.nameOf(before.turn)};
  if (const std::string deed = deedOf(before, move, cast_); !deed.empty()) {
    const auto same =
        std::find_if(deeds_.begin(), deeds_.end(), [&](const Deed &d) { return d.words == deed; });
    if (same != deeds_.end())
      ++same->times;
    else
      deeds_.push_back({deed});
  }
  if (after.turn != before.turn || Game::isOver(after))
    end();
}

void TurnLog::end() {
  if (!open_)
    return;
  std::string what;
  for (const Deed &deed : deeds_)
    what += (what.empty() ? "" : ", ") + deed.words +
            (deed.times > 1 ? " x" + std::to_string(deed.times) : std::string());
  open_->what = what.empty() ? "passed" : what;
  turns_.push_back(std::move(*open_));
  if (turns_.size() > kKept)
    turns_.erase(turns_.begin());
  open_.reset();
  deeds_.clear();
  ++ended_;
}

} // namespace CosmicHex::Handheld
