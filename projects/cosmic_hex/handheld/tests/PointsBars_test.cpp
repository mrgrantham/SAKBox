// The points bars: a row of dashes a player, a dash a point in
// their colour and grey for the rest of the target, centred; the turn's row
// outlined in a colour no player has, inside the gaps between rows
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/PointsBars.hpp>

#include <CosmicHex/Handheld/Hud.hpp>
#include <ScratchPadd/Scene/Font.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <utility>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;

namespace {
State fourPlayers(int turn) {
  State state;
  state.players = 4;
  state.turn = turn;
  return state;
}
} // namespace

TEST(PointsBarsTest, ADashAPointCentred) {
  const State state = fourPlayers(1);
  const auto bars = PointsBars::of(state, 256);
  const int target = state.settings.winPoints;
  ASSERT_EQ(bars.size(), 4u + 4u * static_cast<std::size_t>(target));
  // The dashes: centred, every row the same, grey where no points are yet
  float left = 1e9f, right = 0;
  for (std::size_t i = 4; i < bars.size(); ++i) {
    left = std::min(left, bars[i].x);
    right = std::max(right, bars[i].x + bars[i].width);
    EXPECT_EQ(bars[i].height, PointsBars::kRowHeight);
  }
  EXPECT_FLOAT_EQ(left, 256 - right);
  for (int p = 0; p < 4; ++p) {
    const int points = CosmicHex::points(state, p);
    for (int k = 0; k < target; ++k) {
      const auto &dash = bars[4 + static_cast<std::size_t>(p * target + k)];
      EXPECT_EQ(dash.colour, k < points ? BoardColours::ofPlayer(p) : PointsBars::kStillToWin)
          << "player " << p << ", dash " << k;
    }
  }
}

TEST(PointsBarsTest, TheTurnsRowIsOutlinedApart) {
  const State state = fourPlayers(2);
  const auto bars = PointsBars::of(state, 400);
  const int target = state.settings.winPoints;
  // The outline: its four sides round the turn's row, clear of the rows
  // above and below
  const auto row = [&](int p) { return bars[4 + static_cast<std::size_t>(p * target)]; };
  float top = 1e9f, bottom = 0;
  for (int i = 0; i < 4; ++i) {
    top = std::min(top, bars[static_cast<std::size_t>(i)].y);
    bottom = std::max(bottom, bars[static_cast<std::size_t>(i)].y +
                                  bars[static_cast<std::size_t>(i)].height);
    EXPECT_EQ(bars[static_cast<std::size_t>(i)].colour, PointsBars::kOutlineColour);
  }
  EXPECT_LT(top, row(2).y);
  EXPECT_GT(bottom, row(2).y + row(2).height);
  EXPECT_GE(top, row(1).y + row(1).height);
  EXPECT_LE(bottom, row(3).y);
  // A colour none of the players have
  for (int p = 0; p < kMaxPlayers; ++p) {
    EXPECT_NE(PointsBars::kOutlineColour, BoardColours::ofPlayer(p));
  }
  EXPECT_GE(PointsBars::bottom(4), row(3).y + row(3).height);
}

// The outline moving between rows: at a row's number it's round that row;
// half way, half way between
TEST(PointsBarsTest, TheOutlineMovesBetweenRows) {
  const State state = newGame(4, agreedRules(boardR3()));
  const auto top = [&](float row) { return PointsBars::of(state, 256, row).front().y; };
  const float first = PointsBars::of(state, 256).front().y;
  EXPECT_FLOAT_EQ(top(static_cast<float>(state.turn)), first);
  EXPECT_FLOAT_EQ(top(1.5f), (top(1) + top(2)) / 2);
  EXPECT_GT(top(2), top(1));
}

// Each row's words beside it (the initials left, the points right), as
// tall as the screen font's capitals, clear of the next row's in both
// consoles' fonts, and clear of the ROUND hexagon and the badges on both
// screens
TEST(PointsBarsTest, EachRowsWordsFitBesideIt) {
  using ScratchPadd::Scene::Font;
  const float pitch = PointsBars::rowTop(1) - PointsBars::rowTop(0);
  for (const Font *font : {&Font::silkscreen(), &Font::orbitron()}) {
    const float capitals = font->ink("MW12", 1).height;
    EXPECT_LE(capitals + 1, pitch); // (a pixel between one row's words and the next's)
  }
  const int target = 12;
  // (each console's top screen in its own font: the DS's Silkscreen, the
  // 3DS's Orbitron)
  for (const auto &[width, font] :
       {std::pair{256.0f, &Font::silkscreen()}, std::pair{400.0f, &Font::orbitron()}}) {
    const float k = width / 256;
    const PointsBars::Row row = PointsBars::rowOf(0, width, target);
    EXPECT_LT(row.initialsRight(), row.left);
    EXPECT_GT(row.pointsLeft(), row.left + row.width);
    // (three letters and an arrow left of it, in either font, clear of the
    // ROUND hexagon; two digits right of it clear of the first badge)
    const float roundRight = (kRoundHexagonX + 13) * k;
    EXPECT_GT(row.initialsRight() - font->width("ALT") - 6, roundRight) << width;
    const float badgeLeft = width - 38 * k - kBadgeRadius * k;
    EXPECT_LT(row.pointsLeft() + font->width("12"), badgeLeft) << width;
  }
}
