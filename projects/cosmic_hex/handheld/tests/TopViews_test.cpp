// Every view over the board drawn through its whole timeline on a real
// renderer (the Mac's): none may crash or draw outside what it's given, at
// any moment from before it starts to after it ends
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PlanetFlourish.hpp>
#include <CosmicHex/Handheld/PointsBars.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>
#include <CosmicHex/Handheld/TopViews.hpp>

#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardsHeld.hpp>
#include <ExpectedCapabilities/ExpectedCapabilities.hpp>
#include <ScratchPadd/Banner/Banner.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/Scene/Desktop/Desktop.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Font.hpp>
#include <ScratchPadd/Scene/Primitives.hpp>
#include <ScratchPadd/Scene/TextWrap.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
namespace Scene = ScratchPadd::Scene;

namespace {

class TopViewsTest : public testing::Test {
protected:
  void SetUp() override {
    if (!display.isOpen())
      SKIP_OR_FAIL_WITHOUT("display", "no window to draw in: " + display.error());
    renderer.emplace(display);
    const auto square = Scene::MeshBuilder().quad({0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {});
    pictures.pictureSquare = pictures.backSquare = renderer->load(square.data());
    pictures.hexTile = pictures.numberChip =
        renderer->load(Scene::MeshBuilder().box({}, {1, 0.1f, 1}).data());
    camera.eye = {0, 12, 9};
    camera.target = {0, 0, 0};
  }
  // `draw` in a frame at each of `times`
  void frames(const std::vector<double> &times, const std::function<void(const TopFrame &)> &draw) {
    for (const double now : times) {
      renderer->beginFrame(camera, {});
      const TopFrame frame{*renderer, renderer->overlay(),  camera,   256,
                           192,       StageLayout::Console, pictures, names,
                           now};
      draw(frame);
      renderer->endFrame();
    }
  }
  static std::vector<double> every(double from, double to, double step = 0.05) {
    std::vector<double> times;
    for (double t = from; t <= to; t += step)
      times.push_back(t);
    return times;
  }

  Scene::Display display{256, 192, "TopViews_test", false};
  std::optional<Scene::Renderer> renderer;
  TopPictures pictures;
  Scene::Camera camera;
  PlayerNames names = PlayerNames::forGame(4, 0, "James", 1);
  ScratchPadd::PictureSlot noCloseUp;
  State state = newGame(4, agreedRules(boardR3()));
};

bool hasText(const Scene::Overlay &overlay, std::string_view words) {
  return std::ranges::any_of(overlay.texts(),
                             [&](const Scene::Overlay::Text &t) { return t.text == words; });
}
const Scene::Overlay::Text *textOf(const Scene::Overlay &overlay, std::string_view words) {
  const auto found = std::ranges::find_if(
      overlay.texts(), [&](const Scene::Overlay::Text &t) { return t.text == words; });
  return found == overlay.texts().end() ? nullptr : &*found;
}

} // namespace

// The HUD: each row's initials (in its player's colour) left of its dashes
// and its points right of them, your row marked by an arrow (the user's
// review: colour alone said whose row it was, and a score was counted);
// the last move on its own dark band (it was drawn over the pieces)
TEST_F(TopViewsTest, TheHudNamesEachRowAndItsPoints) {
  frames({0}, [&](const TopFrame &f) {
    drawHud(f, state, {.names = &names, .lastMove = "Lyra builds a station."});
    for (int p = 0; p < state.players; ++p) {
      const Scene::Overlay::Text *initials = textOf(f.overlay, names.initialsOf(p));
      ASSERT_NE(initials, nullptr) << p;
      EXPECT_EQ(initials->colour, BoardColours::ofPlayer(p));
      const PointsBars::Row row = PointsBars::rowOf(p, f.width, state.settings.winPoints);
      EXPECT_LT(initials->x, row.left);
      EXPECT_NEAR(initials->y + Scene::Overlay::lineHeight() / 2, row.middleY(), 3);
    }
    EXPECT_TRUE(hasText(f.overlay, "0")); // (no points yet)
    // (your row's arrow: a triangle left of your initials, on your row)
    const PointsBars::Row yours = PointsBars::rowOf(0, f.width, state.settings.winPoints);
    const auto &v = f.overlay.triangles();
    bool arrow = false;
    for (std::size_t i = 0; i + 2 < v.size(); i += 3)
      arrow = arrow || (v[i].x < yours.left - 4 && std::abs(v[i + 1].y - yours.middleY()) < 0.5f &&
                        v[i].colour == Palette::kWords);
    EXPECT_TRUE(arrow);
    // (the last move over a band of its own across the foot)
    const Scene::Overlay::Text *line = textOf(f.overlay, "Lyra builds a station.");
    ASSERT_NE(line, nullptr);
    EXPECT_GE(line->y, lastMoveBandTop(f.height));
    bool band = false;
    for (std::size_t i = 0; i + 2 < v.size(); i += 3)
      band = band || (v[i].colour.a == kBandAlpha && std::min({v[i].y, v[i + 1].y, v[i + 2].y}) <=
                                                         lastMoveBandTop(f.height) + 0.01f);
    EXPECT_TRUE(band);
  });
}

namespace {
// The overlay as a picture (each triangle filled, see-through by its
// alpha, then the words), over space with a few bright shapes for the
// board's pieces, for a person to look at: written as `name` into the
// test's outputs
void overlayPicture(const Scene::Overlay &overlay, int width, int height, const std::string &name) {
  const char *dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (!dir)
    return;
  ScratchPadd::Canvas canvas(width, height);
  canvas.clear(Palette::kSpace);
  for (int i = 0; i < 9; ++i) // (pieces where the last move's band goes)
    canvas.fillRect(10 + static_cast<float>(i * width) / 9, static_cast<float>(height - 20), 12, 14,
                    Palette::player(i % 4));
  const auto &v = overlay.triangles();
  for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
    const auto edge = [](const Scene::Overlay::Vertex &a, const Scene::Overlay::Vertex &b, float x,
                         float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); };
    const float left = std::min({v[i].x, v[i + 1].x, v[i + 2].x}),
                right = std::max({v[i].x, v[i + 1].x, v[i + 2].x}),
                top = std::min({v[i].y, v[i + 1].y, v[i + 2].y}),
                bottom = std::max({v[i].y, v[i + 1].y, v[i + 2].y});
    for (int y = std::max(0, static_cast<int>(top));
         y < std::min(height, static_cast<int>(bottom) + 1); ++y)
      for (int x = std::max(0, static_cast<int>(left));
           x < std::min(width, static_cast<int>(right) + 1); ++x) {
        const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
        const float a = edge(v[i], v[i + 1], px, py), b = edge(v[i + 1], v[i + 2], px, py),
                    c = edge(v[i + 2], v[i], px, py);
        if ((a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0))
          canvas.blendRect(static_cast<float>(x), static_cast<float>(y), 1, 1, v[i].colour,
                           static_cast<float>(v[i].colour.a) / 255);
      }
  }
  for (const Scene::Overlay::Text &t : overlay.texts())
    canvas.text(t.x, t.y, t.text, t.colour, t.scale);
  TestPictures::writeOut(canvas, name);
}
} // namespace

// Pictures of the HUD on both consoles' top screens (in each one's font),
// for a person to look at: mid-game, the final round, and half faded
TEST_F(TopViewsTest, HudPictures) {
  State mid = state;
  mid.round = 7;
  mid.turn = 2;
  mid.player[0].badges = 2;
  for (int p = 0; p < mid.players; ++p) // (points: a station each, more for some)
    for (int s = 0; s < 1 + p; ++s)
      mid.stations.push_back({.owner = p});
  State last = mid;
  last.finalRound = true;
  const std::string move = "Vega steals 1 water from you.";
  for (const auto &[width, height, tag] :
       {std::tuple{256, 192, "ds"}, std::tuple{400, 240, "3ds"}}) {
    const TestPictures::AsConsole asConsole(width);
    const auto picture = [&](const State &s, float shown, const std::string &name,
                             std::optional<HudTurnLine> line = std::nullopt) {
      renderer->beginFrame(camera, {});
      const TopFrame f{*renderer,
                       renderer->overlay(),
                       camera,
                       static_cast<float>(width),
                       static_cast<float>(height),
                       StageLayout::Console,
                       pictures,
                       names,
                       0};
      drawHud(f, s, {.names = &names, .lastMove = move, .turnLine = line, .shown = shown});
      overlayPicture(f.overlay, width, height, std::string("hud_") + tag + "_" + name + ".ppm");
      renderer->endFrame();
    };
    picture(mid, 1, "mid");
    picture(last, 1, "final");
    picture(mid, 0.5f, "fading");
    picture(mid, 1, "turn_line",
            HudTurnLine{.player = 1,
                        .who = "Vega",
                        .what = "built a station, traded 4 fuel for 1 water, moved a ship x2"});
  }
}

// Pictures of another player's panel on both consoles' top screens, for a
// person to look at: their stations and colonies as the map draws them
TEST_F(TopViewsTest, OtherPlayerPictures) {
  State s = state;
  for (int i = 0; i < 3; ++i)
    s.stations.push_back({.at = HexGrid::corner(Hex{0, 0}, i), .owner = 1});
  for (int i = 3; i < 5; ++i)
    s.stations.push_back({.at = HexGrid::corner(Hex{0, 0}, i), .owner = 1, .colony = true});
  s.player[1].badges = 2;
  for (const auto &[width, height, tag] :
       {std::tuple{256, 192, "ds"}, std::tuple{400, 240, "3ds"}}) {
    const TestPictures::AsConsole asConsole(width);
    renderer->beginFrame(camera, {});
    const TopFrame f{*renderer,
                     renderer->overlay(),
                     camera,
                     static_cast<float>(width),
                     static_cast<float>(height),
                     StageLayout::Console,
                     pictures,
                     names,
                     10};
    drawOtherPlayer(f, viewOf(s, 1), 1);
    overlayPicture(f.overlay, width, height, std::string("other_player_") + tag + ".ppm");
    renderer->endFrame();
  }
}

// A bot's turn just ended, told on a band of its own above the last move:
// its name in the player's colour, what they did after it, cut to the screen
TEST_F(TopViewsTest, ABotsTurnLineSitsAboveTheLastMove) {
  frames({0}, [&](const TopFrame &f) {
    drawHud(f, state,
            {.lastMove = "Lyra builds a station.",
             .turnLine = HudTurnLine{.player = 2,
                                     .who = "Lyra",
                                     .what = "built a station, traded 4 fuel for 1 water, built "
                                             "a ship, moved a ship x3, bought a card"}});
    const Scene::Overlay::Text *who = textOf(f.overlay, "Lyra:");
    ASSERT_NE(who, nullptr);
    EXPECT_EQ(who->colour, BoardColours::ofPlayer(2));
    EXPECT_GE(who->y, turnLineBandTop(f.height));
    EXPECT_LT(who->y, lastMoveBandTop(f.height));
    bool cut = false;
    for (const Scene::Overlay::Text &t : f.overlay.texts())
      if (t.text.ends_with("...")) {
        cut = true;
        EXPECT_LE(t.x + Scene::Overlay::textWidth(t.text), f.width);
      }
    EXPECT_TRUE(cut);
  });
}

