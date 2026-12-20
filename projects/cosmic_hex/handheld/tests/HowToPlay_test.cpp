// How to play (HowToPlay): its pages say the game's own numbers, page by
// the D-pad, A and touches (Done and Back to the title), and every page
// lays out above the foot on a DS in Silkscreen and a 3DS in Orbitron,
// each line beside its picture; pictures written out to look at
#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/HowToPlay.hpp>

#include <ScratchPadd/Scene/Font.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using TestPictures::writeOut;
namespace Scene = ScratchPadd::Scene;
using Key = HowToPlay::Key;
using Outcome = HowToPlay::Outcome;

namespace {

float silkscreenLine(float scale) { return Scene::Font::silkscreen().lineHeight(scale); }
float silkscreenWidth(std::string_view text, float scale) {
  return Scene::Font::silkscreen().width(text, scale);
}
float orbitronLine(float scale) { return Scene::Font::orbitron().lineHeight(scale); }
float orbitronWidth(std::string_view text, float scale) {
  return Scene::Font::orbitron().width(text, scale);
}

struct Screen {
  std::string_view name;
  int width, height;
  TextMeasure measure;
  const Scene::Font &font;
};
const Screen kDs{"ds", 256, 192, {silkscreenLine, silkscreenWidth}, Scene::Font::silkscreen()};
const Screen k3ds{"3ds", 320, 240, {orbitronLine, orbitronWidth}, Scene::Font::orbitron()};

Settings agreed() { return agreedRules(boardChoices(4).front().board, 4); }
// (the start's page at its longest: the start move with its boost)
Settings withStartMove() {
  Settings settings = agreed();
  settings.startMove = true;
  settings.firstRoundBoost = true;
  return settings;
}

std::string allWords(const HowToPlay::Page &page) {
  std::string words = page.title;
  for (const HowToPlay::Line &line : page.lines)
    words += " | " + line.words;
  return words;
}

} // namespace

// The goal, how points are made, a turn's steps, finds and the blockade,
// with the game's numbers (four players' 12 to win, three's 10)
TEST(HowToPlayTest, ThePagesSayTheGamesOwnNumbers) {
  const auto pages = HowToPlay::pagesFor(agreed());
  ASSERT_GE(pages.size(), 5u);
  EXPECT_EQ(pages.front().title, "The goal");
  EXPECT_NE(allWords(pages.front()).find("First to 12 points wins"), std::string::npos);
  EXPECT_TRUE(pages.front().lines.back().stands);
  std::string everything;
  for (const HowToPlay::Page &page : pages)
    everything += allWords(page) + "\n";
  for (const std::string_view said :
       {"Station: 1 point", "Colony: 2 points", "Galactic Embargo: 2 points", "Badges", "Charters",
        "Roll", "Trade", "Build", "Play one action card", "End your turn", "Salvage: 2",
        "Ancient ruins: 2 badges", "Alien outpost: trade 3", "Pirate hideout", "Roll a 7",
        "over 7 cards"})
    EXPECT_NE(everything.find(said), std::string::npos) << said;
  // (no title the agreed rules leave out)
  EXPECT_EQ(everything.find("Core Control"), std::string::npos);
  const auto three = HowToPlay::pagesFor(agreedRules(boardChoices(3).front().board, 3));
  EXPECT_NE(allWords(three.front()).find("First to 10 points"), std::string::npos);
}

