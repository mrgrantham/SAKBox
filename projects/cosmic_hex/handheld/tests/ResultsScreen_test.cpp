// The results once a game is won (ResultsScreen, drawn by
// ChoiceScreens::drawResults): each player's points by where they came
// from, adding up to their points; the hidden Charters turned over one after
// another (at once with animations off); one chosen and said in words; A,
// B or a tap on to the title, the D-pad on Title; laid out inside the screen on a DS and a 3DS, and
// written out as pictures to look at
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardsHeld.hpp>
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/ResultsScreen.hpp>
#include <CosmicHex/Handheld/TopShows.hpp>

#include "TestTables.hpp"

#include <gtest/gtest.h>

#include <ScratchPadd/Scene/Font.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using Key = ResultsScreen::Key;

namespace {

void writeOut(const Canvas &canvas, const std::string &name) {
  const char *dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (!dir)
    return;
  std::ofstream out(std::string(dir) + "/" + name, std::ios::binary);
  out << "P6\n" << canvas.width() << " " << canvas.height() << "\n255\n";
  for (const auto &c : canvas.pixels())
    out.put(static_cast<char>(c.r)).put(static_cast<char>(c.g)).put(static_cast<char>(c.b));
}

// A short game of bots played to its win (to 7 points), then each of two
// players given a Charter or two to hold hidden (those with drawings:
// the deck's)
State aWonGame() {
  TableSettings settings{.botIterations = 4, .seed = 7};
  settings.winPoints = 7;
  TableGame game(settings);
  for (int guard = 0; guard < 20000 && !game.over(); ++guard)
    game.step();
  State state = game.state();
  std::vector<int> charters;
  for (int id = 0; id < static_cast<int>(contracts().size()); ++id)
    if (isCharter(id) && cardOf(id))
      charters.push_back(id);
  state.player[0].contracts.clear();
  state.player[2].contracts = {kEnforcerCard};
  state.player[1].contracts = {charters.front(), kEnforcerCard};
  state.player[3].contracts = {charters.back(), charters.front()};
  return state;
}

PlayerNames names() { return PlayerNames::forGame(4, 0, "James", 5); }

} // namespace

TEST(ResultsScreenTest, EachPlayersPointsByWhereTheyCameFrom) {
  const State state = aWonGame();
  ASSERT_TRUE(Game::isOver(state));
  for (int p = 0; p < state.players; ++p) {
    const auto rows = resultRowsOf(state, p);
    int sources = 0;
    for (std::size_t r = 0; r + 1 < rows.size(); ++r)
      sources += rows[r];
    EXPECT_EQ(sources, rows.back()) << "player " << p;
    EXPECT_EQ(rows.back(), points(state, p)) << "player " << p;
  }
  // (only Charters are turned over: an Enforcer stays a card in hand)
  EXPECT_EQ(hiddenChartersOf(state, 1).size(), 1u);
  EXPECT_EQ(hiddenChartersOf(state, 3).size(), 2u);
  EXPECT_TRUE(hiddenChartersOf(state, 0).empty());
}

