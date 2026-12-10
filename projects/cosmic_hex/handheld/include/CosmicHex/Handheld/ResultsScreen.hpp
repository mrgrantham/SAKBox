// ResultsScreen.hpp - the bottom screen once a game is won (the polish
// review's: the win went from the pieces straight back to the title, the
// scores and the hidden Charters never seen): who won, or who shared the
// win (PlayerNames::winLine); each player's points by where they came from
// (PointSources: stations, colonies, the titles, badges, Charters) in a
// column under their name, the winners' totals in amber; and the Charters
// each still held hidden, turned over one after another (CardFace's turn,
// as every card turned over), one chosen (the first at first) and said in
// words at the foot, whose, which and whether it was met (on a DS the cards
// are too small to read: the polish review's). ChoiceScreens::drawResults
// draws it; this keeps what it shows and when. A tap on a hidden Charter,
// or left and right, chooses it; another tap, A or B goes on to the title;
// up and down put the D-pad's focus on the Title button, which A then
// presses.
//
//   ResultsScreen results(256, 192);
//   results.open(state, names, now, Animations::Full);
//   results.draw(canvas, now);                  // while moving(now), each frame
//   if (results.press(ResultsScreen::Key::Confirm)) toTheTitle();
#pragma once

#include <CosmicHex/Handheld/ChoiceScreens.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>
#include <CosmicHex/Rules.hpp>

#include <ScratchPadd/Canvas/Canvas.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

// A player's points by the results' rows (ChoiceScreens::kResultRows: the
// sources, the titles together, then the total)
std::array<int, ChoiceScreens::kResultRows.size()> resultRowsOf(const State &state, int player);
// The Charters a player still holds hidden (the rules' ids), as held
std::vector<int> hiddenChartersOf(const State &state, int player);

class ResultsScreen {
public:
  ResultsScreen(int width, int height) : width_(width), height_(height) {}

  // The game just won, `now` (the app's clock, seconds): the Charters
  // start turning a moment later, one after another, at the Animations'
  // pace (Off: face up at once)
  void open(const State &state, const PlayerNames &names, double now, Animations animations);

  enum class Key { Up, Down, Left, Right, Confirm, Back };
  // A button: true to go on to the title (A, B); left and right choose a
  // hidden Charter, up and down focus Title
  bool press(Key key);
  // A touch at (x, y): on a hidden Charter, it's chosen; elsewhere, true to
  // go on to the title
  bool touch(int x, int y);
  // The hidden Charter chosen (hidden()'s; -1 when none are hidden)
  int chosen() const { return chosen_; }

  void draw(ScratchPadd::Canvas &canvas, double now);
  // Gone on from (to the title): its cards let go, their memory freed
  void close() { cards_.reset(); }
  // Whether it changes yet: cards still turning
  bool moving(double now) const;
  // When it opened (the app's clock)
  double openedAt() const { return openedAt_; }
  // How far hidden Charter `i` (hidden()'s) has turned over: 0 its back,
  // 1 its face
  float turned(std::size_t i, double now) const;
  // The Charters turned over, every player's in turn: whose, and which
  struct Hidden {
    int player;
    int charter;
  };
  const std::vector<Hidden> &hidden() const { return hidden_; }
  bool focused() const { return focused_; }

  // When the Charters start turning after the screen opens, and between one
  // starting and the next (each overlapping the last: Lasseter's
  // overlapping action)
  static constexpr double kSecondsBeforeTurning = 0.6, kSecondsBetweenCards = 0.25;

private:
  std::string winLine() const;
  // Whether a hidden Charter's goal was reached by the end
  bool met(const Hidden &hidden) const;
  int width_, height_;
  State state_;
  PlayerNames names_;
  std::vector<Hidden> hidden_;
  int chosen_ = -1;
  // (as drawResults lays it out: open's counts, for a touch)
  int mostHidden_ = 0, headlineLines_ = 1;
  ChoiceScreens::ResultsLayout layout() const;
  double openedAt_ = 0, rate_ = 1;
  bool atOnce_ = false; // (Animations Off)
  bool focused_ = false;
  std::optional<CardSprites> cards_; // (sized to the layout's cards, on open)
};

} // namespace CosmicHex::Handheld