// The start's page says the start the settings play: the ships' order,
// where they go, and the start move with its boost (Settings::startMove)
TEST(HowToPlayTest, TheStartsPageSaysTheStartPlayed) {
  const auto startWords = [](const Settings &settings) {
    for (const HowToPlay::Page &page : HowToPlay::pagesFor(settings))
      if (page.title == "The start")
        return allWords(page);
    return std::string();
  };
  // (the agreed start: the ships in turn order, each moving at once, with
  // no boost the first round)
  const std::string agreedStart = startWords(agreed());
  for (const std::string_view said :
       {"dealt 3 cards", "picks a home", "in turn order, a ship", "touching no planet",
        "turns over", "moves at once: up to 2 edges"})
    EXPECT_NE(agreedStart.find(said), std::string::npos) << said;
  EXPECT_EQ(agreedStart.find("more for a fuel"), std::string::npos);
  Settings moving = agreed();
  moving.firstRoundBoost = true;
  EXPECT_NE(startWords(moving).find("1 more for a fuel"), std::string::npos);
  Settings waiting = agreed();
  waiting.startMove = false;
  waiting.startShipsInReverse = true;
  const std::string waited = startWords(waiting);
  EXPECT_NE(waited.find("reverse order"), std::string::npos) << waited;
  EXPECT_EQ(waited.find("moves at once"), std::string::npos) << waited;
  EXPECT_TRUE(startWords(Settings{}).empty()); // (on hexes: no placing)
}

// Right, A and touches on the page's right half go on; left, < and the
// left half go back; Done on the last page and Back (B, its button) to the
// title
TEST(HowToPlayTest, PagedByTheButtonsAndTouches) {
  HowToPlay how(256, 192);
  how.open(agreed());
  EXPECT_EQ(how.page(), 0);
  EXPECT_EQ(how.press(Key::Left), Outcome::None);
  EXPECT_EQ(how.page(), 0);
  how.press(Key::Right);
  EXPECT_EQ(how.page(), 1);
  EXPECT_EQ(how.press(Key::Confirm), Outcome::None);
  EXPECT_EQ(how.page(), 2);
  EXPECT_EQ(how.touch(40, 80), Outcome::None); // (the left half)
  EXPECT_EQ(how.page(), 1);
  EXPECT_EQ(how.touch(200, 80), Outcome::None); // (the right half)
  EXPECT_EQ(how.page(), 2);
  const FootButtons::Area previous = FootButtons::middleArea(256);
  how.touch(static_cast<int>(previous.x + 4), static_cast<int>(previous.y + 4));
  EXPECT_EQ(how.page(), 1);
  while (how.page() + 1 < how.pages())
    EXPECT_EQ(how.press(Key::Right), Outcome::None);
  how.press(Key::Right); // (no further)
  EXPECT_EQ(how.page(), how.pages() - 1);
  const FootButtons::Area done = FootButtons::goArea(256);
  EXPECT_EQ(how.touch(static_cast<int>(done.x + 4), static_cast<int>(done.y + 4)), Outcome::Back);
  EXPECT_EQ(how.press(Key::Confirm), Outcome::Back);
  how.open(agreed()); // (from the first page again)
  EXPECT_EQ(how.page(), 0);
  EXPECT_EQ(how.press(Key::Back), Outcome::Back);
  const FootButtons::Area back = FootButtons::backArea(256);
  EXPECT_EQ(how.touch(static_cast<int>(back.x + 4), static_cast<int>(back.y + 4)), Outcome::Back);
}

class HowToPlayLayoutTest : public testing::TestWithParam<Screen> {};

