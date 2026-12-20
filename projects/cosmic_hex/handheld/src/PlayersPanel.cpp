#include <CosmicHex/Handheld/PlayersPanel.hpp>

#include <CosmicHex/Handheld/BadgeShape.hpp>
#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PointsBars.hpp>

#include <algorithm>
#include <cmath>
#include <span>
#include <string>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
using Box = PlayersPanelLayout::Box;
using Colour = Scene::Colour;

namespace {

constexpr Colour kDim = Palette::kDimWords;
constexpr Colour kNone = PointsBars::kStillToWin; // (a piece or card none of: its slot)
// The backs' edges, brighter than the drawings' own: the resources' silver,
// the action cards' gold; a hand of none, a back this faint
constexpr Colour kResourceEdge = Palette::kSoftWords, kActionEdge = Palette::kHighlight;
constexpr float kGreyedBack = 0.3f;

// A piece's box from the side, in the board's units (BoardPieces): its
// half width, and its top and foot above the board
struct PieceBlock {
  float half, top, bottom;
};
constexpr std::array<PieceBlock, 1> kStationBlocks{
    {{BoardPieces::kStationHalf, BoardPieces::kStationTop, 0}}};
constexpr std::array<PieceBlock, 2> kColonyBlocks{
    {{BoardPieces::kColonyHalf, BoardPieces::kColonyBodyTop, 0},
     {BoardPieces::kColonyRoofHalf, BoardPieces::kColonyTop, BoardPieces::kColonyBodyTop}}};

// A pointy-topped hexagon filled, six triangles from its middle
void fillHexagon(Canvas &canvas, float x, float y, float radius, Colour colour) {
  constexpr float kPi = 3.14159265f;
  for (int i = 0; i < 6; ++i) {
    const float a = -kPi / 2 + static_cast<float>(i) * kPi / 3, b = a + kPi / 3;
    canvas.fillTriangle(x, y, x + radius * std::cos(a), y + radius * std::sin(a),
                        x + radius * std::cos(b), y + radius * std::sin(b), colour);
  }
}

// An explorer badge as the HUD draws it (drawBadge): earned, a yellow star
// in a yellow hexagon's outline; not yet, the slot's dim outline. On
// `ground` (the outline: the hexagon less a smaller one in it)
void drawBadge(Canvas &canvas, float x, float y, float radius, bool earned, Colour ground) {
  const Colour colour = earned ? Palette::kHighlight : kEmptyBadge;
  fillHexagon(canvas, x, y, radius, colour);
  fillHexagon(canvas, x, y, radius - 1.2f, ground);
  if (!earned)
    return;
  for (const BadgeTriangle &t : badgeStarTriangles(x, y, radius))
    canvas.fillTriangle(t.ax, t.ay, t.bx, t.by, t.cx, t.cy, colour);
}

// A card's edge, a pixel wide, its corners left out (so it rounds as
// the card does)
void drawCardEdge(Canvas &canvas, float x, float y, float w, float h, Colour colour) {
  canvas.fillRect(x + 1, y, w - 2, 1, colour);
  canvas.fillRect(x + 1, y + h - 1, w - 2, 1, colour);
  canvas.fillRect(x, y + 1, 1, h - 2, colour);
  canvas.fillRect(x + w - 1, y + 1, 1, h - 2, colour);
}

// A count, in the words' colour (none: dim)
void drawCount(Canvas &canvas, const Box &box, int count) {
  canvas.text(box.x, box.y, std::to_string(count), count > 0 ? Palette::kWords : kDim);
}

} // namespace

Box PlayersPanelLayout::inRow(int row, const Box &box) const {
  const Box &r = rows[static_cast<std::size_t>(row)];
  return {r.x + box.x, r.y + box.y, box.w, box.h};
}

