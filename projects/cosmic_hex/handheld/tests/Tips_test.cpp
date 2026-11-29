// The first-time tips (Tips): each taken once, none while off, all again
// once turned on again; kept on the card as words and read back; their
// moments found in the game's states; each note inside the touch panel on
// both consoles in their fonts, its words wrapped inside it
#include <CosmicHex/Handheld/Tips.hpp>

#include "TestTables.hpp"

#include <ScratchPadd/Scene/Font.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
namespace Scene = ScratchPadd::Scene;

namespace {
float silkscreenLine(float scale) { return Scene::Font::silkscreen().lineHeight(scale); }
float silkscreenWidth(std::string_view text, float scale) {
  return Scene::Font::silkscreen().width(text, scale);
}
float orbitronLine(float scale) { return Scene::Font::orbitron().lineHeight(scale); }
float orbitronWidth(std::string_view text, float scale) {
  return Scene::Font::orbitron().width(text, scale);
}

void writeOut(const ScratchPadd::Canvas &canvas, const std::string &name) {
  const char *dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (!dir)
    return;
  std::ofstream out(std::string(dir) + "/" + name, std::ios::binary);
  out << "P6\n" << canvas.width() << " " << canvas.height() << "\n255\n";
  for (const auto &c : canvas.pixels())
    out.put(static_cast<char>(c.r)).put(static_cast<char>(c.g)).put(static_cast<char>(c.b));
}
} // namespace

TEST(TipsTest, EachIsTakenOnceAndOffTakesNone) {
  Tips tips;
  EXPECT_TRUE(tips.on());
  EXPECT_TRUE(tips.take(Tip::Roll));
  EXPECT_FALSE(tips.take(Tip::Roll));
  EXPECT_TRUE(tips.seen(Tip::Roll));
  EXPECT_FALSE(tips.seen(Tip::Find));
  tips.setOn(false);
  EXPECT_FALSE(tips.take(Tip::Find));
  // (on again: every one back)
  tips.setOn(true);
  EXPECT_FALSE(tips.seen(Tip::Roll));
  EXPECT_TRUE(tips.take(Tip::Roll));
  EXPECT_TRUE(tips.take(Tip::Find));
}

TEST(TipsTest, KeptOnTheCardAsWords) {
  Tips tips;
  EXPECT_EQ(tips.word(), "On");
  tips.take(Tip::Roll);
  tips.take(Tip::Card);
  EXPECT_EQ(tips.word(), "On roll card");
  EXPECT_EQ(Tips::from(tips.word()), tips);
  Tips off;
  off.setOn(false);
  EXPECT_EQ(off.word(), "Off");
  EXPECT_EQ(Tips::from("Off"), off);
  EXPECT_EQ(Tips::from("anything"), Tips{});
  EXPECT_EQ(Tips::from(""), Tips{});
  const Tips partly = Tips::from("On build trade find");
  EXPECT_TRUE(partly.seen(Tip::Build) && partly.seen(Tip::Trade) && partly.seen(Tip::Find));
  EXPECT_FALSE(partly.seen(Tip::Roll) || partly.seen(Tip::Card));
}

// Your roll waiting, something to build on your move, a find turned over
// and a card played are the moments; nobody's move with nothing played is
// none
TEST(TipsTest, TheirMomentsInTheGamesStates) {
  const State main = TestTables::atFirstMain();
  TableSnapshot snapshot = TestTables::snapshotWith(main);
  EXPECT_TRUE(tipMoments(snapshot, false).empty());
  EXPECT_EQ(tipMoments(snapshot, true), std::vector{Tip::Roll});
  snapshot.yourMove = true;
  snapshot.moves = {Action{.kind = Action::Kind::BuildShip}, Action{.kind = Action::Kind::EndTurn}};
  EXPECT_EQ(tipMoments(snapshot, false), std::vector{Tip::Build});
  snapshot.moves = {Action{.kind = Action::Kind::EndTurn}};
  EXPECT_TRUE(tipMoments(snapshot, false).empty());
  snapshot = TestTables::snapshotWith(
      main, {{.player = 2, .action = {.kind = Action::Kind::RevealFind}},
             {.player = 1, .action = {.kind = Action::Kind::PlayEnforcer}}});
  EXPECT_EQ(tipMoments(snapshot, false), (std::vector{Tip::Find, Tip::Card}));
}

// Each note inside the touch panel and under its top buttons, its words
// inside it, on a DS in Silkscreen and a 3DS in Orbitron; drawn out
TEST(TipsTest, EachNoteFitsTheTouchPanel) {
  struct Screen {
    std::string_view name;
    int width, height;
    TextMeasure measure;
    const Scene::Font &font;
  };
  for (const Screen &screen :
       {Screen{"ds", 256, 192, {silkscreenLine, silkscreenWidth}, Scene::Font::silkscreen()},
        Screen{"3ds", 320, 240, {orbitronLine, orbitronWidth}, Scene::Font::orbitron()}})
    for (const Tip tip : kTips) {
      const TipLayout l = tipLayout(tip, screen.width, screen.height, screen.measure);
      EXPECT_GE(l.x, 0);
      EXPECT_LE(l.x + l.w, static_cast<float>(screen.width));
      EXPECT_GE(l.y, 26.0f * static_cast<float>(screen.width) / 256 - 1);
      EXPECT_LE(l.y + l.h, static_cast<float>(screen.height) * 0.75f) << nameOf(tip);
      EXPECT_LE(l.lines.size(), 3u) << nameOf(tip); // (short)
      for (const std::string &line : l.lines)
        EXPECT_LE(screen.measure.width(line, 1), l.w - 8) << line;
      EXPECT_GT(l.closeMiddle, l.linesTop);
      ScratchPadd::Canvas canvas(screen.width, screen.height);
      canvas.useFont(screen.font);
      canvas.clear({24, 34, 55, 255});
      drawTip(canvas, tip, screen.measure);
      writeOut(canvas, "tip_" + std::string(screen.name) + "_" + std::string(nameOf(tip)) + ".ppm");
    }
}
