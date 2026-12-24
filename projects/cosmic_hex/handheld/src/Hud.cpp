#include <CosmicHex/Handheld/Hud.hpp>

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PointsBars.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
using Palette::faded;
using Palette::fadedIn;

namespace {

// The badges' word's middle, under them top right (a DS's pixels, scaled
// with the screen)
constexpr float kBadgesWordY = 30;
// The ROUND hexagon's word's middle, below the hexagon's (the same pixels)
constexpr float kRoundWordDown = 20;

// How big a pop draws something (ScorePops' size): its overshoot made
// plain (Settle's is a tenth: on a dash 2 pixels high, nothing to see)
float popped(float size) { return size + 3 * std::max(0.0f, size - 1); }

// Points just won popping in over their dashes: grey till its turn, then
// growing past its size in white and settling in the player's colour
void pointsPopping(const TopFrame &f, const State &state, const ScorePops &pops, float shown) {
  if (!pops.popping(f.now))
    return;
  const int target = state.settings.winPoints;
  for (int p = 0; p < state.players; ++p)
    for (int d = 0; d < target; ++d) {
      const float size = pops.dash(p, d, f.now);
      if (size == 1)
        continue;
      const PointsBars::Row row = PointsBars::rowOf(p, f.width, target);
      const float x = row.dashX(d), y = row.top;
      f.overlay.rectangle(x, y, PointsBars::kDashWidth, PointsBars::kRowHeight,
                          faded(PointsBars::kStillToWin, shown));
      const float w = PointsBars::kDashWidth * popped(size);
      const float h = PointsBars::kRowHeight * (1 + 15 * std::max(0.0f, size - 1));
      f.overlay.rectangle(x + PointsBars::kDashWidth / 2 - w / 2,
                          y + PointsBars::kRowHeight / 2 - h / 2, w, h,
                          faded(size > 1 ? Palette::kWords : BoardColours::ofPlayer(p), shown));
    }
}

// A pointy-topped hexagon's outline, 1 point wide, `radius` to its corners
void hexagonOutline(Scene::Overlay &overlay, float x, float y, float radius, Scene::Colour colour) {
  for (int i = 0; i < 6; ++i) {
    const float a = kPi / 6 + static_cast<float>(i) * kPi / 3, b = a + kPi / 3;
    overlay.line(x + radius * std::cos(a), y + radius * std::sin(a), x + radius * std::cos(b),
                 y + radius * std::sin(b), colour, 1);
  }
}

// Each row's words (the user's review: colour alone said whose row it was,
// and a score had to be counted): the player's initials left of the dashes
// in their colour, their points right of them; your row marked by a small
// arrow before your initials
void rowWords(const TopFrame &f, const State &state, const PlayerNames &names, float shown) {
  const int target = state.settings.winPoints;
  for (int p = 0; p < state.players; ++p) {
    const PointsBars::Row row = PointsBars::rowOf(p, f.width, target);
    const std::string initials = names.initialsOf(p),
                      points = std::to_string(CosmicHex::points(state, p));
    const float initialsWidth = Scene::Overlay::textWidth(initials);
    const float y = row.middleY();
    f.overlay.textCentred(row.initialsRight() - initialsWidth / 2, y, initials,
                          fadedIn(BoardColours::ofPlayer(p), shown));
    f.overlay.textCentred(
        row.pointsLeft() + Scene::Overlay::textWidth(points) / 2, y, points,
        fadedIn(p == names.person() ? Palette::kWords : Palette::kSoftWords, shown));
    if (p == names.person()) {
      constexpr float kArrowWidth = 3, kArrowHeight = 5;
      const float tip = row.initialsRight() - initialsWidth - 2;
      f.overlay.triangle(tip - kArrowWidth, y - kArrowHeight / 2, tip, y, tip - kArrowWidth,
                         y + kArrowHeight / 2, faded(Palette::kWords, shown));
    }
  }
}

// The top corners (the user's): the round top left, in a turquoise hexagon
// with ROUND under it (calmer than the roll's amber: it's always there); in
// the final round amber, with FINAL under it (the user's review: the end
// came unannounced); and the badges top right, towards the next point (3
// make one at once)
void corners(const TopFrame &f, const State &state, const HudLook &look) {
  const float k = f.k();
  Scene::Overlay &overlay = f.overlay;
  const float rx = kRoundHexagonX * k, ry = kRoundHexagonY * k;
  const bool last = state.finalRound;
  hexagonOutline(overlay, rx, ry, 13 * k,
                 faded(last ? Palette::kHighlight : Palette::kAccent, look.shown));
  overlay.textCentred(rx, ry, std::to_string(state.round), fadedIn(Palette::kWords, look.shown),
                      2.0f);
  overlay.textCentred(rx, ry + kRoundWordDown * k, last ? "FINAL" : "ROUND",
                      fadedIn(last ? Palette::kHighlight : Palette::kDimWords, look.shown));
  const int whose = look.badgesOf;
  const int badges = whose >= 0 && whose < state.players
                         ? state.player[static_cast<std::size_t>(whose)].badges
                         : 0;
  // (2.6 apart on a DS: kBadgeRadius's hexagons are 10.4 across)
  constexpr float kBadgeSpacing = 13;
  const float bx = f.width - 38 * k;
  for (int i = 0; i < 3; ++i) {
    const float x = bx + static_cast<float>(i) * kBadgeSpacing * k, y = 16 * k;
    // (a badge just won popping in)
    const float size = look.pops ? look.pops->badge(whose, i, f.now) : 1;
    if (i >= badges || size < 1)
      drawBadge(overlay, x, y, kBadgeRadius * k, false, look.shown);
    if (i < badges && size > 0)
      drawBadge(overlay, x, y, kBadgeRadius * k * popped(size), true, look.shown);
  }
  overlay.textCentred(bx + kBadgeSpacing * k, kBadgesWordY * k, "BADGES",
                      fadedIn(Palette::kDimWords, look.shown));
}

// The room at the screen's sides of the last move and the turn's line (a
// DS's pixels, times desktopGrowth)
constexpr float kLineMargin = 4;

// The last move along the bottom, on a dark band of its own (the user's
// review: drawn straight over the pieces it couldn't be read), as much
// bigger as a desktop draws its words (desktopGrowth)
void lastMove(const TopFrame &f, std::string_view words, float shown) {
  const float growth = desktopGrowth(f.stage, f.width, f.height);
  const float top = lastMoveBandTop(f.height, growth);
  f.overlay.rectangle(0, top, f.width, f.height - top,
                      faded(Palette::withAlpha(Palette::kBand, kBandAlpha), shown));
  f.overlay.textCentred(f.width / 2, (top + f.height) / 2,
                        fittedLine(words, f.width - 2 * kLineMargin * growth, growth),
                        fadedIn(Palette::kSoftWords, shown), growth);
}

// A turn just ended, on a band of its own above the last move's: its
// player's name in their colour, then what they did, cut to the screen
void turnLine(const TopFrame &f, const HudTurnLine &line, float shown) {
  const float growth = desktopGrowth(f.stage, f.width, f.height);
  const float top = turnLineBandTop(f.height, growth), bottom = lastMoveBandTop(f.height, growth);
  f.overlay.rectangle(0, top, f.width, bottom - top,
                      faded(Palette::withAlpha(Palette::kBand, kBandAlpha), shown));
  const std::string who = std::string(line.who) + ":";
  const float whoWide = Scene::Overlay::textWidth(who + " ", growth);
  const std::string what =
      fittedLine(line.what, f.width - 2 * kLineMargin * growth - whoWide, growth);
  const float left = (f.width - whoWide - Scene::Overlay::textWidth(what, growth)) / 2;
  const float y = top + (bottom - top - Scene::Overlay::lineHeight(growth)) / 2;
  f.overlay.text(left, y, who, fadedIn(BoardColours::ofPlayer(line.player), shown), growth);
  f.overlay.text(left + whoWide, y, what, fadedIn(Palette::kWords, shown), growth);
}

} // namespace