// The final round (someone has reached the target and the round plays
// out): the ROUND hexagon amber, FINAL under it (the game's end came
// unannounced)
TEST_F(TopViewsTest, TheFinalRoundMarksTheRoundHexagon) {
  State last = state;
  last.finalRound = true;
  frames({0}, [&](const TopFrame &f) {
    drawHud(f, state, {});
    EXPECT_TRUE(hasText(f.overlay, "ROUND"));
    EXPECT_FALSE(hasText(f.overlay, "FINAL"));
  });
  frames({0}, [&](const TopFrame &f) {
    drawHud(f, last, {});
    EXPECT_FALSE(hasText(f.overlay, "ROUND"));
    ASSERT_TRUE(hasText(f.overlay, "FINAL"));
    EXPECT_EQ(textOf(f.overlay, "FINAL")->colour, Palette::kHighlight);
    // (the hexagon's outline amber: its lines near the round's place)
    const float k = f.k();
    bool amber = false;
    for (const Scene::Overlay::Vertex &v : f.overlay.triangles())
      amber = amber || (v.colour == Palette::kHighlight &&
                        std::hypot(v.x - kRoundHexagonX * k, v.y - kRoundHexagonY * k) < 15 * k);
    EXPECT_TRUE(amber);
  });
}

// Who won, big at the board's middle once someone has; not while a
// desktop's results are over the board (it was drawn over their Total row,
// and their headline says it)
TEST_F(TopViewsTest, TheWinWordsGiveWayToTheResultsOverTheBoard) {
  State won = state;
  won.winner = 1;
  const std::string line = names.winLine({1});
  EXPECT_TRUE(hudWinner(state, line, false).empty()); // (no one yet)
  frames({0}, [&](const TopFrame &f) {
    drawHud(f, won, {.winner = hudWinner(won, line, false)});
    EXPECT_TRUE(hasText(f.overlay, line));
  });
  frames({0}, [&](const TopFrame &f) {
    drawHud(f, won, {.winner = hudWinner(won, line, true)});
    EXPECT_FALSE(hasText(f.overlay, line));
    for (const Scene::Overlay::Text &t : f.overlay.texts()) // (nothing at the middle)
      EXPECT_FALSE(std::abs(t.y - f.height / 2) < Scene::Overlay::lineHeight() &&
                   std::abs(t.x - f.width / 2) < f.width / 4)
          << t.text;
  });
}

// The HUD fading (out as a show takes the stage, back as it gives it
// back): nothing at 0; part way, its shapes and words see-through, the
// words their own colour (blended toward the dark under them, they went
// black over the board); all there at 1
TEST_F(TopViewsTest, TheHudFades) {
  frames({0}, [&](const TopFrame &f) {
    drawHud(f, state, {.names = &names, .lastMove = "Lyra builds a ship.", .shown = 0});
    EXPECT_TRUE(f.overlay.triangles().empty());
    EXPECT_TRUE(f.overlay.texts().empty());
  });
  frames({0}, [&](const TopFrame &f) {
    drawHud(f, state, {.names = &names, .shown = 0.5f});
    ASSERT_FALSE(f.overlay.triangles().empty());
    for (const Scene::Overlay::Vertex &v : f.overlay.triangles())
      EXPECT_LE(v.colour.a, 128);
    const Scene::Overlay::Text *round = textOf(f.overlay, "ROUND");
    ASSERT_NE(round, nullptr);
    EXPECT_EQ(round->colour.r, Palette::kDimWords.r);
    EXPECT_LE(round->colour.a, 128);
  });
}

// On a desktop's board the HUD's top rows are drawn bigger the wider it is
// (desktopGrowth: twice as big at 1440 x 900 at UI size 1, 1.7 times at
// 2560 x 1440 at UI size 2), each word and shape scaled with them, and still
// clear of everything else on the top screen: the shows' area, a banner
// across the middle, the turn line's and the last move's bands, and each
// other. A console's (and a small board's) as they were
TEST_F(TopViewsTest, OnADesktopTheHudsTopRowsAreBiggerAndClearOfTheRest) {
  State mid = state;
  mid.round = 7;
  mid.player[0].badges = 2;
  const HudTurnLine line{.player = 1, .who = "Vega", .what = "built a station"};
  for (const auto &[stage, width, height, scale] :
       {std::tuple{StageLayout::Desktop, 1104.0f, 900.0f, 2.0f},      // (1440 x 900, UI size 1)
        std::tuple{StageLayout::Desktop, 952.0f, 720.0f, 1.7246f},    // (2560 x 1440, UI size 2)
        std::tuple{StageLayout::Desktop, 1024.0f, 640.0f, 1.8551f},   // (a small window, folded)
        std::tuple{StageLayout::Desktop, 1400.0f, 400.0f, 1.6667f},   // (short and wide)
        std::tuple{StageLayout::Desktop, 512.0f, 384.0f, 1.0f},       // (UI size 2, folded)
        std::tuple{StageLayout::Console, 256.0f, 192.0f, 1.0f},       // (a DS)
        std::tuple{StageLayout::Console, 400.0f, 240.0f, 1.0f},       // (a 3DS)
        std::tuple{StageLayout::TwoScreens, 400.0f, 240.0f, 1.0f}}) { // (the Mac's two screens)
    EXPECT_NEAR(desktopGrowth(stage, width, height), scale, 1e-3f) << width << " x " << height;
    renderer->beginFrame(camera, {});
    const TopFrame f{*renderer, renderer->overlay(), camera, width, height, stage, pictures, names,
                     0};
    drawHud(f, mid, {.names = &names, .lastMove = "Lyra builds a ship.", .turnLine = line});
    const Scene::Overlay::Text *round = textOf(f.overlay, "ROUND");
    ASSERT_NE(round, nullptr);
    EXPECT_NEAR(round->scale, scale, 1e-3f) << width; // (drawn at 1 laid out)
    // The top rows: everything above the turn line's band
    const float bands = turnLineBandTop(height, desktopGrowth(stage, width, height));
    const float rowsBottom = topRowsBottom(stage, width, height);
    // (the turn's line and the last move grown with them, over the same
    // bands grown as much: a console's, as they were)
    const Scene::Overlay::Text *who = textOf(f.overlay, "Vega:");
    const Scene::Overlay::Text *last = textOf(f.overlay, "Lyra builds a ship.");
    ASSERT_NE(who, nullptr);
    ASSERT_NE(last, nullptr);
    EXPECT_NEAR(who->scale, scale, 1e-3f) << width;
    EXPECT_NEAR(last->scale, scale, 1e-3f) << width;
    EXPECT_GE(who->y, bands) << width;
    const float lastMoveTop = lastMoveBandTop(height, desktopGrowth(stage, width, height));
    EXPECT_LT(who->y, lastMoveTop) << width;
    EXPECT_GE(last->y, lastMoveTop) << width;
    EXPECT_LE(last->y + Scene::Overlay::lineHeight(scale), height) << width;
    std::vector<std::array<float, 4>> words; // (left, top, right, bottom)
    for (const Scene::Overlay::Text &t : f.overlay.texts()) {
      if (t.y >= bands)
        continue;
      // (where its letters' ink is)
      const Scene::Overlay::Ink ink = Scene::Overlay::inkOf(t.text, t.scale);
      const float left = t.x + ink.left, top = t.y + ink.top;
      EXPECT_LE(top + ink.height, rowsBottom + 1) << width << " " << t.text;
      words.push_back({left, top, left + ink.width, top + ink.height});
    }
    for (const Scene::Overlay::Vertex &v : f.overlay.triangles()) {
      if (v.y < bands) {
        EXPECT_LE(v.y, rowsBottom + 1) << width;
      }
    }
    // (no two of their words over each other: ROUND and the badges' word
    // clear of the rows' initials and points)
    for (std::size_t i = 0; i < words.size(); ++i)
      for (std::size_t j = i + 1; j < words.size(); ++j) {
        const auto &a = words[i], &b = words[j];
        EXPECT_TRUE(a[2] <= b[0] || b[2] <= a[0] || a[3] <= b[1] || b[3] <= a[1])
            << width << " x " << height << ": words " << i << " and " << j;
      }
    // Clear of the rest: the turn line's band, a banner just above the
    // middle, and (on a desktop's board with room) the shows' area
    EXPECT_LT(rowsBottom, bands) << width;
    const float k = std::min(width, 400.0f) / 256;
    EXPECT_LT(rowsBottom, height / 2 - ScratchPadd::Banner::heightAt(k))
        << width << " x " << height;
    // (a banner's band, grown as much, from just above the middle: clear of
    // the top rows over it and of the turn's line under it, even short and
    // wide)
    const float bandTop = height * 0.42f;
    EXPECT_LT(rowsBottom, bandTop) << width << " x " << height;
    EXPECT_LT(bandTop + ScratchPadd::Banner::heightAt(k * desktopGrowth(stage, width, height)),
              bands)
        << width << " x " << height;
    if (stage == StageLayout::Desktop && height >= 240 + std::ceil(rowsBottom)) {
      EXPECT_GE(showArea(stage, width, height).y, rowsBottom) << width;
    }
    renderer->endFrame();
  }
}

// Every big card a true card's shape (2:3) and whole on the screen, on both
// consoles' top screens, with room for the words round it: before, the
// cards were cut off under their art, and a whole card at the old sizes
// ran off the 3DS's shorter screen
TEST(TopViewsLayoutTest, EveryBigCardIsTwoByThreeAndWholeOnTheScreen) {
  for (const auto &[width, height] : {std::pair{256.0f, 192.0f}, std::pair{400.0f, 240.0f}}) {
    const float k = width / 256;
    const std::vector<CardBox> boxes{playedCardBox(StageLayout::Console, width, height),
                                     pickCardBox(StageLayout::Console, width, height),
                                     homePayCardBox(StageLayout::Console, width, height),
                                     dealtCardBox(StageLayout::Console, width, height, 0, 2),
                                     dealtCardBox(StageLayout::Console, width, height, 1, 2)};
    for (const CardBox &box : boxes) {
      EXPECT_NEAR(box.height / box.width, 1.5f, 1e-4f) << width;
      EXPECT_GE(box.x, 0) << width;
      EXPECT_GE(box.y, 0) << width;
      EXPECT_LE(box.x + box.width, width) << width;
      EXPECT_LE(box.y + box.height, height) << width;
      EXPECT_GE(box.width, 40 * k) << width; // (still big enough to read)
    }
    // (the two dealt side by side, apart; a home's card leaving room for
    // what it gives under it)
    EXPECT_LT(boxes[3].x + boxes[3].width, boxes[4].x) << width;
    const CardBox home = homePayCardBox(StageLayout::Console, width, height);
    EXPECT_LE(home.y + home.height + Scene::Overlay::lineHeight(1.5f * k), height) << width;
  }
}