// The hidden Charters turn over one after another, each overlapping the
// last, at the Animations' pace; with animations off, face up at once
TEST(ResultsScreenTest, TheHiddenChartersTurnOverOneAfterAnother) {
  const State state = aWonGame();
  ResultsScreen results(256, 192);
  results.open(state, names(), 10, Animations::Full);
  ASSERT_EQ(results.hidden().size(), 3u);
  EXPECT_EQ(results.hidden()[0].player, 1);
  EXPECT_EQ(results.hidden()[2].player, 3);
  EXPECT_EQ(results.turned(0, 10), 0); // (backs up as it opens)
  EXPECT_TRUE(results.moving(10));
  const double first = 10 + ResultsScreen::kSecondsBeforeTurning;
  EXPECT_GT(results.turned(0, first + kSecondsTurnOver / 2), 0);
  EXPECT_EQ(results.turned(1, first + kSecondsTurnOver / 2), 0);
  // (the next starts before the last has quite finished)
  EXPECT_LT(ResultsScreen::kSecondsBetweenCards, kSecondsTurnOver);
  EXPECT_GT(results.turned(1, first + ResultsScreen::kSecondsBetweenCards + 0.01), 0);
  EXPECT_LT(results.turned(0, first + ResultsScreen::kSecondsBetweenCards + 0.01), 1);
  const double done = first + 2 * ResultsScreen::kSecondsBetweenCards + kSecondsTurnOver;
  for (std::size_t i = 0; i < 3; ++i)
    EXPECT_EQ(results.turned(i, done), 1);
  EXPECT_FALSE(results.moving(done));
  // (Quick: twice as fast)
  results.open(state, names(), 10, Animations::Quick);
  EXPECT_EQ(results.turned(2, 10 + (done - 10) / 2), 1);
  // (Off: there at once)
  results.open(state, names(), 10, Animations::Off);
  EXPECT_EQ(results.turned(2, 10), 1);
  EXPECT_FALSE(results.moving(10));
}

// The win's line big where it fits; a shared win's long names wrapped at
// the rows' size, every line inside the screen
TEST(ResultsScreenTest, TheWinsLineFitsAcross) {
  for (const int w : {256, 320}) {
    const auto shortLine = ChoiceScreens::headlineToFit(w, "Vega wins!");
    EXPECT_EQ(shortLine.lines.size(), 1u);
    const auto shared =
        ChoiceScreens::headlineToFit(w, "You share the win with Altair, Juno and Cygnus!");
    EXPECT_EQ(shared.scale, 1);
    for (const std::string &line : shared.lines)
      EXPECT_LE(ScratchPadd::Scene::Overlay::textWidth(line), static_cast<float>(w));
    EXPECT_GT(ChoiceScreens::resultsLayout(w, w * 3 / 4, 4, 1, 2).rows.front().top,
              ChoiceScreens::resultsLayout(w, w * 3 / 4, 4, 1, 1).rows.front().top);
  }
}

TEST(ResultsScreenTest, AOrBGoesOnAndTheDPadFocusesTitle) {
  ResultsScreen results(256, 192);
  results.open(aWonGame(), names(), 0, Animations::Full);
  EXPECT_FALSE(results.focused());
  EXPECT_FALSE(results.press(Key::Down));
  EXPECT_TRUE(results.focused());
  EXPECT_FALSE(results.press(Key::Left));
  EXPECT_TRUE(results.press(Key::Confirm));
  EXPECT_TRUE(results.press(Key::Back));
}

