#include <CosmicHex/Handheld/PlayersPanel.hpp>

#include <CosmicHex/Handheld/BadgeShape.hpp>
#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PointsBars.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
using Box = PlayersPanelLayout::Box;
using Colour = Scene::Colour;

namespace {

constexpr Colour kDim = Palette::kDimWords;
constexpr Colour kNone = PointsBars::kStillToWin; // (a piece or card none of: its slot)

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
  // The first line: the name as wide as the longest short name, the count
  // of points at the right, the dashes between
  l.strip = 2 * k;
  const float left = l.strip + 2 * pad, right = rowWidth - pad;
  const float countWide = measure.width("88", 1);
  l.name = {left, pad, measure.width(std::string(PlayerNames::kShortLetters, 'M'), 1), line};
  l.points = {right - countWide, pad, countWide, line};
  const float dashesLeft = l.name.x + l.name.w + 2 * gap, dashesHigh = 2 * k;
  l.dashes = {dashesLeft, pad + (line - dashesHigh) / 2, l.points.x - 2 * gap - dashesLeft,
              dashesHigh};
  // The second line: each group's picture as tall as the room left (less,
  // where the groups wouldn't fit across), its count beside it, the groups
  // spread evenly across
  const float picturesTop = pad + line + gap;
  float high = rowHeight - picturesTop - pad;
  std::array<float, PlayersPanelLayout::kGroups> wide{};
  float taken = 0;
  for (;; --high) {
    l.cardWidth = static_cast<int>(CardFace::widthToFit(static_cast<float>(width), high));
    while (l.cardWidth > 1 && static_cast<float>(CardFace::heightOf(l.cardWidth)) > high)
      --l.cardWidth;
    l.cardHeight = CardFace::heightOf(l.cardWidth);
    l.fanStep = std::round(0.4f * static_cast<float>(l.cardWidth));
    const float cards =
        static_cast<float>(l.cardWidth) + l.fanStep * (PlayersPanelLayout::kBacksFanned - 1);
    const float badge = high / 2; // (a hexagon's radius)
    wide = {cards, cards, 4 * badge + gap, high, high, high};
    taken = 0;
    for (std::size_t g = 0; g < wide.size(); ++g)
      taken += wide[g] + (g == PlayersPanelLayout::Badges ? 0 : gap + countWide);
    if (taken <= right - left || high <= 1)
      break;
  }
  const float between =
      (right - left - taken) / static_cast<float>(PlayersPanelLayout::kGroups - 1);
  float x = left;
  for (std::size_t g = 0; g < wide.size(); ++g) {
    l.pictures[g] = {x, picturesTop, wide[g], high};
    x += wide[g];
    if (g != PlayersPanelLayout::Badges) {
      l.counts[g] = {x + gap, picturesTop + (high - line) / 2, countWide, line};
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
    // Their cards face down, fanned (an empty card's place when none)
    const auto cards = [&](PlayersPanelLayout::Group group, int held, Art::CardBack design) {
      const Box box = at(l.pictures[group]);
      const float y = box.y + (box.h - static_cast<float>(l.cardHeight)) / 2;
      if (held == 0)
        canvas.outline(box.x, y, static_cast<float>(l.cardWidth), static_cast<float>(l.cardHeight),
                       kNone);
      const auto &back = backs.back(design);
      for (int c = 0; c < std::min(held, PlayersPanelLayout::kBacksFanned) && !back.empty(); ++c)
        canvas.blend(back, backs.width(), backs.height(),
                     static_cast<int>(box.x + static_cast<float>(c) * l.fanStep),
                     static_cast<int>(y));
      drawCount(canvas, at(l.counts[group]), held);
    };
    cards(PlayersPanelLayout::Resources, view.resourceCards, Art::kResourceBack);
    cards(PlayersPanelLayout::Actions, view.actionCards, Art::kActionBack);
    // Badges held (two at most: a third makes a point), each slot as the
    // HUD's
    const Box badges = at(l.pictures[PlayersPanelLayout::Badges]);
    const float radius = badges.h / 2;
    for (int b = 0; b < 2; ++b)
      drawBadge(canvas, badges.x + radius + static_cast<float>(b) * (2 * radius + 2),
                badges.y + radius, radius, b < view.badges, Palette::kRow);
    // Ships, stations and colonies as the map draws them: a dart, a square
    // and a bigger square with a dark middle, outlined dark (grey: none)
    const auto middleOf = [&](PlayersPanelLayout::Group group) {
      const Box box = at(l.pictures[group]);
      return std::array{box.x + box.w / 2, box.y + box.h / 2, box.h / 2};
    };
    const Colour edge = BoardPicture::kPieceEdge;
    {
      const auto [x, y, h] = middleOf(PlayersPanelLayout::Ships);
      const Colour fill = view.ships > 0 ? colour : kNone;
      canvas.fillTriangle(x, y - h, x - 0.8f * h, y + h, x + 0.8f * h, y + h, edge);
      canvas.fillTriangle(x, y - h + 2, x - 0.8f * h + 1.5f, y + h - 1, x + 0.8f * h - 1.5f,
                          y + h - 1, fill);
    }
    {
      const auto [x, y, h] = middleOf(PlayersPanelLayout::Stations);
      const float half = 0.6f * h;
      canvas.fillRect(x - half - 1, y - half - 1, 2 * half + 2, 2 * half + 2, edge);
      canvas.fillRect(x - half, y - half, 2 * half, 2 * half, view.stations > 0 ? colour : kNone);
    }
    {
      const auto [x, y, h] = middleOf(PlayersPanelLayout::Colonies);
      const float half = 0.85f * h, middle = 0.3f * h;
      canvas.fillRect(x - half - 1, y - half - 1, 2 * half + 2, 2 * half + 2, edge);
      canvas.fillRect(x - half, y - half, 2 * half, 2 * half, view.colonies > 0 ? colour : kNone);
      canvas.fillRect(x - middle, y - middle, 2 * middle, 2 * middle, edge);
    }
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