// The cards dealt on a desktop's own layout keep a 3DS's proportions, grown
// with the board as the HUD is (desktopGrowth): laid out as on a 3DS's
// screen, in a show area that many times as big in the board's middle,
// clear of the HUD's top rows and the turn's line (grownShowArea). At a
// 3DS's size each read as a stamp on a 1440 x 900 window, its words beside
// the HUD's grown ones; filling the board each was 70% of the window high
TEST(TopViewsLayoutTest, TheCardsDealtKeepA3DSsProportionsOnADesktop) {
  const float width = 1480, height = 1000;
  const ShowArea area = grownShowArea(StageLayout::Desktop, width, height);
  const float grown = area.width / 400;
  // (its width and height are whole units, so a little apart from 400 x
  // 240 times one share)
  constexpr float kRounding = 0.5f;
  EXPECT_GT(grown, 1);
  EXPECT_NEAR(area.height, 240 * grown, 1);
  for (std::size_t i = 0; i < 2; ++i) {
    const CardBox onA3ds = dealtCardBox(StageLayout::Console, 400, 240, i, 2),
                  onADesktop = dealtCardBox(StageLayout::Desktop, width, height, i, 2);
    EXPECT_NEAR(onADesktop.width, onA3ds.width * grown, kRounding);
    EXPECT_NEAR(onADesktop.height, onA3ds.height * grown, kRounding);
    EXPECT_NEAR(onADesktop.x, area.x + onA3ds.x * grown, kRounding);
    EXPECT_NEAR(onADesktop.y, area.y + onA3ds.y * grown, kRounding);
    EXPECT_LT(onADesktop.height, 0.6f * height);
  }
}

// Every big show of a moment on a desktop's own layout keeps a 3DS's
// proportions, as the cards dealt do: laid out as on a 3DS's screen in the
// grown show area, each card and the discovery's tile and title that many
// times a 3DS's (a card played was most of the window high, a discovery's
// words several times a 3DS's). Its headings and what a card gives are on
// a desktop's own ladder (kDesktopShowWords)
TEST(TopViewsLayoutTest, EveryBigShowKeepsA3DSsProportionsOnADesktop) {
  const float width = 1480, height = 1000;
  const ShowArea area = grownShowArea(StageLayout::Desktop, width, height);
  const float grown = area.width / 400;
  constexpr float kRounding = 0.5f;
  EXPECT_FLOAT_EQ(area.x, std::floor((width - area.width) / 2));
  EXPECT_GE(area.y, topRowsBottom(StageLayout::Desktop, width, height));
  EXPECT_LE(area.y + area.height,
            turnLineBandTop(height, desktopGrowth(StageLayout::Desktop, width, height)));
  using BoxOn = CardBox (*)(StageLayout, float, float);
  for (const BoxOn boxOn : {&playedCardBox, &pickCardBox}) {
    const CardBox onA3ds = boxOn(StageLayout::Console, 400, 240),
                  onADesktop = boxOn(StageLayout::Desktop, width, height);
    EXPECT_NEAR(onADesktop.x, area.x + onA3ds.x * grown, kRounding);
    EXPECT_NEAR(onADesktop.y, area.y + onA3ds.y * grown, kRounding);
    EXPECT_NEAR(onADesktop.width, onA3ds.width * grown, kRounding);
    EXPECT_NEAR(onADesktop.height, onA3ds.height * grown, kRounding);
  }
  // (salvage's cards over a discovery's tile, bigger than a 3DS's and in
  // the show area; and the discovery's title and tile)
  const float salvage = salvageCardWidth(StageLayout::Desktop, width, height);
  EXPECT_GT(salvage, salvageCardWidth(StageLayout::Console, 400, 240));
  for (const ScreenPoint middle : salvageCardMiddles(StageLayout::Desktop, width, height, 2)) {
    EXPECT_GE(middle.x - salvage / 2, area.x);
    EXPECT_LE(middle.x + salvage / 2, area.x + area.width);
  }
  const DiscoveryLayout found = discoveryLayout(StageLayout::Desktop, width, height),
                        foundOnA3ds = discoveryLayout(StageLayout::Console, 400, 240);
  EXPECT_NEAR(found.titleScale, foundOnA3ds.titleScale * grown, 1e-3f);
  EXPECT_GT(found.tileHeight, foundOnA3ds.tileHeight); // (under its words, a little less)
  EXPECT_LT(found.title.top, found.gives.top);
}

// The words of a show on a desktop's board, on its own ladder: its title
// (a discovery's planet) biggest, the heading of the moment ("Vega plays",
// "Your home pays") never smaller than what's under it, and what a card
// gives and the hints no smaller than a desktop's least (10 pt at UI size
// 1: Apple's HIG, macOS's smallest). A console's are as they were: its
// title twice its heading, what a card gives at 1.5 for a DS's small
// screen
TEST(TopViewsLayoutTest, AShowsWordsKeepTheirOrderOnADesktop) {
  const ShowWords console = showWords(StageLayout::Console);
  EXPECT_FLOAT_EQ(console.title, 2);
  EXPECT_FLOAT_EQ(console.heading, 1);
  EXPECT_FLOAT_EQ(console.label, 1.5f);
  EXPECT_FLOAT_EQ(console.hint, 1);
  const ShowWords twoScreens = showWords(StageLayout::TwoScreens);
  EXPECT_FLOAT_EQ(twoScreens.label, 1.5f);
  const ShowWords desktop = showWords(StageLayout::Desktop);
  EXPECT_GT(desktop.title, desktop.heading);
  EXPECT_GE(desktop.heading, desktop.label);
  EXPECT_GE(desktop.label, desktop.hint);
  for (const auto &[width, height] :
       {std::pair{1104.0f, 900.0f}, std::pair{952.0f, 720.0f}, std::pair{1024.0f, 640.0f},
        std::pair{800.0f, 500.0f}, std::pair{512.0f, 384.0f}}) {
    const float k = grownShowArea(StageLayout::Desktop, width, height).width / 256;
    // (its em, in the board's units, points at UI size 1: Orbitron's is 9
    // at 1)
    constexpr float kOrbitronEm = 9, kLeastEm = 10;
    EXPECT_GE(kOrbitronEm * desktop.hint * k, kLeastEm) << width << " x " << height;
    const DiscoveryLayout found = discoveryLayout(StageLayout::Desktop, width, height);
    EXPECT_GT(found.titleScale, found.headingScale) << width;
    EXPECT_GE(found.headingScale, found.givesScale) << width;
  }
}

// A console's screen is all the shows', as it always has been: the whole of
// it, under what the HUD shows there
TEST(TopViewsLayoutTest, OnAConsoleTheShowsHaveTheWholeScreen) {
  for (const auto &[width, height] : {std::pair{256.0f, 192.0f}, std::pair{400.0f, 240.0f}}) {
    const ShowArea area = showArea(StageLayout::Console, width, height);
    EXPECT_FLOAT_EQ(area.x, 0);
    EXPECT_FLOAT_EQ(area.y, 0);
    EXPECT_FLOAT_EQ(area.width, width);
    EXPECT_FLOAT_EQ(area.height, height);
  }
}

// The Mac's two-screen layout shows a console's top screen at its size, so
// its shows are laid out as a console's: the whole screen theirs, the PAUSED
// band at its top. The desktop's own layout puts them in the board's middle
TEST(TopViewsLayoutTest, TheMacsTwoScreensLayOutTheShowsAsAConsole) {
  EXPECT_TRUE(showsAsOnAConsole(StageLayout::Console));
  EXPECT_TRUE(showsAsOnAConsole(StageLayout::TwoScreens));
  EXPECT_FALSE(showsAsOnAConsole(StageLayout::Desktop));
  const ShowArea twoScreens = showArea(StageLayout::TwoScreens, 400, 240);
  EXPECT_FLOAT_EQ(twoScreens.x, 0);
  EXPECT_FLOAT_EQ(twoScreens.y, 0);
  EXPECT_FLOAT_EQ(twoScreens.width, 400);
  EXPECT_FLOAT_EQ(twoScreens.height, 240);
  EXPECT_FLOAT_EQ(heldBandTop(StageLayout::TwoScreens, 400, 240), 0);
  EXPECT_TRUE(hudGivesWayToHeldBand(StageLayout::TwoScreens, 400, 240));
  // (the same size of board in the desktop's own layout is all the shows'
  // too, as a board no bigger than a 3DS's screen is; a bigger one isn't)
  EXPECT_FLOAT_EQ(showArea(StageLayout::Desktop, 400, 240).height, 240);
  EXPECT_GT(showArea(StageLayout::Desktop, 1104, 900).y, 0);
}

// On a board narrower than a 3DS's (UI size 2 in a 1440 x 900 window: 392
// units across) the shows fit the board, under the HUD's top rows and over
// the last move's band: filling it, their titles were over the points bars
// and a card played ran under the band
TEST(TopViewsLayoutTest, OnANarrowerBoardTheShowsFitBetweenTheHudsRows) {
  const float width = 392, height = 450;
  const ShowArea area = showArea(StageLayout::Desktop, width, height);
  EXPECT_FLOAT_EQ(area.x, 0);
  EXPECT_FLOAT_EQ(area.width, width);
  EXPECT_GE(area.y, topRowsBottom(StageLayout::Desktop, width, height));
  EXPECT_LE(area.y + area.height, lastMoveBandTop(height));
  EXPECT_GE(area.height, 240); // (still a 3DS's height or more)
  const auto within = [&](float top, float bottom) {
    EXPECT_GE(top, area.y);
    EXPECT_LE(bottom, area.y + area.height);
  };
  for (const CardBox &box : {playedCardBox(StageLayout::Desktop, width, height),
                             pickCardBox(StageLayout::Desktop, width, height),
                             homePayCardBox(StageLayout::Desktop, width, height),
                             dealtCardBox(StageLayout::Desktop, width, height, 0, 2),
                             dealtCardBox(StageLayout::Desktop, width, height, 1, 2)})
    within(box.y, box.y + box.height);
  const DiscoveryLayout found = discoveryLayout(StageLayout::Desktop, width, height);
  within(found.heading.top, found.gives.bottom);
}