PlayersPanelLayout playersPanelLayout(int width, int height, TextMeasure measure) {
  PlayersPanelLayout l;
  const float k = static_cast<float>(width) / 256, line = measure.lineHeight(1);
  const float margin = 6 * k, gap = 2 * k, pad = 3 * k;
  l.heading = Scene::stackDown(gap, std::array{1.0f}, 0, measure.lineHeight)[0];
  // The rows, evenly down what's left
  const float top = l.heading.bottom + gap, bottom = static_cast<float>(height) - gap;
  const float rowHeight =
      (bottom - top - gap * (PlayersPanelLayout::kRows - 1)) / PlayersPanelLayout::kRows;
  const float rowWidth = static_cast<float>(width) - 2 * margin;
  for (int i = 0; i < PlayersPanelLayout::kRows; ++i)
    l.rows[static_cast<std::size_t>(i)] = {margin, top + static_cast<float>(i) * (rowHeight + gap),
                                           rowWidth, rowHeight};
  l.strip = 2 * k;
  const float left = l.strip + 2 * pad, right = rowWidth - pad;
  const float countWide = measure.width("88", 1);
  const float nameWide = measure.width(std::string(PlayerNames::kShortLetters, 'M'), 1);
  // The second line's pictures, as tall as the room under the first line
  // (no taller than 16 of a DS's pixels: the room across is the hands');
  // what the left part needs across: the badges, each piece and its count,
  // a gap at least between groups; and the first line, some dashes
  const float picturesTop = pad + line + gap;
  const float high = std::min(rowHeight - picturesTop - pad, 16 * k);
  const float badgesWide = 2 * high + gap; // (two hexagons, radius high / 2)
  const float piecesWide = badgesWide + 3 * (high + gap + countWide);
  const float leftNeeds = std::max(piecesWide + 3 * gap, nameWide + 4 * gap + 12 * k + countWide);
  // The hands at the row's right, each a fan of backs and its count: the
  // cards as tall as the row (less its pads), narrower where the left part
  // wouldn't fit
  const float handHigh = rowHeight - 2 * pad;
  l.cardWidth = static_cast<int>(CardFace::widthToFit(static_cast<float>(width), handHigh));
  while (l.cardWidth > 1 && static_cast<float>(CardFace::heightOf(l.cardWidth)) > handHigh)
    --l.cardWidth;
  float handWide = 0, handsWide = 0;
  for (;; --l.cardWidth) {
    l.fanStep = std::round(0.3f * static_cast<float>(l.cardWidth));
    handWide = static_cast<float>(l.cardWidth) + l.fanStep * (PlayersPanelLayout::kBacksFanned - 1);
    handsWide = 2 * (handWide + gap + countWide) + 2 * gap;
    if (right - left - handsWide - 2 * gap >= leftNeeds || l.cardWidth <= 8)
      break;
  }
  l.cardHeight = CardFace::heightOf(l.cardWidth);
  float x = right - handsWide;
  for (const auto group : {PlayersPanelLayout::Resources, PlayersPanelLayout::Actions}) {
    l.pictures[group] = {x, pad, handWide, handHigh};
    l.counts[group] = {x + handWide + gap, (rowHeight - line) / 2, countWide, line};
    x += handWide + gap + countWide + 2 * gap;
  }
  // The left part, up to a gap before the hands. The first line: the name
  // as wide as the longest short name, the count of points at the right,
  // the dashes between
  const float leftEnd = right - handsWide - 2 * gap;
  l.name = {left, pad, nameWide, line};
  l.points = {leftEnd - countWide, pad, countWide, line};
  const float dashesLeft = l.name.x + l.name.w + 2 * gap, dashesHigh = 2 * k;
  l.dashes = {dashesLeft, pad + (line - dashesHigh) / 2, l.points.x - 2 * gap - dashesLeft,
              dashesHigh};
  // The second line: the badges, then each piece and its count, spread
  // evenly across
  const std::array<PlayersPanelLayout::Group, 4> pieces{
      PlayersPanelLayout::Badges, PlayersPanelLayout::Ships, PlayersPanelLayout::Stations,
      PlayersPanelLayout::Colonies};
  const float between = (leftEnd - left - piecesWide) / static_cast<float>(pieces.size() - 1);
  x = left;
  for (const auto group : pieces) {
    const float wide = group == PlayersPanelLayout::Badges ? badgesWide : high;
    l.pictures[group] = {x, picturesTop, wide, high};
    x += wide;
    if (group != PlayersPanelLayout::Badges) {
      l.counts[group] = {x + gap, picturesTop + (high - line) / 2, countWide, line};
      x += gap + countWide;
    }
    x += between;
  }
  return l;
}