float badgesBottom(float width) {
  const float k = consoleCappedScale(width);
  return kBadgesWordY * k + Scene::Overlay::lineHeight() / 2;
}

float desktopGrowth(StageLayout stage, float width, float height) {
  if (stage != StageLayout::Desktop)
    return 1;
  constexpr float kThreeDsHeight = 240;
  return std::max(1.0f, std::min(width / kConsoleSizeUpTo, height / kThreeDsHeight));
}

float topRowsBottom(StageLayout stage, float width, float height) {
  constexpr int kMostPlayers = 4;
  // (laid out on a board as much narrower as they're drawn bigger: drawHud)
  const float scale = desktopGrowth(stage, width, height), laidOut = width / scale;
  const float k = consoleCappedScale(laidOut);
  const float word = (kRoundHexagonY + kRoundWordDown) * k + Scene::Overlay::lineHeight() / 2;
  return scale * std::max({word, badgesBottom(laidOut), PointsBars::bottom(kMostPlayers)});
}

void drawBadge(Scene::Overlay &overlay, float x, float y, float radius, bool earned, float shown) {
  if (!earned) {
    hexagonOutline(overlay, x, y, radius, faded(kEmptyBadge, shown));
    return;
  }
  const Scene::Colour yellow = faded(Palette::kHighlight, shown);
  hexagonOutline(overlay, x, y, radius, yellow);
  for (const BadgeTriangle &t : badgeStarTriangles(x, y, radius))
    overlay.triangle(t.ax, t.ay, t.bx, t.by, t.cx, t.cy, yellow);
}

