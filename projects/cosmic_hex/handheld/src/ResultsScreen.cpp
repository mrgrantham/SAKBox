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
  // (the cards' size as the layout has them: drawResults sizes them again
  // if it must)
  const auto headline = ChoiceScreens::headlineToFit(width_, winLine());
  cards_.emplace(ChoiceScreens::resultsLayout(width_, height_, state.players, most,
                                              static_cast<int>(headline.lines.size()))
                     .cardWidth);
}

std::string ResultsScreen::winLine() const {
  return names_.winLine(state_.winners.empty() ? std::vector<int>{state_.winner} : state_.winners);
}

bool ResultsScreen::press(Key key) {
  if (key == Key::Confirm || key == Key::Back)
    return true;
  focused_ = true; // (the D-pad: on Title, the only button)
  return false;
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
      look.hidden.push_back({hidden_[i].player, *card, turned(i, now)});
  look.focused = focused_;
  if (!cards_)
    cards_.emplace(ChoiceScreens::resultsLayout(width_, height_, state_.players, 0).cardWidth);
  ChoiceScreens::drawResults(canvas, look, *cards_);
}

} // namespace CosmicHex::Handheld