// Where a board is too low for the HUD's rows, a 3DS's height and the last
// move's band, the shows keep the height; a wide one's are in its middle, or
// under the rows where those reach it
TEST(TopViewsLayoutTest, ALowBoardsShowsKeepA3DSsHeight) {
  for (const float height : {200.0f, 250.0f, 300.0f, 330.0f, 450.0f})
    for (const float width : {320.0f, 392.0f, 500.0f, 900.0f}) {
      const ShowArea area = showArea(StageLayout::Desktop, width, height);
      EXPECT_GE(area.y, 0) << width << " x " << height;
      EXPECT_LE(area.y + area.height, height) << width << " x " << height;
      EXPECT_GE(area.height, std::min(height, 240.0f)) << width << " x " << height;
      EXPECT_FLOAT_EQ(area.width, std::min(width, 400.0f));
      if (height >= 240 + std::ceil(topRowsBottom(StageLayout::Desktop, width, height))) {
        EXPECT_GE(area.y, topRowsBottom(StageLayout::Desktop, width, height))
            << width << " x " << height;
      }
    }
  EXPECT_FLOAT_EQ(showArea(StageLayout::Desktop, 900, 200).y, 0);
}

// Show resources' piles and who goes first on a desktop's board are in the
// grown show area, as every big show is: the piles were along the window's
// foot and the cards at its top, the band across the top of the window
TEST_F(TopViewsTest, ThePilesAndWhoGoesFirstAreInTheGrownShowArea) {
  Player player = state.player[0];
  player.resources = {3, 7, 1, 0, 5};
  player.contracts = {kEnforcerCard, kSupplyDropCard, kShipyardCard};
  CardsShow cards;
  cards.open(0);
  FirstRoll roll;
  roll.first = 1;
  roll.rounds = {{3, 6, 3, 2}};
  FirstRollShow first;
  first.start(roll, 4, 1.0 / 30, 0);
  double now = 0;
  while (!first.allLanded() && now < 60) {
    now += 0.1;
    first.update(now);
    first.hurry(now);
  }
  ASSERT_TRUE(first.allLanded());
  now += 2;                     // (sorted into their order)
  const Scene::Transform table; // (the dice rolled on the board)
  for (const auto &[width, height] :
       {std::pair{1104.0f, 900.0f}, std::pair{952.0f, 720.0f}, std::pair{392.0f, 450.0f}}) {
    // (Show resources under the PAUSED band: heldShowArea)
    const ShowArea grown = grownShowArea(StageLayout::Desktop, width, height),
                   held = heldShowArea(StageLayout::Desktop, width, height);
    const auto inside = [&](const TopFrame &f, const ShowArea &area) {
      ASSERT_FALSE(f.overlay.texts().empty());
      for (const Scene::Overlay::Text &t : f.overlay.texts()) {
        EXPECT_GE(t.x, area.x) << width << " " << t.text;
        EXPECT_LE(t.x + Scene::Overlay::textWidth(t.text, t.scale), area.x + area.width)
            << width << " " << t.text;
        EXPECT_GE(t.y, area.y) << width << " " << t.text;
        EXPECT_LE(t.y + Scene::Overlay::lineHeight(t.scale), area.y + area.height + 1)
            << width << " " << t.text;
      }
    };
    const auto frame = [&](const std::function<void(const TopFrame &)> &draw, double at,
                           const ShowArea &area) {
      renderer->beginFrame(camera, {});
      const TopFrame f{*renderer, renderer->overlay(),  camera,   width,
                       height,    StageLayout::Desktop, pictures, names,
                       at};
      draw(f);
      inside(f, area);
      renderer->endFrame();
    };
    frame([&](const TopFrame &f) { drawResources(f, player, cards); }, 10, held);
    frame(
        [&](const TopFrame &f) {
          drawFirstRoll(f, roll, first, &table);
          // (the players' names apart, whatever the board's size: a small
          // board's lanes ran them together)
          std::vector<const Scene::Overlay::Text *> named;
          named.reserve(4);
          for (int p = 0; p < 4; ++p)
            named.push_back(textOf(f.overlay, names.shortOf(p)));
          std::ranges::sort(named, {}, &Scene::Overlay::Text::x);
          for (std::size_t i = 1; i < named.size(); ++i)
            EXPECT_LT(named[i - 1]->x +
                          Scene::Overlay::textWidth(named[i - 1]->text, named[i - 1]->scale),
                      named[i]->x)
                << width;
        },
        now, grown);
  }
}

// A roll as it's seen, on a console's glass and on a desktop's table: the dice
// alone while they rest, nothing over them; the badge with the beam, empty
// (nothing on it says the roll before the dice are in it); the number at once
// as they arrive, the longest one inside the badge, there till it goes, and
// nothing of the dice left; the words gone with the badge
TEST_F(TopViewsTest, ARollsNumberIsSeenOnlyOnceItsDiceAreInTheBadge) {
  pictures.die = renderer->load(Scene::MeshBuilder().box({}, {1.2f, 1.2f, 1.2f}).data());
  using Stage = RollDice::Stage;
  const std::array looks{std::tuple{StageLayout::Console, 256.0f, 192.0f},
                         std::tuple{StageLayout::Console, 400.0f, 240.0f},
                         std::tuple{StageLayout::Desktop, 1104.0f, 900.0f}};
  for (const auto &[layout, width, height] : looks) {
    RollDice dice(1.0 / 30, 1000);
    dice.throwFrom(3, 0, std::pair{6, 6}); // (12: the widest total and pair)
    std::array<int, 6> framesSeen{};
    float badgeWidth = 0;
    for (double now = 1.0 / 60; now < 30 && !dice.idle(); now += 1.0 / 60) {
      dice.update(now);
      if (dice.idle())
        break;
      renderer->beginFrame(camera, {});
      const TopFrame f{
          *renderer, renderer->overlay(), camera, width, height, layout, pictures, names, now};
      if (layout == StageLayout::Console)
        drawRoll(f, dice);
      else
        drawRollWords(f, dice);
      const auto &shapes = f.overlay.triangles();
      const auto &texts = f.overlay.texts();
      const Stage stage = dice.stage();
      ++framesSeen[static_cast<std::size_t>(stage)];
      if (stage == Stage::Rolling || stage == Stage::Resting) {
        EXPECT_TRUE(shapes.empty()) << width << " at " << now;
      }
      if (stage != Stage::Showing) {
        EXPECT_TRUE(texts.empty()) << width << " at " << now;
      } else {
        std::vector<std::string> words;
        words.reserve(texts.size());
        for (const Scene::Overlay::Text &t : texts)
          words.emplace_back(t.text);
        EXPECT_EQ(words, (std::vector<std::string>{"12", "6 + 6"})) << width << " at " << now;
        ASSERT_FALSE(shapes.empty());
        const auto [left, right] = std::ranges::minmax(shapes, {}, &Scene::Overlay::Vertex::x);
        badgeWidth = std::max(badgeWidth, right.x - left.x);
        for (const Scene::Overlay::Text &t : texts) {
          EXPECT_GT(t.x, left.x) << width << " " << t.text;
          EXPECT_LT(t.x + Scene::Overlay::textWidth(t.text, t.scale), right.x) << width;
        }
      }
      if (stage == Stage::Going && !shapes.empty()) {
        const auto [left, right] = std::ranges::minmax(shapes, {}, &Scene::Overlay::Vertex::x);
        EXPECT_LE(right.x - left.x, badgeWidth) << width << " at " << now;
      }
      renderer->endFrame();
    }
    for (const Stage stage :
         {Stage::Rolling, Stage::Resting, Stage::Leaving, Stage::Showing, Stage::Going})
      EXPECT_GT(framesSeen[static_cast<std::size_t>(stage)], 3)
          << width << " " << static_cast<int>(stage);
  }
}

// A desktop's roll, as its dice on the table warp up into it, is in the
// middle of the board's grown show area, in the same place whatever the
// throw, as a 3DS's in it but never smaller than half as big again as a
// 3DS's, whole in the area (the user's: it sat over wherever the dice
// landed, at a 3DS's size)
TEST_F(TopViewsTest, ADesktopsRollIsInTheMiddleWhereverTheDiceLand) {
  // (two throws, landing apart: each stepped until the badge has popped)
  std::vector<RollDice> throws;
  throws.reserve(2);
  for (const std::uint64_t seed : {3U, 11U}) {
    RollDice &dice = throws.emplace_back(1.0 / 30, 1000);
    dice.throwFrom(seed, 0);
    double now = 0;
    while ((dice.stage() != RollDice::Stage::Showing || dice.stageSeconds() < 0.6f) && now < 30) {
      now += 0.05;
      dice.update(now);
    }
    ASSERT_EQ(dice.stage(), RollDice::Stage::Showing) << seed;
  }
  for (const auto &[width, height] :
       {std::pair{1104.0f, 900.0f}, std::pair{2224.0f, 1440.0f}, std::pair{392.0f, 450.0f},
        std::pair{952.0f, 720.0f}, std::pair{1024.0f, 768.0f}, std::pair{512.0f, 384.0f}}) {
    const ShowArea area = grownShowArea(StageLayout::Desktop, width, height);
    const RollBadge badge = rollBadgeOnTable(width, height);
    EXPECT_FLOAT_EQ(badge.x, area.x + area.width / 2) << width;
    EXPECT_FLOAT_EQ(badge.y, area.y + area.height / 2) << width;
    // (a 3DS's is 50 on its 400 points across; a narrower board's shows are
    // as much smaller)
    EXPECT_GE(badge.radius, 1.5f * 50 * showArea(StageLayout::Desktop, width, height).width / 400)
        << width;
    EXPECT_GE(badge.radius, 50 * area.width / 400) << width;
    // What's drawn: the hexagon round the badge's middle, as big as it says
    // (its amber edge 3 points past it), whole in the show area, the same
    // for both throws; the roll's words in it
    std::vector<std::array<float, 4>> drawn;
    for (const RollDice &dice : throws) {
      renderer->beginFrame(camera, {});
      const TopFrame f{*renderer, renderer->overlay(),  camera,   width,
                       height,    StageLayout::Desktop, pictures, names,
                       0};
      drawRollWords(f, dice);
      const auto &shapes = f.overlay.triangles();
      ASSERT_FALSE(shapes.empty()) << width;
      const auto [left, right] = std::ranges::minmax(shapes, {}, &Scene::Overlay::Vertex::x);
      const auto [top, bottom] = std::ranges::minmax(shapes, {}, &Scene::Overlay::Vertex::y);
      drawn.push_back({left.x, right.x, top.y, bottom.y});
      EXPECT_NEAR((left.x + right.x) / 2, badge.x, 0.5f) << width;
      EXPECT_NEAR((top.y + bottom.y) / 2, badge.y, 0.5f) << width;
      EXPECT_NEAR(right.x - left.x, 2 * (badge.radius + 3), 0.5f) << width;
      EXPECT_GE(left.x, area.x) << width;
      EXPECT_LE(right.x, area.x + area.width) << width;
      EXPECT_GE(top.y, area.y) << width;
      EXPECT_LE(bottom.y, area.y + area.height) << width;
      for (const Scene::Overlay::Text &t : f.overlay.texts()) {
        EXPECT_GT(t.x, left.x) << width << " " << t.text;
        EXPECT_LT(t.x + Scene::Overlay::textWidth(t.text, t.scale), right.x)
            << width << " " << t.text;
      }
      renderer->endFrame();
    }
    EXPECT_EQ(drawn.front(), drawn.back()) << width;
  }
}

