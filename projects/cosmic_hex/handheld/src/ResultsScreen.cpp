#include <CosmicHex/Handheld/CardsHeld.hpp>
#include <CosmicHex/Handheld/ResultsScreen.hpp>
#include <CosmicHex/Handheld/TopShows.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

std::array<int, ChoiceScreens::kResultRows.size()> resultRowsOf(const State &state, int player) {
  const PointSources s = pointSourcesOf(state, player);
  return {s.stations, s.colonies,  s.core + s.embargo + s.dominion,
          s.badges,   s.contracts, s.total()};
}

std::vector<int> hiddenChartersOf(const State &state, int player) {
  std::vector<int> hidden;
  for (const int card : state.player[static_cast<std::size_t>(player)].contracts)
    if (isCharter(card))
      hidden.push_back(card);
  return hidden;
}

void ResultsScreen::open(const State &state, const PlayerNames &names, double now,
                         Animations animations) {
  state_ = state;
  names_ = names;
  openedAt_ = now;
  rate_ = rateOf(animations);
  atOnce_ = animations == Animations::Off;
  focused_ = false;
  hidden_.clear();
  int most = 0;
  for (int p = 0; p < state.players; ++p) {
    const std::vector<int> charters = hiddenChartersOf(state, p);
    most = std::max(most, static_cast<int>(charters.size()));
    for (const int charter : charters)
      hidden_.push_back({p, charter});
  }
  chosen_ = hidden_.empty() ? -1 : 0;
  // (as drawResults lays it out: the cards' size, and where a touch finds
  // them; drawResults sizes the cards again if it must)
  mostHidden_ = most;
  headlineLines_ = static_cast<int>(ChoiceScreens::headlineToFit(width_, winLine()).lines.size());
  cards_.emplace(layout().cardWidth);
}

ChoiceScreens::ResultsLayout ResultsScreen::layout() const {
  return ChoiceScreens::resultsLayout(width_, height_, state_.players, mostHidden_, headlineLines_);
}

bool ResultsScreen::met(const Hidden &hidden) const {
  return contracts()[static_cast<std::size_t>(hidden.charter)].met(state_, hidden.player);
}

std::string ResultsScreen::winLine() const {
  return names_.winLine(state_.winners.empty() ? std::vector<int>{state_.winner} : state_.winners);
}

bool ResultsScreen::press(Key key) {
  if (key == Key::Confirm || key == Key::Back)
    return true;
  // (left and right: the hidden Charter before or after; up and down, or
  // none hidden: on Title, the only button)
  const auto count = static_cast<int>(hidden_.size());
  if ((key == Key::Left || key == Key::Right) && count > 0)
    chosen_ = (chosen_ + (key == Key::Right ? 1 : count - 1)) % count;
  else
    focused_ = true;
  return false;
}

bool ResultsScreen::touch(int x, int y) {
  const ChoiceScreens::ResultsLayout l = layout();
  std::array<int, kMaxPlayers> shown{};
  for (std::size_t i = 0; i < hidden_.size(); ++i) {
    const int player = hidden_[i].player;
    const auto count =
        std::ranges::count_if(hidden_, [&](const Hidden &h) { return h.player == player; });
    if (l.card(player, shown[static_cast<std::size_t>(player)]++, static_cast<int>(count))
            .contains(x, y)) {
      chosen_ = static_cast<int>(i);
      return false;
    }
  }
  return true;
}

float ResultsScreen::turned(std::size_t i, double now) const {
  if (atOnce_)
    return 1;
  const double starts = kSecondsBeforeTurning + static_cast<double>(i) * kSecondsBetweenCards;
  const double along = ((now - openedAt_) * rate_ - starts) / kSecondsTurnOver;
  return static_cast<float>(std::clamp(along, 0.0, 1.0));
}

bool ResultsScreen::moving(double now) const {
  return !hidden_.empty() && turned(hidden_.size() - 1, now) < 1;
}

void ResultsScreen::draw(ScratchPadd::Canvas &canvas, double now) {
  ChoiceScreens::ResultsLook look;
  look.headline = winLine();
  for (int p = 0; p < state_.players; ++p) {
    look.names.push_back(names_.shortOf(p));
    look.points.push_back(resultRowsOf(state_, p));
    look.won.push_back(std::ranges::find(state_.winners, p) != state_.winners.end() ||
                       p == state_.winner);
  }
  for (std::size_t i = 0; i < hidden_.size(); ++i)
    if (const auto card = cardOf(hidden_[i].charter))
      look.hidden.push_back({hidden_[i].player, *card, turned(i, now), met(hidden_[i])});
  look.chosen = chosen_;
  look.focused = focused_;
  if (!cards_)
    cards_.emplace(ChoiceScreens::resultsLayout(width_, height_, state_.players, 0).cardWidth);
  ChoiceScreens::drawResults(canvas, look, *cards_);
}

} // namespace CosmicHex::Handheld