void drawPlayersPanel(Canvas &canvas, const std::vector<PlayerView> &others,
                      const PlayerNames &names, int turn, int winPoints, CardSprites &backs) {
  const PlayersPanelLayout l = playersPanelLayout(canvas.width(), canvas.height());
  backs.resize(l.cardWidth);
  canvas.clear(Palette::kScreen);
  canvas.textCentred(static_cast<float>(canvas.width()) / 2, l.heading.middle(), "Other players",
                     kDim);
  const int shown = std::min(static_cast<int>(others.size()), PlayersPanelLayout::kRows);
  for (int i = 0; i < shown; ++i) {
    const PlayerView &view = others[static_cast<std::size_t>(i)];
    const Box &row = l.rows[static_cast<std::size_t>(i)];
    const Colour colour = BoardColours::ofPlayer(view.player);
    const auto at = [&](const Box &box) { return l.inRow(i, box); };
    canvas.fillRect(row.x, row.y, row.w, row.h, Palette::kRow);
    if (view.player == turn)
      canvas.outline(row.x, row.y, row.w, row.h, PointsBars::kOutlineColour);
    canvas.fillRect(row.x, row.y, l.strip, row.h, colour);
    // Name, and points as the HUD's dashes: theirs in their colour, the
    // rest to win grey
    const Box name = at(l.name), dashes = at(l.dashes), points = at(l.points);
    canvas.text(name.x, name.y, names.shortOf(view.player), colour);
    const int target = std::max(1, winPoints);
    const float step = dashes.w / static_cast<float>(target), dashGap = std::min(2.0f, step / 4);
    for (int d = 0; d < target; ++d)
      canvas.fillRect(dashes.x + static_cast<float>(d) * step, dashes.y, step - dashGap, dashes.h,
                      d < view.points ? colour : kNone);
    const std::string count = std::to_string(view.points);
    canvas.text(points.x + points.w - Scene::Overlay::textWidth(count), points.y, count,
                Palette::kWords);
    // Their cards face down, fanned, each edged bright in its back's own
    // edge colour so the fan reads as cards on the dark row; none, one
    // back greyed in their place
    const auto cards = [&](PlayersPanelLayout::Group group, int held, Art::CardBack design,
                           Colour edgeColour) {
      const Box box = at(l.pictures[group]);
      const float y = std::round(box.y + (box.h - static_cast<float>(l.cardHeight)) / 2);
      const auto &back = backs.back(design);
      const int shown = std::max(1, std::min(held, PlayersPanelLayout::kBacksFanned));
      for (int c = 0; c < shown; ++c) {
        const float x = std::round(box.x + static_cast<float>(c) * l.fanStep);
        if (!back.empty())
          canvas.blend(back, backs.width(), backs.height(), static_cast<int>(x),
                       static_cast<int>(y), held > 0 ? 1.0f : kGreyedBack);
        drawCardEdge(canvas, x, y, static_cast<float>(l.cardWidth),
                     static_cast<float>(l.cardHeight), held > 0 ? edgeColour : kNone);
      }
      drawCount(canvas, at(l.counts[group]), held);
    };
    cards(PlayersPanelLayout::Resources, view.resourceCards, Art::kResourceBack, kResourceEdge);
    cards(PlayersPanelLayout::Actions, view.actionCards, Art::kActionBack, kActionEdge);
    // Badges held (two at most: a third makes a point), each slot as the
    // HUD's
    const Box badges = at(l.pictures[PlayersPanelLayout::Badges]);
    const float radius = badges.h / 2;
    for (int b = 0; b < 2; ++b)
      drawBadge(canvas, badges.x + radius + static_cast<float>(b) * (2 * radius + 2),
                badges.y + radius, radius, b < view.badges, Palette::kRow);
    // Ships, stations and colonies as the board shows them, outlined dark
    // (grey: none): a dart; and the station's box and the colony's taller
    // box with its roof (BoardPieces), from the side, at their sizes on the
    // board, standing on the line's foot
    const Colour edge = BoardPicture::kPieceEdge;
    {
      const Box box = at(l.pictures[PlayersPanelLayout::Ships]);
      const float x = box.x + box.w / 2, y = box.y + box.h / 2, h = box.h / 2;
      const Colour fill = view.ships > 0 ? colour : kNone;
      canvas.fillTriangle(x, y - h, x - 0.8f * h, y + h, x + 0.8f * h, y + h, edge);
      canvas.fillTriangle(x, y - h + 2, x - 0.8f * h + 1.5f, y + h - 1, x + 0.8f * h - 1.5f,
                          y + h - 1, fill);
    }
    // (a board unit: the colony's top the picture's height; each box
    // outlined on its own, so the roof reads as a box on the body)
    const auto standing = [&](PlayersPanelLayout::Group group, int count,
                              std::span<const PieceBlock> blocks) {
      const Box box = at(l.pictures[group]);
      const float unit = std::floor((box.h - 2) / BoardPieces::kColonyTop);
      const float x = std::round(box.x + box.w / 2), foot = std::round(box.y + box.h - 1);
      for (const PieceBlock &b : blocks) {
        const float half = std::round(b.half * unit), top = std::round(foot - b.top * unit),
                    bottom = std::round(foot - b.bottom * unit);
        canvas.fillRect(x - half - 1, top - 1, 2 * half + 2, bottom - top + 2, edge);
        canvas.fillRect(x - half, top, 2 * half, bottom - top, count > 0 ? colour : kNone);
      }
    };
    standing(PlayersPanelLayout::Stations, view.stations, kStationBlocks);
    standing(PlayersPanelLayout::Colonies, view.colonies, kColonyBlocks);
    drawCount(canvas, at(l.counts[PlayersPanelLayout::Ships]), view.ships);
    drawCount(canvas, at(l.counts[PlayersPanelLayout::Stations]), view.stations);
    drawCount(canvas, at(l.counts[PlayersPanelLayout::Colonies]), view.colonies);
  }
}

std::vector<int> playersPanelKey(const std::vector<PlayerView> &others, int turn, int winPoints) {
  std::vector<int> key{turn, winPoints};
  for (const PlayerView &view : others)
    key.insert(key.end(), {view.player, view.points, view.resourceCards, view.actionCards,
                           view.badges, view.ships, view.stations, view.colonies});
  return key;
}

} // namespace CosmicHex::Handheld