// The band that says a view holds the game, on a desktop: clear of the
// cards Show resources lays out in the board's middle (and another
// player's panel), under the HUD's rows, the views' grown area lowered to
// leave it room where the turn's line allows (heldShowArea); where a board
// has no room above them (UI size 2 in a 1440 x 900 or a 1024 x 768
// window), at its top, the HUD giving way to it, as on a console. It went
// where banners are, over the tops of the piles
TEST(TopViewsLayoutTest, TheHeldBandIsAboveTheShowArea) {
  for (const auto &[width, height] : {std::pair{1104.0f, 900.0f}, std::pair{952.0f, 720.0f}}) {
    const float top = heldBandTop(StageLayout::Desktop, width, height);
    const ShowArea held = heldShowArea(StageLayout::Desktop, width, height),
                   grown = grownShowArea(StageLayout::Desktop, width, height);
    EXPECT_GE(top, topRowsBottom(StageLayout::Desktop, width, height)) << width;
    EXPECT_LT(top + ScratchPadd::Banner::heightAt(
                        400.0f / 256 * desktopGrowth(StageLayout::Desktop, width, height)),
              held.y)
        << width;
    EXPECT_FALSE(hudGivesWayToHeldBand(StageLayout::Desktop, width, height)) << width;
    // (as big as the shows of a moment, a little lower, above the turn's line)
    EXPECT_FLOAT_EQ(held.width, grown.width) << width;
    EXPECT_FLOAT_EQ(held.height, grown.height) << width;
    EXPECT_GE(held.y, grown.y) << width;
    EXPECT_LE(held.y + held.height,
              turnLineBandTop(height, desktopGrowth(StageLayout::Desktop, width, height)))
        << width;
  }
  for (const auto &[stage, width, height] : {std::tuple{StageLayout::Desktop, 392.0f, 450.0f},
                                             std::tuple{StageLayout::Desktop, 512.0f, 384.0f},
                                             std::tuple{StageLayout::Console, 256.0f, 192.0f},
                                             std::tuple{StageLayout::Console, 400.0f, 240.0f}}) {
    EXPECT_FLOAT_EQ(heldBandTop(stage, width, height), 0) << width << " x " << height;
    EXPECT_TRUE(hudGivesWayToHeldBand(stage, width, height)) << width << " x " << height;
  }
}

// Show resources on both consoles' top screens, in their fonts (the DS's
// Silkscreen, the 3DS's Orbitron), and on a desktop's board at the sizes a
// window has it (1440 x 900 and 2560 x 1440 at UI sizes 1 and 2, and a
// 1024 x 768 window's, the dock folded), for every set of kinds of action
// card a player can hold at once (one to all seven, in any order held; one
// of each, and the first held twelve times over, the rest twice): one card
// for each kind, every short title whole in the show area, under its card
// and above the piles, none touching its neighbour on its line; and the
// PAUSED band above the cards. Four kinds' titles ran together on the
// consoles, and the band was over the piles; a desktop drew every copy as
// its own card, sixteen far wider than the show area; and on a board with
// no room above the cards the band was where banners are, over the piles
TEST(TopViewsLayoutTest, ShowResourcesTitlesApartAndThePausedBandClear) {
  struct Screen {
    StageLayout stage;
    float width, height;
    const Scene::Font &font;
    float cardWidth, resourceWidth; // (GamePictures': loadCardPictures)
  };
  constexpr std::array kKinds{kEnforcerCard,  kCartelCard, kShipyardCard, kSupplyDropCard, 21, 19,
                              kDeepSpaceRelay};
  const Scene::Font &orbitron = Scene::Font::orbitron();
  for (const Screen &s : {Screen{StageLayout::Console, 256, 192, Scene::Font::silkscreen(), 32, 44},
                          Screen{StageLayout::Console, 400, 240, orbitron, 44, 64},
                          Screen{StageLayout::Desktop, 1104, 900, orbitron, 44, 64},
                          Screen{StageLayout::Desktop, 2224, 1440, orbitron, 44, 64},
                          Screen{StageLayout::Desktop, 392, 450, orbitron, 44, 64},
                          Screen{StageLayout::Desktop, 952, 720, orbitron, 44, 64},
                          Screen{StageLayout::Desktop, 1024, 768, orbitron, 44, 64},
                          Screen{StageLayout::Desktop, 512, 384, orbitron, 44, 64}}) {
    static const Scene::Font *font = nullptr;
    font = &s.font;
    const TextMeasure measure{
        [](float scale) { return font->lineHeight(scale); },
        [](std::string_view text, float scale) { return font->width(text, scale); }};
    const ShowArea area = heldShowArea(s.stage, s.width, s.height);
    const bool console = showsAsOnAConsole(s.stage);
    const float bandTop = heldBandTop(s.stage, s.width, s.height);
    const float bandBottom =
        bandTop + ScratchPadd::Banner::heightAt(std::min(s.width, 400.0f) / 256 *
                                                desktopGrowth(s.stage, s.width, s.height));
    for (unsigned held = 1; held < 1U << kKinds.size(); ++held)
      for (const bool many : {false, true}) {
        std::vector<int> contracts;
        for (std::size_t i = 0; i < kKinds.size(); ++i)
          if (held & (1U << i))
            contracts.insert(contracts.end(), !many ? 1 : contracts.empty() ? 12 : 2, kKinds[i]);
        const HeldCardsLayout l = heldCardsLayout(contracts, s.stage, s.width, s.height,
                                                  s.cardWidth, s.resourceWidth, measure);
        const std::string what = std::to_string(static_cast<int>(s.width)) + "x" +
                                 std::to_string(static_cast<int>(s.height)) + " kinds " +
                                 std::to_string(held) + (many ? " (many of each)" : "");
        EXPECT_EQ(l.cards.size(), static_cast<std::size_t>(std::popcount(held))) << what;
        // (their titles as much bigger as the grown show area: twice a
        // 3DS's at 1440 x 900, a 3DS's on a console)
        EXPECT_FLOAT_EQ(l.titleScale, grownShowArea(s.stage, s.width, s.height).width /
                                          showArea(s.stage, s.width, s.height).width)
            << what;
        const float line = measure.lineHeight(l.titleScale);
        // (the band above the cards, and so clear of the piles under them)
        EXPECT_GE(l.top, bandBottom) << what << ": the band " << bandTop << " to " << bandBottom
                                     << ", the cards from " << l.top;
        EXPECT_GE(l.top, area.y) << what;
        EXPECT_GE(l.cardWidth, 23) << what; // (as big as the 3DS's were, at least)
        // (a desktop's as big as its own were, a 3DS's largest, up to four kinds)
        if (!console && std::popcount(held) <= 4) {
          EXPECT_GE(l.cardWidth, 40) << what;
        }
        // Each title: whole on the screen, under its card, above the piles
        struct Extent {
          float left, right, top;
        };
        std::vector<Extent> titles;
        for (const HeldCardsLayout::Card &card : l.cards) {
          const float wide = measure.width(Art::wordsOf(card.card).shortTitle, l.titleScale);
          const Extent e{card.title.x - wide / 2, card.title.x + wide / 2, card.title.y - line / 2};
          EXPECT_GE(e.left, area.x) << what;
          EXPECT_LE(e.right, area.x + area.width) << what;
          EXPECT_GE(e.top, l.top + l.cardHeight) << what;
          EXPECT_LE(e.top + line, l.pilesTop) << what;
          EXPECT_GE(card.left, area.x) << what;
          EXPECT_LE(card.left + l.cardWidth, area.x + area.width) << what;
          titles.push_back(e);
        }
        // ...a pixel at least between neighbours on one line, and between
        // neighbouring cards
        for (std::size_t i = 0; i < titles.size(); ++i)
          for (std::size_t j = i + 1; j < titles.size(); ++j)
            if (std::abs(titles[i].top - titles[j].top) < line) {
              EXPECT_TRUE(titles[i].right + 1 <= titles[j].left ||
                          titles[j].right + 1 <= titles[i].left)
                  << what << ": " << i << " and " << j;
            }
        for (std::size_t i = 1; i < l.cards.size(); ++i)
          EXPECT_GE(l.cards[i].left, l.cards[i - 1].left + l.cardWidth + 1) << what;
      }
  }
}

// Show resources' piles under a banner's band on a desktop's board ("Cygnus
// chooses a home" while you look): on a board 640 units high the band,
// just above the middle, was over the tallest piles' tops, the titles on
// their front cards too at 1,360 x 640. The piles stand lower, the tallest
// pile's top under the band, their foot still on the screen; the action
// cards keep their place. A console's piles don't move
TEST(TopViewsLayoutTest, ShowResourcesPilesClearOfABannersBand) {
  constexpr float kResourceWidth = 64, kCardWidth = 44; // (GamePictures': loadCardPictures)
  for (const auto &[width, height] : {std::pair{1024.0f, 640.0f}, std::pair{1360.0f, 640.0f},
                                      std::pair{1104.0f, 900.0f}, std::pair{800.0f, 500.0f}}) {
    const std::string what =
        std::to_string(static_cast<int>(width)) + "x" + std::to_string(static_cast<int>(height));
    const float bandBottom =
        ScratchPadd::Banner::topOn(height) +
        ScratchPadd::Banner::heightAt(bannerScale(StageLayout::Desktop, width, height));
    const HeldCardsLayout l = heldCardsLayout({kEnforcerCard, kCartelCard}, StageLayout::Desktop,
                                              width, height, kCardWidth, kResourceWidth);
    EXPECT_GT(l.pilesTop, bandBottom) << what;
    // (the front cards' foot on the screen: a pile's top is its tallest's,
    // four cards behind the front one, each 5 of a DS's pixels higher)
    const float k = heldShowArea(StageLayout::Desktop, width, height).width / 256;
    const float frontFoot =
        l.pilesTop + 4 * 5 * k +
        CardFace::heightOf(kResourceWidth *
                           grownShowArea(StageLayout::Desktop, width, height).width /
                           showArea(StageLayout::Desktop, width, height).width);
    EXPECT_LE(frontFoot, height) << what;
    // (the action cards and their titles where they were, above the piles)
    EXPECT_LE(l.cards.front().title.y,
              l.pilesTop - pilesLowered(StageLayout::Desktop, width, height, kResourceWidth))
        << what;
  }
  // The board 640 high, where the band overlapped them, lowers them
  EXPECT_GT(pilesLowered(StageLayout::Desktop, 1024, 640, kResourceWidth), 0);
  EXPECT_GT(pilesLowered(StageLayout::Desktop, 1360, 640, kResourceWidth), 0);
  EXPECT_EQ(pilesLowered(StageLayout::Console, 400, 240, kResourceWidth), 0);
  EXPECT_EQ(pilesLowered(StageLayout::Console, 256, 192, 44), 0);
  EXPECT_EQ(pilesLowered(StageLayout::TwoScreens, 400, 240, kResourceWidth), 0);
}

