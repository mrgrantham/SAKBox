// Hud.hpp - what's always over the board on the top screen: each player's
// points as a row of dashes (PointsBars), the player's initials to its left
// and their points to its right, your row marked; the turn's row outlined
// and the outline moving from row to row; points and badges just won
// popping in (ScorePops); the round top left in a turquoise hexagon (amber,
// FINAL, in the final round); the badges top right, towards the next
// point; the last move along the bottom on a dark band, and a bot's turn
// told in a line as it ends on a band above it; and who won, once
// someone has. It fades out and back in as a show takes the stage and
// gives it back (`shown`).
//
//   drawHud(frame, state, {.outlineRow = row, .badgesOf = 0, .pops = &pops,
//                          .names = &names, .lastMove = "Lyra builds a station.",
//                          .winner = "You win!"});
#pragma once

#include <CosmicHex/Handheld/BadgeShape.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/ScorePops.hpp>
#include <CosmicHex/Handheld/TopViews.hpp>
#include <CosmicHex/Rules.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace CosmicHex::Handheld {

// The ROUND hexagon's middle, top left, in a DS's pixels (scaled with the
// screen): the bank's place too, where what's paid to it goes
inline constexpr float kRoundHexagonX = 22, kRoundHexagonY = 19;

// An explorer badge (BadgeShape.hpp's), its hexagon `radius` from
// middle to corner
inline constexpr float kBadgeRadius = 6; // (the HUD's, a DS's pixels: room for the star)
// (`shown`: fading, 0 gone to 1 all there)
void drawBadge(ScratchPadd::Scene::Overlay &overlay, float x, float y, float radius, bool earned,
               float shown = 1);

// On a desktop's board what's drawn over it (the HUD's top rows, the last
// move and the turn's line, the banners, the words by the mouse, and the
// shows of a moment: grownShowArea) is drawn bigger the wider the board is:
// at a console's size on a board up to this wide (its UI size's units), and
// as many times bigger as the board is wider. A desktop's board is far
// wider than a 3DS's screen, which their sizes were laid out for, and they
// were small on it (the user's choice of the mockups: twice as big at
// 1440 x 900 at UI size 1, whose board is 1104 wide; 1.7 times on top of
// UI size 2 at 2560 x 1440, a board 952 wide)
inline constexpr float kConsoleSizeUpTo = 552;
// How many times bigger a desktop draws what's over its board `width` x
// `height` (its UI size's units) in layout `stage` than a 3DS's screen has
// it: one rule for the HUD's rows and the words and shows over the board.
// 1 on a console's screen and in the two screens' layout (a 3DS's top
// screen), and on a desktop's board no wider than kConsoleSizeUpTo. Never
// more than the board's height over a 3DS's: on a short, wide window the
// rows keep the share of its height they have on a 3DS, clear of a banner
// across its middle
float desktopGrowth(StageLayout stage, float width, float height);

// How far down the badges and their word reach, top right, on a screen
// `width` wide (in its pixels; a desktop's in its UI size's units) at
// their console size (desktopGrowth 1): what stays clear of them there (a
// desktop's folded dock's tab) goes under it
float badgesBottom(float width);
// ...and all the HUD's top rows, as drawn in layout `stage` (desktopGrowth):
// ROUND's word (the lowest), the badges and the points bars of as many as
// can play. A desktop's shows on a narrow board start under it (showArea)
float topRowsBottom(StageLayout stage, float width, float height);

// A turn just ended, told in a line over the last move's band
// (GameShows::turnLine): who in their colour, what they did after it
struct HudTurnLine {
  int player = 0;
  std::string_view who, what;
  float shown = 1; // (fading in and out, under the HUD's own fade)
};

struct HudLook {
  std::optional<float> outlineRow; // (the outline part way between rows; none: the turn's)
  int badgesOf = 0;                // (whose badges show top right)
  const ScorePops *pops = nullptr; // (what's popping in; none: nothing)
  // (each row's initials, and whose row is yours: the person's; none: no
  // words beside the rows)
  const PlayerNames *names = nullptr;
  std::string_view lastMove;           // (cut to the screen's width; none: not shown)
  std::string winner;                  // ("You win!", say; none: no one yet)
  std::optional<HudTurnLine> turnLine; // (none: not shown)
  float shown = 1;                     // (0 gone, 1 all there: fading out and back in)
};

// Who won, as the HUD says it big at the board's middle (HudLook::winner):
// `winLine` once someone has, but none while the results are over the board
// (a desktop's own layout): their headline says it, and the words would sit
// on their Total row
std::string hudWinner(const State &state, std::string_view winLine, bool resultsOverBoard);

// How opaque the last move's band is (dark: the board shows through a little)
inline constexpr std::uint8_t kBandAlpha = 210;
// The last move's band along the bottom: its top, for a screen `height`
// tall, its words `growth` times their console size (desktopGrowth: what's
// drawn over the board's foot stays above it)
float lastMoveBandTop(float height, float growth = 1);
// The turn line's band, just above the last move's: its top
float turnLineBandTop(float height, float growth = 1);
// `words` cut to fit `width` at `scale` ("..." where cut)
std::string fittedLine(std::string_view words, float width, float scale = 1);

void drawHud(const TopFrame &f, const State &state, const HudLook &look);

} // namespace CosmicHex::Handheld