float lastMoveBandTop(float height, float growth) {
  constexpr float kPadding = 2; // (above and below the line)
  return height - Scene::Overlay::lineHeight(growth) - 2 * kPadding * growth;
}

float turnLineBandTop(float height, float growth) {
  return 2 * lastMoveBandTop(height, growth) - height; // (as tall as the last move's)
}

std::string fittedLine(std::string_view words, float width, float scale) {
  if (Scene::Overlay::textWidth(words, scale) <= width)
    return std::string(words);
  static constexpr std::string_view kCut = "...";
  std::string_view kept = words;
  while (!kept.empty() &&
         Scene::Overlay::textWidth(std::string(kept) + std::string(kCut), scale) > width)
    kept.remove_suffix(1);
  while (!kept.empty() && kept.back() == ' ')
    kept.remove_suffix(1);
  return std::string(kept) + std::string(kCut);
}

std::string hudWinner(const State &state, std::string_view winLine, bool resultsOverBoard) {
  if (state.winner < 0 || resultsOverBoard)
    return {};
  return std::string(winLine);
}

void drawHud(const TopFrame &f, const State &state, const HudLook &look) {
  if (look.shown <= 0)
    return;
  // The top rows, laid out on a screen as much smaller as they're drawn
  // bigger (desktopGrowth), then scaled up together about its top left
  const float scale = desktopGrowth(f.stage, f.width, f.height);
  TopFrame top = f;
  top.width = f.width / scale;
  top.height = f.height / scale;
  const Scene::Overlay::Mark topRows = f.overlay.mark();
  for (const PointsBars::Bar &bar :
       PointsBars::of(state, static_cast<int>(top.width), look.outlineRow))
    f.overlay.rectangle(bar.x, bar.y, bar.width, bar.height, faded(bar.colour, look.shown));
  if (look.pops)
    pointsPopping(top, state, *look.pops, look.shown);
  if (look.names)
    rowWords(top, state, *look.names, look.shown);
  corners(top, state, look);
  if (scale != 1)
    f.overlay.scaleSince(topRows, scale);
  if (!look.lastMove.empty())
    lastMove(f, look.lastMove, look.shown);
  if (look.turnLine)
    turnLine(f, *look.turnLine, look.shown * look.turnLine->shown);
  if (!look.winner.empty() && state.winner >= 0) {
    // (as big as fits across: a shared win's names are longer)
    const float largest = f.width >= 400 ? 3.0f : 2.5f;
    const float fits = (f.width - 16) / ScratchPadd::Scene::Overlay::textWidth(look.winner, 1.0f);
    f.overlay.textCentred(f.width / 2, f.height / 2, look.winner,
                          fadedIn(BoardColours::ofPlayer(state.winner), look.shown),
                          std::clamp(fits, 1.0f, largest));
  }
}

} // namespace CosmicHex::Handheld