// An action card's words read whole on its body at the cards' one shape
// (CardFace::kHeightPerWidth), on both consoles' top screens in their
// fonts (the DS's Silkscreen, the 3DS's Orbitron): at the size it's dealt
// and played, every line of what it does fits the cream under its art, as
// cardFace stacks them; a resource card has no words, its art down to its
// foot
TEST(TopViewsLayoutTest, ActionCardsWordsReadWholeAtTheCardsShape) {
  struct Screen {
    float width, height;
    TextMeasure measure;
  };
  const TextMeasure silkscreen{
      [](float scale) { return Scene::Font::silkscreen().lineHeight(scale); },
      [](std::string_view text, float scale) {
        return Scene::Font::silkscreen().width(text, scale);
      }};
  const TextMeasure orbitron{[](float scale) { return Scene::Font::orbitron().lineHeight(scale); },
                             [](std::string_view text, float scale) {
                               return Scene::Font::orbitron().width(text, scale);
                             }};
  for (const Screen &s : {Screen{256, 192, silkscreen}, Screen{400, 240, orbitron}}) {
    const float k = s.width / 256;
    for (const CardBox &box : {playedCardBox(StageLayout::Console, s.width, s.height),
                               dealtCardBox(StageLayout::Console, s.width, s.height, 0, 2)})
      for (int c = kResources; c < Art::kCards; ++c) {
        const auto card = static_cast<Art::Card>(c);
        ASSERT_TRUE(CardFace::hasWords(card));
        const CardWordsFit fit = cardWordsFit(card, box.width, k, s.measure);
        EXPECT_TRUE(fit.whole) << s.width << " " << box.width << " " << Art::fileOf(card);
        EXPECT_GE(fit.scale, 1) << s.width; // (no smaller than the bottom screen's words)
      }
  }
}

// A home paying one, and two in a row (the die out once), for you and for
// a bot (its quicker pace), the star's choice made at once
TEST_F(TopViewsTest, AHomePayFromStartToEnd) {
  pictures.homeDie = pictures.column = pictures.hexRing = pictures.hexTile;
  for (const int face : {0, 3, kResources}) {
    for (const int player : {0, 2}) {
      for (const int pays : {1, 2}) {
        HomePayShow show;
        std::vector<TableGame::Played> rolls(static_cast<std::size_t>(pays),
                                             {player, Action{Action::Kind::RollHomeDie, face}});
        show.saw(rolls, state, 0, 0);
        if (face == kResources)
          show.saw({{player, Action{Action::Kind::ChooseHome, 2}}}, state, 0, 0);
        frames(every(-0.5, show.beats().seconds(pays) + 0.5), [&](const TopFrame &f) {
          show.update(f.now);
          drawHomePay(f, show, state, player == 0);
        });
      }
    }
  }
}

// A player choosing what a star or salvage gives: the screen says so where
// the card will be, but not under a banner (CHOOSE A RESOURCE, or whom the
// game waits for), whose band is over the same place
TEST_F(TopViewsTest, ChoosingIsntSaidUnderABanner) {
  pictures.homeDie = pictures.column = pictures.hexRing = pictures.hexTile;
  HomePayShow pay;
  pay.saw({{2, Action{Action::Kind::RollHomeDie, kResources}}}, state, 0, 0);
  State finding = state;
  finding.turn = 2;
  finding.phase = Phase::Salvage;
  finding.salvageLeft = 2;
  SalvageShow salvage;
  salvage.saw({}, finding, 0, 0);
  salvage.begin(0);
  double now = 0;
  for (; now < 9 && !(pay.waitingForChoice(now) && salvage.waitingForChoice(now)); now += 0.05) {
    pay.update(now);
    salvage.update(now);
  }
  ASSERT_LT(now, 9);
  const auto says = [&](bool bannerOver, const std::function<void(const TopFrame &)> &draw) {
    renderer->beginFrame(camera, {});
    TopFrame f{*renderer, renderer->overlay(),  camera,   400,
               240,       StageLayout::Console, pictures, names,
               now};
    f.bannerOver = bannerOver;
    draw(f);
    const bool said = hasText(f.overlay, "Choosing...");
    renderer->endFrame();
    return said;
  };
  const auto drawPay = [&](const TopFrame &f) { drawHomePay(f, pay, state, false); };
  const auto drawPicks = [&](const TopFrame &f) { drawSalvage(f, salvage, finding, 0); };
  EXPECT_TRUE(says(false, drawPay));
  EXPECT_TRUE(says(false, drawPicks));
  EXPECT_FALSE(says(true, drawPay));
  EXPECT_FALSE(says(true, drawPicks));
}

// What a home's card gives ("+1 Food") over a desktop's board: white, on a
// dark band just round its letters, darker than the last move's, so it reads
// over the board's tiles (it was a grey that faded into them); on a
// console's screen as it was, in the words' colour with no band
TEST_F(TopViewsTest, ACaptionOverTheBoardIsWhiteOnADarkBand) {
  pictures.homeDie = pictures.column = pictures.hexRing = pictures.hexTile;
  for (const auto &[stage, width, height] : {std::tuple{StageLayout::Desktop, 1104.0f, 900.0f},
                                             std::tuple{StageLayout::Desktop, 1024.0f, 640.0f},
                                             std::tuple{StageLayout::Console, 400.0f, 240.0f}}) {
    HomePayShow show;
    show.saw({{2, Action{Action::Kind::RollHomeDie, 0}}}, state, 0, 0);
    bool seen = false;
    for (const double now : every(0, show.beats().seconds(1))) {
      renderer->beginFrame(camera, {});
      const TopFrame f{
          *renderer, renderer->overlay(), camera, width, height, stage, pictures, names, now};
      show.update(now);
      drawHomePay(f, show, state, false);
      const auto found = std::ranges::find_if(f.overlay.texts(), [](const Scene::Overlay::Text &t) {
        return t.text.starts_with("+1 ");
      });
      const Scene::Overlay::Text *gives = found == f.overlay.texts().end() ? nullptr : &*found;
      if (gives && gives->colour.a == 255) {
        seen = true;
        const Scene::Overlay::Ink ink = Scene::Overlay::inkOf(gives->text, gives->scale);
        const float left = gives->x + ink.left, top = gives->y + ink.top;
        // (the band's corners: the overlay's shapes in the band's colour)
        float bandLeft = width, bandTop = height, bandRight = 0, bandBottom = 0;
        for (const Scene::Overlay::Vertex &v : f.overlay.triangles())
          if (v.colour == Palette::withAlpha(Palette::kBand, kCaptionBandAlpha)) {
            bandLeft = std::min(bandLeft, v.x);
            bandTop = std::min(bandTop, v.y);
            bandRight = std::max(bandRight, v.x);
            bandBottom = std::max(bandBottom, v.y);
          }
        if (stage == StageLayout::Desktop) {
          EXPECT_EQ(gives->colour, (Scene::Colour{255, 255, 255})) << width;
          EXPECT_LT(bandLeft, left) << width;
          EXPECT_LT(bandTop, top) << width;
          EXPECT_GT(bandRight, left + ink.width) << width;
          EXPECT_GT(bandBottom, top + ink.height) << width;
        } else {
          EXPECT_EQ(gives->colour, Palette::kWords);
          EXPECT_GT(bandLeft, bandRight); // (no band)
        }
      }
      renderer->endFrame();
    }
    EXPECT_TRUE(seen) << width;
  }
}

// The views a player opens and who goes first grow on a desktop's wide board
// as the shows of a moment do (grownShowArea): another player's panel, Show
// resources' cards and their titles, who goes first's words, and the roll's
// badge, twice a 3DS's at 1440 x 900 (UI size 1), where they were a 3DS's
// (the badge half as big again); a console's and the two screens' are as
// they were
TEST_F(TopViewsTest, TheOpenedViewsAndTheRollsGrowOnADesktop) {
  PlayerView view;
  view.player = 1;
  view.points = 4;
  view.resourceCards = 5;
  view.actionCards = 2;
  Player player = state.player[0];
  player.resources = {3, 7, 1, 0, 5};
  player.contracts = {kEnforcerCard, kSupplyDropCard};
  CardsShow cards;
  cards.open(0);
  FirstRoll roll;
  roll.first = 1;
  roll.rounds = {{3, 6, 3, 2}};
  FirstRollShow first;
  first.start(roll, 4, 1.0 / 30, 0);
  const Scene::Transform table;
  // (the scale the player's name, the cards' titles and who goes first's
  // title are drawn at, each a 3DS's times `grown`)
  for (const auto &[stage, width, height, grown] :
       {std::tuple{StageLayout::Desktop, 1104.0f, 900.0f, 2.0f},
        std::tuple{StageLayout::Console, 400.0f, 240.0f, 1.0f},
        std::tuple{StageLayout::TwoScreens, 400.0f, 240.0f, 1.0f}}) {
    const float k = 400.0f / 256 * grown; // (the 3DS's 1.5625, grown)
    const auto frame = [&](const std::function<void(const TopFrame &)> &draw, double now) {
      renderer->beginFrame(camera, {});
      const TopFrame f{
          *renderer, renderer->overlay(), camera, width, height, stage, pictures, names, now};
      draw(f);
      renderer->endFrame();
    };
    frame(
        [&](const TopFrame &f) {
          drawOtherPlayer(f, view, 1);
          const Scene::Overlay::Text *points = textOf(f.overlay, "4 points");
          ASSERT_NE(points, nullptr);
          EXPECT_FLOAT_EQ(points->scale, k) << width;
        },
        0);
    frame(
        [&](const TopFrame &f) {
          drawResources(f, player, cards);
          const Scene::Overlay::Text *title =
              textOf(f.overlay, Art::wordsOf(*cardOf(kEnforcerCard)).shortTitle);
          ASSERT_NE(title, nullptr);
          EXPECT_FLOAT_EQ(title->scale, grown) << width;
        },
        10);
    frame(
        [&](const TopFrame &f) {
          drawFirstRoll(f, roll, first, stage == StageLayout::Desktop ? &table : nullptr);
          const Scene::Overlay::Text *title = textOf(f.overlay, "WHO GOES FIRST");
          ASSERT_NE(title, nullptr);
          EXPECT_FLOAT_EQ(title->scale, 2 * k) << width;
        },
        1);
  }
  EXPECT_FLOAT_EQ(rollBadgeOnTable(1104, 900).grown, 2);
  EXPECT_FLOAT_EQ(rollBadgeOnTable(1104, 900).radius, 100);
}