// A hidden Charter chosen, the first at first, by left and right (round
// again) or a touch on it, is said in words at the foot (the polish
// review's: on a DS the cards are too small to read): whose, which, and
// whether it was met, fitting beside Title on both consoles in their fonts;
// a touch elsewhere goes on
TEST(ResultsScreenTest, AHiddenCharterIsChosenAndSaidInWords) {
  const State state = aWonGame();
  ResultsScreen results(256, 192);
  results.open(state, names(), 0, Animations::Off);
  ASSERT_EQ(results.hidden().size(), 3u);
  EXPECT_EQ(results.chosen(), 0);
  EXPECT_FALSE(results.press(Key::Right));
  EXPECT_EQ(results.chosen(), 1);
  results.press(Key::Left);
  results.press(Key::Left);
  EXPECT_EQ(results.chosen(), 2); // (round again)
  EXPECT_FALSE(results.focused());
  // (player 3's second card, where drawResults puts it)
  const std::vector<int> winners =
      state.winners.empty() ? std::vector<int>{state.winner} : state.winners;
  const auto headline = ChoiceScreens::headlineToFit(256, names().winLine(winners));
  const ChoiceScreens::Box card =
      ChoiceScreens::resultsLayout(256, 192, 4, 2, static_cast<int>(headline.lines.size()))
          .card(3, 1, 2);
  results.press(Key::Right);
  EXPECT_FALSE(
      results.touch(static_cast<int>(card.x + card.w / 2), static_cast<int>(card.y + card.h / 2)));
  EXPECT_EQ(results.chosen(), 2);
  EXPECT_TRUE(results.touch(4, 4)); // (elsewhere: on)
  // Its words: the name without "Charter: ", met or not
  const Art::Card first = *cardOf(results.hidden()[0].charter);
  const std::string name(Art::wordsOf(first).title.substr(std::string_view("Charter: ").size()));
  EXPECT_EQ(ChoiceScreens::hiddenWords({1, first, 1, true}).name, name);
  EXPECT_EQ(ChoiceScreens::hiddenWords({1, first, 1, true}).met, ", met");
  EXPECT_EQ(ChoiceScreens::hiddenWords({1, first, 1, false}).met, ", not met");
  // Every Charter's line fits beside Title, with the longest short name
  namespace Scene = ScratchPadd::Scene;
  const auto silkscreen = [](std::string_view text) {
    return Scene::Font::silkscreen().width(text);
  };
  const auto platform = [](std::string_view text) { return Scene::Overlay::textWidth(text); };
  using Width = float (*)(std::string_view);
  for (const auto &[w, width] :
       {std::pair{256, Width{silkscreen}}, std::pair{320, Width{platform}}})
    for (int id = 0; id < static_cast<int>(contracts().size()); ++id)
      if (const auto charter = cardOf(id); isCharter(id) && charter) {
        const ChoiceScreens::HiddenWords words =
            ChoiceScreens::hiddenWords({0, *charter, 1, false});
        const std::string line = "Cygnus: " + std::string(words.name) + std::string(words.met);
        EXPECT_LE(6.0f * static_cast<float>(w) / 256 + width(line), FootButtons::goArea(w).x)
            << line;
      }
}

// Laid out inside the screen on both consoles: the columns across it, the
// cards between the rows and the foot's Title, side by side in their
// player's column; pictures written out mid-turn and done
TEST(ResultsScreenTest, LaidOutInsideTheScreenOnEachConsole) {
  const State state = aWonGame();
  for (const auto [w, h] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const ChoiceScreens::ResultsLayout l = ChoiceScreens::resultsLayout(w, h, 4, 2);
    EXPECT_LE(l.columnLeft + 4 * l.columnWidth, static_cast<float>(w));
    EXPECT_GT(l.rows.front().top, l.names.bottom);
    EXPECT_GT(l.cardsTop, l.rows.back().bottom);
    EXPECT_EQ(l.cardHeight, CardFace::heightOf(l.cardWidth));
    EXPECT_LE(l.cardsTop + static_cast<float>(l.cardHeight), FootButtons::goArea(w).y);
    EXPECT_GE(l.cardWidth, 12 * w / 256); // (big enough to tell a card)
    for (int p = 0; p < 4; ++p) {
      const ChoiceScreens::Box first = l.card(p, 0, 2), second = l.card(p, 1, 2);
      EXPECT_GE(first.x, l.columnLeft + static_cast<float>(p) * l.columnWidth);
      EXPECT_LE(second.x + second.w, l.columnLeft + static_cast<float>(p + 1) * l.columnWidth);
      EXPECT_GT(second.x, first.x + first.w); // (apart)
    }
    ResultsScreen results(w, h);
    results.open(state, names(), 0, Animations::Full);
    Canvas canvas(w, h);
    results.draw(canvas, ResultsScreen::kSecondsBeforeTurning + 0.2);
    writeOut(canvas, "results_turning_" + std::to_string(w) + ".ppm");
    results.press(Key::Down);
    results.draw(canvas, 10);
    writeOut(canvas, "results_" + std::to_string(w) + ".ppm");
    // (Title, green, at the foot's right)
    const FootButtons::Area title = FootButtons::goArea(w);
    const auto green = canvas.at(static_cast<int>(title.x + title.width / 2),
                                 static_cast<int>(title.y + title.height / 2));
    EXPECT_GT(green.g, green.r);
  }
}
