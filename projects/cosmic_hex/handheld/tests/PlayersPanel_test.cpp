// The other players docked at a glance (PlayersPanel), on a desktop's
// panel in its own font: every row inside the panel under its heading, for
// one to three other players; in each row nothing overlaps, the longest
// short name fits and the cards fit their room, as tall as the row and
// big enough to read; every count is drawn where the layout says; only
// rows with a player are drawn; a hand of none still shows its place,
// greyed; a colony isn't a station's square; and the key changes with
// what the panel shows, and only with that
#include <CosmicHex/Handheld/PlayersPanel.hpp>

#include <CosmicHex/Handheld/CardFace.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <ScratchPadd/Scene/Overlay.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using Box = PlayersPanelLayout::Box;

namespace {

// The dock's panel (ScreenLayout.hpp's kDockPanels: the touch panel's
// width), and smaller and larger ones. At UI size 2 the dock shows the
// same pixels, each two points across, so its layout is UI size 1's; a
// panel of twice the pixels is laid out too
constexpr int kWidth = 320, kHeight = 152;
struct PanelSize {
  int width, height;
};

bool overlap(const Box &a, const Box &b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
bool inside(const Box &inner, const Box &outer) {
  return inner.x >= outer.x - 0.01f && inner.y >= outer.y - 0.01f &&
         inner.x + inner.w <= outer.x + outer.w + 0.01f &&
         inner.y + inner.h <= outer.y + outer.h + 0.01f;
}

// A player with something of everything: past what's fanned, badges, and
// pieces past nine
PlayerView playerWith(int player, int cards) {
  PlayerView view;
  view.player = player;
  view.points = 9;
  view.resourceCards = view.actionCards = cards;
  view.badges = 2;
  view.ships = view.stations = view.colonies = 12;
  return view;
}

// The pixels inside `box`, row by row
std::vector<Canvas::Colour> pixelsIn(const Canvas &canvas, const Box &box) {
  std::vector<Canvas::Colour> out;
  for (int y = static_cast<int>(box.y); y < static_cast<int>(box.y + box.h); ++y)
    for (int x = static_cast<int>(box.x); x < static_cast<int>(box.x + box.w); ++x)
      out.push_back(canvas.at(x, y));
  return out;
}

class PlayersPanelLayoutTest : public testing::TestWithParam<PanelSize> {};

// The panel drawn for `others`, the second player's turn, 12 to win
Canvas drawn(const std::vector<PlayerView> &others, const PlayerNames &names) {
  CardSprites backs(0);
  Canvas canvas(kWidth, kHeight);
  drawPlayersPanel(canvas, others, names, 1, 12, backs);
  return canvas;
}

} // namespace

TEST_P(PlayersPanelLayoutTest, EverythingInItsPlace) {
  const auto [width, height] = GetParam();
  const PlayersPanelLayout l = playersPanelLayout(width, height);
  const Box panel{0, 0, static_cast<float>(width), static_cast<float>(height)};
  // The rows under the heading, inside the panel, apart
  for (std::size_t i = 0; i < l.rows.size(); ++i) {
    EXPECT_TRUE(inside(l.rows[i], panel)) << i;
    EXPECT_GE(l.rows[i].y, l.heading.bottom) << i;
    if (i > 0) {
      EXPECT_FALSE(overlap(l.rows[i - 1], l.rows[i])) << i;
    }
  }
  // In a row: every part inside it, none over another
  const Box row{0, 0, l.rows[0].w, l.rows[0].h};
  std::vector<Box> parts{l.name, l.dashes, l.points};
  for (std::size_t g = 0; g < PlayersPanelLayout::kGroups; ++g) {
    parts.push_back(l.pictures[g]);
    if (g != PlayersPanelLayout::Badges) {
      parts.push_back(l.counts[g]);
    } else {
      EXPECT_EQ(l.counts[g].w, 0) << "the badges have no count";
    }
  }
  for (std::size_t a = 0; a < parts.size(); ++a) {
    EXPECT_TRUE(inside(parts[a], row)) << a;
    EXPECT_GT(parts[a].w, 0) << a;
    for (std::size_t b = a + 1; b < parts.size(); ++b) {
      EXPECT_FALSE(overlap(parts[a], parts[b])) << a << " over " << b;
    }
  }
  // The longest short name, two-digit counts and the cards fit their room
  const std::string longest(PlayerNames::kShortLetters, 'M');
  EXPECT_LE(ScratchPadd::Scene::Overlay::textWidth(longest), l.name.w + 0.01f);
  EXPECT_LE(ScratchPadd::Scene::Overlay::textWidth("88"),
            l.counts[PlayersPanelLayout::Ships].w + 0.01f);
  EXPECT_GE(l.cardWidth, 8); // (a back still reads as a card)
  EXPECT_EQ(l.cardHeight, CardFace::heightOf(l.cardWidth));
  for (const auto group : {PlayersPanelLayout::Resources, PlayersPanelLayout::Actions}) {
    EXPECT_LE(static_cast<float>(l.cardHeight), l.pictures[group].h + 0.01f);
    EXPECT_LE(static_cast<float>(l.cardWidth) + l.fanStep * (PlayersPanelLayout::kBacksFanned - 1),
              l.pictures[group].w + 0.01f);
    // (the hands taller than the second line's pictures, right of the rest)
    EXPECT_GT(static_cast<float>(l.cardHeight), l.pictures[PlayersPanelLayout::Ships].h) << group;
    EXPECT_GE(l.pictures[group].x, l.points.x + l.points.w) << group;
    EXPECT_GE(l.pictures[group].x,
              l.counts[PlayersPanelLayout::Colonies].x + l.counts[PlayersPanelLayout::Colonies].w)
        << group;
  }
}

// The dock's height, a little less and more, and twice the dock's pixels
INSTANTIATE_TEST_SUITE_P(Sizes, PlayersPanelLayoutTest,
                         testing::Values(PanelSize{kWidth, 140}, PanelSize{kWidth, kHeight},
                                         PanelSize{kWidth, 180},
                                         PanelSize{2 * kWidth, 2 * kHeight}));

// On the dock's panel, a card back reads at UI size 1: at least 18
// pixels (points) across, half as wide again as the first panel's 13
TEST(PlayersPanelTest, TheBacksAreBigEnoughToRead) {
  const PlayersPanelLayout l = playersPanelLayout(kWidth, kHeight);
  EXPECT_GE(l.cardWidth, 18);
  EXPECT_GE(l.fanStep, 5); // (each card under the next still shows)
}

// One to three other players (a game of two to four): a row drawn for
// each, the rows past them left as the panel's ground; each count drawn
// in its place (a different count, different pixels there and only in
// that row)
TEST(PlayersPanelTest, ARowForEachOtherPlayerAndTheirCounts) {
  const PlayerNames names = PlayerNames::ofTable(4, {"You", "Vega", "Lyra", "MMMMMMMMMM"},
                                                 {true, false, false, false}, 0);
  const PlayersPanelLayout l = playersPanelLayout(kWidth, kHeight);
  for (int count = 1; count <= PlayersPanelLayout::kRows; ++count) {
    std::vector<PlayerView> others;
    for (int p = 1; p <= count; ++p)
      others.push_back(playerWith(p, 7));
    CardSprites backs(0);
    Canvas canvas(kWidth, kHeight);
    drawPlayersPanel(canvas, others, names, 1, 12, backs);
    TestPictures::writeOut(canvas, "players_panel_" + std::to_string(count) + ".ppm");
    const Canvas::Colour ground = canvas.at(0, 0);
    for (int r = 0; r < PlayersPanelLayout::kRows; ++r) {
      const std::vector<Canvas::Colour> pixels =
          pixelsIn(canvas, l.rows[static_cast<std::size_t>(r)]);
      const bool blank = std::all_of(pixels.begin(), pixels.end(),
                                     [&](const Canvas::Colour &c) { return c == ground; });
      EXPECT_EQ(blank, r >= count) << count << " others, row " << r;
    }
  }
  // Each count changed in the second row: its pixels change, the first row's don't
  const std::vector<PlayerView> before{playerWith(1, 7), playerWith(2, 7)};
  const Canvas was = drawn(before, names);
  const auto changed = [&](PlayersPanelLayout::Group group, auto &&change) {
    std::vector<PlayerView> after = before;
    change(after[1]);
    const Canvas now = drawn(after, names);
    EXPECT_NE(pixelsIn(was, l.inRow(1, l.counts[group])),
              pixelsIn(now, l.inRow(1, l.counts[group])))
        << group;
    EXPECT_EQ(pixelsIn(was, l.rows[0]), pixelsIn(now, l.rows[0])) << group;
  };
  changed(PlayersPanelLayout::Resources, [](PlayerView &v) { v.resourceCards = 3; });
  changed(PlayersPanelLayout::Actions, [](PlayerView &v) { v.actionCards = 0; });
  changed(PlayersPanelLayout::Ships, [](PlayerView &v) { v.ships = 1; });
  changed(PlayersPanelLayout::Stations, [](PlayerView &v) { v.stations = 2; });
  changed(PlayersPanelLayout::Colonies, [](PlayerView &v) { v.colonies = 3; });
  // ...and the points and the badges, in their own places
  std::vector<PlayerView> after = before;
  after[1].points = 4;
  after[1].badges = 1;
  const Canvas now = drawn(after, names);
  EXPECT_NE(pixelsIn(was, l.inRow(1, l.points)), pixelsIn(now, l.inRow(1, l.points)));
  EXPECT_NE(pixelsIn(was, l.inRow(1, l.dashes)), pixelsIn(now, l.inRow(1, l.dashes)));
  const Box badges = l.inRow(1, l.pictures[PlayersPanelLayout::Badges]);
  EXPECT_NE(pixelsIn(was, badges), pixelsIn(now, badges));
}

// A hand of none keeps its place: a back there, greyed (not the row's
// ground, and not as a hand of one is drawn), so the columns read the
// same in every row
TEST(PlayersPanelTest, AHandOfNoneIsGreyedInItsPlace) {
  const PlayerNames names = PlayerNames::ofTable(2, {"You", "Vega"}, {true, false}, 0);
  const PlayersPanelLayout l = playersPanelLayout(kWidth, kHeight);
  PlayerView none = playerWith(1, 0), one = playerWith(1, 1);
  const Canvas noneDrawn = drawn({none}, names), oneDrawn = drawn({one}, names);
  for (const auto group : {PlayersPanelLayout::Resources, PlayersPanelLayout::Actions}) {
    const Box box = l.inRow(0, l.pictures[group]);
    const std::vector<Canvas::Colour> pixels = pixelsIn(noneDrawn, box);
    const Canvas::Colour ground =
        noneDrawn.at(static_cast<int>(box.x) - 1, static_cast<int>(box.y));
    EXPECT_TRUE(std::any_of(pixels.begin(), pixels.end(), [&](const Canvas::Colour &c) {
      return c != ground;
    })) << group;
    EXPECT_NE(pixels, pixelsIn(oneDrawn, box)) << group;
  }
}

// The player's colour's columns across a picture's top and foot rows: a
// colony stands taller than a station, its roof narrower than its body
// (the board's boxes from the side); a station is as wide at its top as
// at its foot
TEST(PlayersPanelTest, AColonyIsNotAStationsSquare) {
  const PlayerNames names = PlayerNames::ofTable(2, {"You", "Vega"}, {true, false}, 0);
  const PlayersPanelLayout l = playersPanelLayout(kWidth, kHeight);
  const Canvas canvas = drawn({playerWith(1, 3)}, names);
  const Canvas::Colour colour =
      canvas.at(static_cast<int>(l.rows[0].x) + 1, static_cast<int>(l.rows[0].y + l.rows[0].h / 2));
  struct Extent {
    int top = -1, foot = -1, topWide = 0, footWide = 0;
  };
  const auto extentIn = [&](const Box &box) {
    Extent e;
    for (int y = static_cast<int>(box.y); y < static_cast<int>(box.y + box.h); ++y) {
      int wide = 0;
      for (int x = static_cast<int>(box.x); x < static_cast<int>(box.x + box.w); ++x)
        wide += canvas.at(x, y) == colour ? 1 : 0;
      if (wide == 0)
        continue;
      if (e.top < 0) {
        e.top = y;
        e.topWide = wide;
      }
      e.foot = y;
      e.footWide = wide;
    }
    return e;
  };
  const Extent station = extentIn(l.inRow(0, l.pictures[PlayersPanelLayout::Stations]));
  const Extent colony = extentIn(l.inRow(0, l.pictures[PlayersPanelLayout::Colonies]));
  ASSERT_GE(station.top, 0);
  ASSERT_GE(colony.top, 0);
  EXPECT_EQ(station.topWide, station.footWide);
  EXPECT_LT(colony.topWide, colony.footWide);
  EXPECT_GT(colony.foot - colony.top, station.foot - station.top);
}

// The key follows what's shown: a count, the points, the badges, whose turn
// it is; not what isn't (their planets and Charters, on the full view)
TEST(PlayersPanelTest, TheKeyChangesWithWhatItShows) {
  const std::vector<PlayerView> others{playerWith(1, 3), playerWith(2, 5)};
  const std::vector<int> key = playersPanelKey(others, 0, 12);
  EXPECT_EQ(playersPanelKey(others, 0, 12), key);
  const auto keyAfter = [&](auto &&change) {
    std::vector<PlayerView> after = others;
    change(after[1]);
    return playersPanelKey(after, 0, 12);
  };
  EXPECT_NE(keyAfter([](PlayerView &v) { ++v.resourceCards; }), key); // (a trade, a steal)
  EXPECT_NE(keyAfter([](PlayerView &v) { ++v.actionCards; }), key);
  EXPECT_NE(keyAfter([](PlayerView &v) { ++v.points; }), key);
  EXPECT_NE(keyAfter([](PlayerView &v) { --v.badges; }), key);
  EXPECT_NE(keyAfter([](PlayerView &v) { --v.ships; }), key);
  EXPECT_NE(keyAfter([](PlayerView &v) { ++v.stations; }), key);
  EXPECT_NE(keyAfter([](PlayerView &v) { ++v.colonies; }), key);
  EXPECT_NE(playersPanelKey(others, 1, 12), key); // (whose turn: the outline)
  EXPECT_EQ(keyAfter([](PlayerView &v) { v.planets.push_back({PlanetKind::GasGiant, 8, false}); }),
            key);
  EXPECT_EQ(keyAfter([](PlayerView &v) { v.charters.push_back(Art::Card::CharterOccupier); }), key);
}