TEST_F(TopViewsTest, ADiscoveryFromStartToEnd) {
  State after = state;
  for (Planet &planet : after.planets)
    if (!planet.flipped && planet.homeOf < 0) {
      planet.flipped = true;
      planet.kind = PlanetKind::IceMoon;
      planet.number = 5;
      break;
    }
  DiscoveryShow show;
  show.arrived(state, after, 0);
  frames(every(0, Discovery::kSeconds + 0.5), [&](const TopFrame &f) {
    show.update(f.now, nullptr);
    drawDiscovery(f, show, noCloseUp, noCloseUp);
  });
}

// A planet's flourish as it shows its face and a 6's glints as its token
// lands (PlanetFlourish), each drawn once its time comes; a moon has neither
TEST_F(TopViewsTest, ADiscoveredPlanetHasItsFlourishes) {
  const Scene::Colour water =
      Flourish::ofPlanet(Art::Face::PlanetWater, Flourish::kSecondsPlanet / 2).motes[0].colour;
  const auto drawnIn = [](const Scene::Overlay &overlay, Scene::Colour colour) {
    return std::ranges::any_of(overlay.triangles(),
                               [&](const Scene::Overlay::Vertex &v) { return v.colour == colour; });
  };
  for (const PlanetKind kind : {PlanetKind::IceMoon, PlanetKind::Moon}) {
    const bool flourishes = kind == PlanetKind::IceMoon;
    State after = state;
    const auto planet = std::ranges::find_if(
        after.planets, [](const Planet &p) { return !p.flipped && p.homeOf < 0; });
    ASSERT_NE(planet, after.planets.end());
    planet->flipped = true;
    planet->kind = kind;
    planet->number = flourishes ? 6 : 0;
    DiscoveryShow show;
    show.arrived(state, after, 0);
    bool watered = false, glinted = false;
    frames(every(0, Discovery::kSeconds + 0.5), [&](const TopFrame &f) {
      show.update(f.now, nullptr);
      drawDiscovery(f, show, noCloseUp, noCloseUp);
      const auto moment = show.moment(f.now);
      const float faceUp = moment ? moment->sinceFaceUp : -1;
      const float numberDown = moment ? moment->sinceNumber : -1;
      const bool wet = drawnIn(f.overlay, water);
      const bool gold = drawnIn(f.overlay, Palette::kHighlight);
      EXPECT_TRUE(!wet || (flourishes && faceUp > 0)) << f.now;
      EXPECT_TRUE(!gold || (flourishes && numberDown > 0)) << f.now;
      // (soon after, not only at its end)
      watered = watered || (wet && faceUp < 0.3f);
      glinted = glinted || (gold && numberDown < 0.3f);
    });
    EXPECT_EQ(watered, flourishes);
    EXPECT_EQ(glinted, flourishes);
  }
}

// Salvage over its find, yours and a bot's: the find turning over, its
// words dimming as the cards come up side by side, then off to their
// player; the tile back down once they've landed
TEST_F(TopViewsTest, ASalvageFromStartToEnd) {
  for (const int player : {0, 2}) {
    State before = state;
    before.turn = player;
    State after = before;
    for (ZoneSite &site : after.zone)
      if (!site.flipped) {
        site.flipped = true;
        site.find = Find::Salvage;
        break;
      }
    after.phase = Phase::Salvage;
    after.salvageLeft = 2;
    DiscoveryShow discovery;
    discovery.arrived(before, after, 0);
    SalvageShow salvage;
    salvage.saw({}, after, 0, 0);
    frames(every(0, 9), [&](const TopFrame &f) {
      discovery.update(f.now, nullptr);
      if (!discovery.choiceStillToShow(f.now))
        salvage.begin(f.now);
      // (the picks: yours on the picker, a bot's as its moves)
      if (player == 0 && f.now > 2 && f.now < 3)
        salvage.choosing({Resource::Water, Resource::Water}, f.now);
      if (f.now >= 3 && f.now < 3.05)
        salvage.saw({{player, Action{Action::Kind::TakeSalvage, 3}},
                     {player, Action{Action::Kind::TakeSalvage, 3}}},
                    after, 0, f.now);
      salvage.update(f.now);
      if (!salvage.on())
        discovery.release(f.now);
      drawDiscovery(f, discovery, noCloseUp, noCloseUp, salvage.dim(f.now));
      drawSalvage(f, salvage, after, 0);
    });
    EXPECT_FALSE(salvage.on());
    EXPECT_FALSE(discovery.waiting());
  }
}

TEST_F(TopViewsTest, DealtCardsOtherPlayersAndTheFirstRoll) {
  DealtShow dealt;
  dealt.deal({Art::Card::Enforcer, Art::Card::CharterOccupier}, 0);
  frames(every(0, 3), [&](const TopFrame &f) { drawDealtCards(f, dealt, 1); });
  frames(every(0, 1, 0.1), [&](const TopFrame &f) {
    drawOtherPlayer(f, viewOf(state, 2), static_cast<float>(f.now));
  });
  FirstRoll roll;
  roll.first = 1;
  roll.rounds = {{4, 6, 6, 2}, {0, 5, 3, 0}};
  FirstRollShow show;
  show.start(roll, 3, 1.0 / 30, 0);
  frames(every(0, 12, 0.1), [&](const TopFrame &f) {
    show.update(f.now);
    drawFirstRoll(f, roll, show);
  });
}

// Who goes first with two tied below the highest (the user's: two on a
// 3, nobody throwing again, looked like a bug): only the highest counts,
// so nobody throws again; once all have landed the others' numbers are
// dimmed and the screen says the rest follow round the table
TEST_F(TopViewsTest, AFirstRollWithATieBelowTheHighest) {
  FirstRoll roll;
  roll.first = 1;
  roll.rounds = {{3, 6, 3, 2}};
  FirstRollShow show;
  show.start(roll, 4, 1.0 / 30, 0);
  bool saidSo = false, landed = false;
  frames(every(0, 20, 0.1), [&](const TopFrame &f) {
    show.update(f.now);
    if (!show.allLanded())
      show.hurry(f.now); // (A: each die thrown at once)
    drawFirstRoll(f, roll, show);
    if (!show.allLanded() || show.sorted(f.now) <= 0)
      return;
    landed = true;
    for (const Scene::Overlay::Text &text : f.overlay.texts()) {
      saidSo = saidSo || text.text == "the rest follow round the table";
      if (text.text == "3" || text.text == "2") {
        EXPECT_EQ(text.colour, Palette::kDimWords) << text.text;
      }
      if (text.text == "6") {
        EXPECT_EQ(text.colour, Palette::kHighlight);
      }
    }
  });
  EXPECT_TRUE(landed);
  EXPECT_TRUE(saidSo);
  EXPECT_EQ(show.round(), 0); // (no second round)
}

// The order of play between devices: every roll places someone, so once
// all have landed none is dimmed (the highest still lit), the tie's first
// throw included, and the screen says the roll orders everyone
TEST_F(TopViewsTest, TheOrderOfPlayDimsNoRoll) {
  FirstRoll roll;
  roll.first = 0;
  roll.rounds = {{6, 4, 4, 2}, {0, 5, 3, 0}};
  roll.ordersEveryone = true;
  FirstRollShow show;
  show.start(roll, 4, 1.0 / 30, 0);
  bool saidSo = false, landed = false;
  frames(every(0, 25, 0.1), [&](const TopFrame &f) {
    show.update(f.now);
    if (!show.allLanded())
      show.hurry(f.now);
    drawFirstRoll(f, roll, show);
    if (!show.allLanded() || show.sorted(f.now) <= 0)
      return;
    landed = true;
    for (const Scene::Overlay::Text &text : f.overlay.texts()) {
      saidSo = saidSo || text.text == "the roll orders everyone";
      if (text.text == "5" || text.text == "3" || text.text == "2") {
        EXPECT_EQ(text.colour, Palette::kWords) << text.text;
      }
      if (text.text == "6") {
        EXPECT_EQ(text.colour, Palette::kHighlight);
      }
    }
  });
  EXPECT_TRUE(landed);
  EXPECT_TRUE(saidSo);
}

TEST_F(TopViewsTest, ARollsPayFromStartToEnd) {
  for (Planet &planet : state.planets)
    if (!planet.flipped && planet.homeOf < 0) {
      planet.flipped = true;
      planet.kind = PlanetKind::LushPlanet;
      planet.number = 8;
      state.stations.push_back({.at = {planet.hex, 0}, .owner = 0, .colony = true});
      state.stations.push_back({.at = {planet.hex, 3}, .owner = 2});
      break;
    }
  RollPayShow show;
  show.saw({{1, Action{Action::Kind::Roll, 4, 4}}}, state, 0);
  show.start(0);
  ASSERT_EQ(show.cards().size(), 3u); // (a colony's two, a station's one)
  frames(every(-0.2, show.seconds() + 0.3), [&](const TopFrame &f) {
    show.update(f.now);
    drawRollPay(f, show, state, 0);
  });
}

TEST_F(TopViewsTest, TheStartingHandDealtFromStartToEnd) {
  Settings settings = agreedRules(boardR3());
  settings.startCards = 3;
  const State dealing = newGame(4, settings, 1);
  constexpr int kCards = 4 * 3;
  std::vector<TableGame::Played> deal;
  deal.reserve(kCards);
  for (int i = 0; i < kCards; ++i)
    deal.push_back({-1, Action{Action::Kind::DealStartCard, (i * 2) % kResources}});
  for (const int you : {0, -1}) { // (playing, and watching)
    RollPayShow show;
    show.saw(deal, dealing, 0);
    show.start(0);
    frames(every(-0.2, show.seconds() + 0.3), [&](const TopFrame &f) {
      show.update(f.now);
      drawRollPay(f, show, dealing, you);
    });
  }
}

TEST_F(TopViewsTest, ACardPlayedFromStartToEnd) {
  for (const int player : {0, 2}) {
    CardPlayShow show;
    show.saw({{player, Action{Action::Kind::PlaySupplyDrop, 0, 1}}}, 0);
    frames(every(-0.2, CardPlayShow::kSeconds + 0.2), [&](const TopFrame &f) {
      show.update(f.now);
      drawCardPlay(f, show, state, 0);
    });
  }
}