// Every page on each console's screen in its font: the heading, then each
// line's picture and words in order, inside the screen, above the foot's
// buttons, apart; written out as pictures
TEST_P(HowToPlayLayoutTest, EveryPageFitsAboveTheFoot) {
  const Screen &screen = GetParam();
  auto pages = HowToPlay::pagesFor(agreed());
  for (const HowToPlay::Page &page : HowToPlay::pagesFor(withStartMove()))
    if (page.title == "The start")
      pages.push_back(page);
  const float foot = FootButtons::backArea(screen.width).y;
  for (std::size_t p = 0; p < pages.size(); ++p) {
    const HowToPlay::Layout l =
        HowToPlay::layOut(pages[p], screen.width, screen.height, screen.measure);
    ASSERT_EQ(l.rows.size(), pages[p].lines.size());
    EXPECT_LE(l.bottom, foot) << pages[p].title;
    float below = l.titleMiddle + screen.measure.lineHeight(l.titleScale) / 2;
    for (std::size_t r = 0; r < l.rows.size(); ++r) {
      const HowToPlay::Row &row = l.rows[r];
      const bool pictured = pages[p].lines[r].picture.kind != HowToPlay::Picture::Kind::None;
      const float wordsBottom =
          row.wordsTop + static_cast<float>(row.words.size()) * (l.lineHeight + l.lineGap);
      const float top = pictured ? std::min(row.picture.y, row.wordsTop) : row.wordsTop;
      EXPECT_GE(top, below) << pages[p].title << " line " << r;
      EXPECT_LE(row.words.size(), 2u) << pages[p].lines[r].words; // (short and plain)
      for (const std::string &words : row.words)
        EXPECT_LE(row.wordsLeft + screen.measure.width(words, 1), static_cast<float>(screen.width))
            << words;
      if (pictured) {
        EXPECT_GE(row.wordsLeft, row.picture.x + row.picture.w) << pages[p].title;
      }
      below = std::max(wordsBottom, pictured ? row.picture.y + row.picture.h : 0.0f);
    }
  }
  HowToPlay how(screen.width, screen.height);
  how.open(agreed());
  ScratchPadd::Canvas canvas(screen.width, screen.height);
  canvas.useFont(screen.font);
  for (int p = 0; p < how.pages(); ++p) {
    how.draw(canvas, screen.measure);
    writeOut(canvas,
             "how_to_play_" + std::string(screen.name) + "_" + std::to_string(p + 1) + ".ppm");
    // (Next, or Done, green at the foot's right)
    const FootButtons::Area next = FootButtons::goArea(screen.width);
    const auto green =
        canvas.at(static_cast<int>(next.x + 3), static_cast<int>(next.y + next.height / 2));
    EXPECT_GT(green.g, green.r);
    how.press(Key::Right);
  }
}

INSTANTIATE_TEST_SUITE_P(Screens, HowToPlayLayoutTest, testing::Values(kDs, k3ds),
                         [](const auto &info) { return std::string(info.param.name); });

// The map's pieces drawn as the map draws them, in your colour: a station
// its box, a colony taller, its roof narrower than its body (the board's
// pieces from the side, BoardPicture::standing)
TEST(HowToPlayTest, ThePiecesAreTheMapsOwn) {
  HowToPlay how(256, 192);
  how.open(agreed());
  ScratchPadd::Canvas canvas(256, 192);
  how.draw(canvas); // (the goal: a ship, a station, a colony)
  const HowToPlay::Layout l = HowToPlay::layOut(how.shown(), 256, 192);
  struct Extent {
    int top = -1, foot = -1, topWide = 0, footWide = 0;
  };
  const auto extentIn = [&](const ChoiceScreens::Box &box) {
    Extent e;
    for (int y = static_cast<int>(box.y) - 4; y < static_cast<int>(box.y + box.h) + 4; ++y) {
      int wide = 0;
      for (int x = static_cast<int>(box.x); x < static_cast<int>(box.x + box.w); ++x)
        wide += canvas.at(x, y) == BoardColours::ofPlayer(0) ? 1 : 0;
      if (wide == 0)
        continue;
      if (e.top < 0)
        e.top = y, e.topWide = wide;
      e.foot = y, e.footWide = wide;
    }
    return e;
  };
  const Extent station = extentIn(l.rows[1].picture), colony = extentIn(l.rows[2].picture);
  ASSERT_GE(station.top, 0);
  ASSERT_GE(colony.top, 0);
  EXPECT_EQ(station.topWide, station.footWide);
  EXPECT_LT(colony.topWide, colony.footWide);
  EXPECT_GT(colony.foot - colony.top, station.foot - station.top);
}