TEST_F(TopViewsTest, APickFromStartToEnd) {
  PickShow pick;
  pick.show(Resource::Food, 0);
  frames(every(0, 1, 0.05), [&](const TopFrame &f) {
    if (f.now > 0.5)
      pick.show(Resource::Crystals, f.now);
    drawPick(f, pick, "Your home pays 1", state.player[0].resources, state.settings, {255, 80, 80});
  });
}

// How a show dims the board behind it: drawn over a white one, its cards'
// icons white squares
class BoardDimTest : public TopViewsTest {
protected:
  void SetUp() override {
    TopViewsTest::SetUp();
    if (IsSkipped())
      return;
    camera = gameCamera(0);
    pictures.homeDie = pictures.hexTile;
    for (std::size_t c = 0; c < pictures.cardLayers.size(); ++c)
      pictures.cardLayers[c] =
          renderer->load(CardFace::layersMesh(static_cast<Art::Card>(c)).data());
    pictures.cardIconSquares.fill(pictures.pictureSquare);
    pictures.resourceWidth = 32;
    board = renderer->load(Scene::MeshBuilder().box({}, {40, 1, 40}).data());
  }
  void everyShowDimsTheWholeBoardTheSame();
  // How bright the board is under `draw` at `now` (255: undimmed), read at
  // the screen's sides, clear of every show, and the same all down them
  int boardUnder(double now, const std::function<void(const TopFrame &)> &draw) {
    renderer->beginFrame(camera, {});
    const TopFrame f{*renderer, renderer->overlay(),  camera,   256,
                     192,       StageLayout::Console, pictures, names,
                     now};
    renderer->draw(board, Scene::Transform::scaling({1, piecesStand, 1}),
                   {.shading = Scene::Material::Shading::Unlit});
    draw(f);
    renderer->endFrame();
    const int first = redAt(3, 60);
    for (const auto &[x, y] : {std::pair{253.0f, 60.0f}, {3.0f, 100.0f}, {253.0f, 189.0f}})
      EXPECT_NEAR(redAt(x, y), first, 1) << x << ", " << y;
    return first;
  }
  // ...and how bright `card`'s icon was, in front of its layers, in `box`
  int iconOn(Art::Card card, const CardBox &box) const {
    const Art::CardArea icon = CardFace::iconOf(card);
    const float u = box.width / Art::kCardWidth;
    return redAt(box.x + (icon.x + icon.width / 2) * u, box.y + (icon.y + icon.height / 2) * u);
  }
  int redAt(float x, float y) const { return Scene::Desktop::readPixel(*renderer, x, y).r; }
  int dimmed() { return boardUnder(0, drawDimmedBoard); }

  static constexpr int kUndimmed = 255;
  // A slab past the screen's edges, its top this high: in the game's look as
  // near at the screen's foot as any piece comes (none stands that far down)
  float piecesStand = 0.35f;
  Scene::Mesh board;
};

void BoardDimTest::everyShowDimsTheWholeBoardTheSame() {
  const int dim = dimmed();
  EXPECT_LT(dim, kUndimmed / 2);

  CardPlayShow play;
  play.saw({{1, Action{Action::Kind::PlaySupplyDrop, 0, 1}}}, 0);
  double now = 0;
  const auto until = [&now](const std::function<bool()> &held) {
    for (now = 0; now < 10 && !held(); now += 0.05) {
    }
    ASSERT_LT(now, 10);
  };
  until([&] {
    play.update(now);
    const auto m = play.at(now);
    return m && m->words >= 1;
  });
  EXPECT_NEAR(boardUnder(now, [&](const TopFrame &f) { drawCardPlay(f, play, state, 0); }), dim, 1);
  EXPECT_EQ(iconOn(Art::Card::SupplyDrop, playedCardBox(StageLayout::Console, 256, 192)),
            kUndimmed);

  PickShow pick;
  pick.show(Resource::Food, 0);
  EXPECT_NEAR(boardUnder(2,
                         [&](const TopFrame &f) {
                           drawPick(f, pick, "Your home pays 1", {}, state.settings, {});
                         }),
              dim, 1);
  EXPECT_EQ(
      iconOn(static_cast<Art::Card>(Resource::Food), pickCardBox(StageLayout::Console, 256, 192)),
      kUndimmed);

  HomePayShow pay;
  pay.saw({{1, Action{Action::Kind::RollHomeDie, 0}}}, state, 0, 0);
  until([&] {
    pay.update(now);
    const auto card = pay.card(now);
    return card && card->words >= 1;
  });
  EXPECT_NEAR(boardUnder(now, [&](const TopFrame &f) { drawHomePay(f, pay, state, false); }), dim,
              1);

  State after = state;
  const auto found = std::ranges::find_if(
      after.planets, [](const Planet &planet) { return !planet.flipped && planet.homeOf < 0; });
  ASSERT_NE(found, after.planets.end());
  found->flipped = true;
  DiscoveryShow discovery;
  discovery.arrived(state, after, 0);
  until([&] {
    discovery.update(now, nullptr);
    const auto m = discovery.moment(now);
    return m && m->named >= 1;
  });
  EXPECT_NEAR(
      boardUnder(now,
                 [&](const TopFrame &f) { drawDiscovery(f, discovery, noCloseUp, noCloseUp); }),
      dim, 1);
}

// Every show that dims the board dims it as much, and all of it (a home's
// pay once left the nearest tiles bright), its cards undimmed in front
TEST_F(BoardDimTest, EveryShowDimsTheWholeBoardTheSame) { everyShowDimsTheWholeBoardTheSame(); }

// Another's find dims the board less than yours (lighter: Discovery's
// kBots), and its tile is drawn smaller
TEST_F(BoardDimTest, AnothersFindDimsTheBoardLess) {
  State after = state;
  const auto found = std::ranges::find_if(
      after.planets, [](const Planet &planet) { return !planet.flipped && planet.homeOf < 0; });
  ASSERT_NE(found, after.planets.end());
  found->flipped = true;
  State before = state;
  before.turn = 0;
  const auto named = [&](std::optional<int> you) {
    DiscoveryShow discovery;
    discovery.arrived(before, after, 0, you);
    double now = 0;
    for (; now < 10; now += 0.05) {
      discovery.update(now, nullptr);
      const auto m = discovery.moment(now);
      if (m && m->named >= 1)
        break;
    }
    // (how bright the board, and how much of the screen's middle row the
    // tile covers: unlike the board's colour)
    const int board = boardUnder(
        now, [&](const TopFrame &f) { drawDiscovery(f, discovery, noCloseUp, noCloseUp); });
    int tile = 0;
    for (float x = 0; x < 256; ++x)
      if (std::abs(redAt(x, 96) - board) > 8)
        ++tile;
    return std::pair{board, tile};
  };
  const auto [yoursBoard, yoursTile] = named(0);
  const auto [anothersBoard, anothersTile] = named(1);
  EXPECT_NEAR(yoursBoard, dimmed(), 1);
  EXPECT_GT(anothersBoard, yoursBoard + 20);
  EXPECT_LT(anothersBoard, kUndimmed);
  EXPECT_LT(anothersTile, yoursTile);
  EXPECT_GT(anothersTile, yoursTile / 2);
}

// ...however near a desktop's player looks at it: zoomed in, the nearest
// tiles came in front of the dimming, and of a home's die
TEST_F(BoardDimTest, EveryShowDimsTheWholeBoardHoweverNearTheLook) {
  const Scene::Camera game = camera;
  ViewControl view;
  view.zoom(game, 40);
  piecesStand = BoardPieces::kColonyTop;
  for (const float tilt : {0.0f, -90.0f, 90.0f}) {
    view.orbit(game, 0, tilt);
    camera = fittedTo(view.apply(game), 392.0f / 450); // (a small window's)
    everyShowDimsTheWholeBoardTheSame();
  }
}

// Show resources dims it as much, coming in with the first card and going
// out with the last; cards gained, flying in from the board's tiles, leave
// it as it is
TEST_F(BoardDimTest, ShowResourcesDimsTheBoardAsItsCardsComeAndGo) {
  const int dim = dimmed();
  CardsShow cards;
  cards.open(0);
  Player player = state.player[0];
  player.resources = {3, 2, 1, 1, 5}; // (12 cards)
  const auto behindCards = [&](double now) {
    return boardUnder(now, [&](const TopFrame &f) { drawResources(f, player, cards); });
  };
  const auto partWay = [&](int bright) { return bright > dim + 20 && bright < kUndimmed - 20; };
  constexpr double kCard = CardsShow::kSecondsCard;
  EXPECT_EQ(behindCards(0), kUndimmed);
  EXPECT_TRUE(partWay(behindCards(kCard / 2)));
  EXPECT_NEAR(behindCards(kCard), dim, 1);
  EXPECT_NEAR(behindCards(5), dim, 1);
  // (its middle pile in front)
  EXPECT_EQ(iconOn(static_cast<Art::Card>(2), {112, 138, 32, 48}), kUndimmed);
  cards.close(10);
  EXPECT_NEAR(behindCards(10 + kCard), dim, 1); // (the first card gone, the last still in)
  const double lastGone = 10 + kCard + CardsShow::kStagger * 11;
  EXPECT_TRUE(partWay(behindCards(lastGone - kCard / 2)));
  EXPECT_EQ(behindCards(lastGone + 0.05), kUndimmed);

  HandShow hand;
  Resources added{};
  added[0] = 1;
  hand.gained(added);
  hand.start(0);
  EXPECT_EQ(boardUnder(1, [&](const TopFrame &f) { drawGained(f, {2, 0, 1, 4, 0}, hand); }),
            kUndimmed);
}

TEST_F(TopViewsTest, CardsGainedFromStartToEnd) {
  HandShow hand;
  Resources added{};
  added[0] = 1;
  added[3] = 2;
  hand.gained(added);
  hand.start(0);
  Resources held{2, 0, 1, 4, 0};
  frames(every(-0.1, 2.5, 0.05), [&](const TopFrame &f) { drawGained(f, held, hand); });
}

// The HUD: the bars, the outline between rows, points popping, the corners,
// the last move and who won
TEST_F(TopViewsTest, TheHudDraws) {
  ScorePops pops;
  pops.saw({0, 0, 0, 0}, {0, 0, 0, 0}, 0);
  pops.saw({3, 1, 0, 2}, {1, 0, 0, 0}, 0);
  State won = state;
  won.winner = 2;
  frames(every(0, 1, 0.1), [&](const TopFrame &f) {
    drawHud(f, f.now < 0.5 ? state : won,
            {.outlineRow = static_cast<float>(f.now) * 3,
             .badgesOf = 0,
             .pops = &pops,
             .lastMove = "Lyra builds a station.",
             .winner = "Vega wins!"});
  });
}
