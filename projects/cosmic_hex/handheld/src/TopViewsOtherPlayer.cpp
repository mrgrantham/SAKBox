#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/Palette.hpp>

#include <ScratchPadd/Scene/LineStack.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
using namespace TopViewsDrawing;

float OtherPlayerLayout::cardsBottom() const {
  return cardsTop + rowStep * static_cast<float>(cardRows - 1) + cardHeight;
}

float OtherPlayerLayout::fanStep(int inRow) const {
  if (inRow <= 1)
    return 0;
  // (at most two fifths of a card apart, so the backs read as a hand)
  constexpr float kWidest = 0.4f;
  return std::min(kWidest * cardWidth, (columnWidth - cardWidth) / static_cast<float>(inRow - 1));
}

float OtherPlayerLayout::planetsBottom() const {
  if (planetsShown == 0)
    return planetsLabel.bottom;
  const int rows = (planetsShown + planetsARow - 1) / planetsARow;
  return planetsY + planetRowStep * static_cast<float>(rows - 1) + planetRadius;
}

std::string_view charterNameOf(Art::Card card) {
  // (its title after "Charter: "; every Charter's short title is just
  // "Charter", so it can't be told apart by that)
  constexpr std::string_view kCharter = "Charter: ";
  std::string_view title = Art::wordsOf(card).title;
  if (title.starts_with(kCharter))
    title.remove_prefix(kCharter.size());
  return title;
}

std::string chartersLine(const PlayerView &view) {
  if (view.charters.empty())
    return {};
  std::string line = "Charters:";
  for (std::size_t i = 0; i < view.charters.size(); ++i)
    line += (i == 0 ? " " : ", ") + std::string(charterNameOf(view.charters[i]));
  return line;
}

OtherPlayerLayout otherPlayerLayout(const PlayerView &view, std::string_view name, float width,
                                    float height, TextMeasure measure) {
  OtherPlayerLayout l;
  // Words the size every view's are (the screen's width over a DS's);
  // shapes and room in a DS's points scaled as far as the screen goes both
  // ways (the 3DS's is wider for its height)
  const float k = designScale(width), u = std::min(k, height / 192);
  l.textScale = k;
  l.unit = u;
  const auto line = [&](float scale) { return measure.lineHeight(scale); };
  const float margin = 3 * u, inside = 7 * u, gap = 2 * u, between = 5 * u;
  l.margin = margin;
  l.frameTop = margin;
  l.frameBottom = height - margin - 1;
  l.left = margin + inside;
  l.right = width - margin - inside;
  const float top = l.frameTop + inside, bottom = l.frameBottom - margin;

  // The cards' columns, where a DS's were (84 and 170 of its 256), as
  // wide as the narrower leaves; the name fitted to the room left of them
  l.resourcesX = width * 84 / 256;
  l.actionsX = width * 170 / 256;
  l.columnWidth = std::min(l.actionsX - l.resourcesX - gap, l.right - l.actionsX);
  l.nameScale = scaleToFit(name, l.resourcesX - gap - l.left, 1.5f * k, k, measure);
  const auto header = Scene::stackDown(top, std::array{l.nameScale, k}, gap, measure.lineHeight);
  l.name = header[0];
  l.points = header[1];
  // (both labels at one scale, the longer fitting its column; where it
  // won't at the smallest, a shorter word: a pixel font shrinks only so far)
  const auto labelScale = [&](const std::string &a, const std::string &b) {
    const std::string &longer = measure.width(a, k) < measure.width(b, k) ? b : a;
    return scaleToFit(longer, l.columnWidth, k, 0.6f * k, measure);
  };
  const auto fits = [&](const std::string &text, float scale) {
    return measure.width(text, scale) <= l.columnWidth;
  };
  const std::string cards = std::to_string(view.actionCards);
  for (const std::string_view word : {"RESOURCES", "RES"}) {
    l.resourcesLabel = std::string(word) + " " + std::to_string(view.resourceCards);
    l.actionsLabel = "CARDS " + cards;
    l.labelScale = labelScale(l.resourcesLabel, l.actionsLabel);
    if (fits(l.resourcesLabel, l.labelScale) && fits(l.actionsLabel, l.labelScale))
      break;
  }
  l.cardLabels = Scene::stackDown(top, std::array{l.labelScale}, 0, measure.lineHeight)[0];
  l.cardsTop = l.cardLabels.bottom + gap;

  // The Charters along the bottom, fitted across; on more lines, each name
  // whole, where one won't fit even at the smallest (the DS's Silkscreen
  // draws no smaller than its own size)
  const std::string charters = chartersLine(view);
  const float across = l.right - l.left;
  l.chartersScale = charters.empty() ? k : scaleToFit(charters, across, k, 0.6f * k, measure);
  if (!charters.empty() && measure.width(charters, l.chartersScale) <= across) {
    l.chartersLines = {charters};
  } else if (!charters.empty()) {
    l.chartersScale = k;
    l.chartersLines = {"Charters:"};
    for (std::size_t i = 0; i < view.charters.size(); ++i) {
      const std::string name =
          std::string(charterNameOf(view.charters[i])) + (i + 1 < view.charters.size() ? "," : "");
      if (const std::string longer = l.chartersLines.back() + " " + name;
          measure.width(longer, k) <= across)
        l.chartersLines.back() = longer;
      else
        l.chartersLines.push_back(name);
    }
  }
  l.charters = {bottom - static_cast<float>(l.chartersLines.size()) *
                             measure.lineHeight(l.chartersScale),
                bottom};

  // The planets: hexagons a DS's size, or big enough for two digits in
  // this font; as many a row as fit right of their label, two rows
  constexpr float kSqrt3 = 1.7320508f; // (a pointy hexagon's width over its radius)
  l.planetRadius = std::max(12 * u, (measure.width("88", k) + 2 * gap) / kSqrt3);
  l.planetStep = kSqrt3 * l.planetRadius + 4 * u;
  l.planetRowStep = 2 * l.planetRadius + u;
  const float labelWide = measure.width("PLANETS", k);
  l.planetsX = l.left + labelWide + 3 * gap + kSqrt3 * l.planetRadius / 2;
  l.planetsARow = std::max(
      1, 1 + static_cast<int>((l.right - kSqrt3 * l.planetRadius / 2 - l.planetsX) / l.planetStep));
  const int planets = static_cast<int>(view.planets.size());
  l.planetsShown = std::min(planets, OtherPlayerLayout::kPlanetRows * l.planetsARow);
  const int planetRows = std::max(1, (l.planetsShown + l.planetsARow - 1) / l.planetsARow);
  const float planetsHigh =
      planets == 0 ? line(k)
                   : 2 * l.planetRadius + l.planetRowStep * static_cast<float>(planetRows - 1);
  // The pieces: icons a DS's size, a count's line on them, names under
  l.pieceHalf = 6 * u;
  const float piecesHigh = std::max(2 * l.pieceHalf, l.pieceHalf + line(k) / 2) + gap + line(k);

  // The cards take what's left between the header and the pieces: as big
  // as a DS's (36 wide) at most, half their column's room at most (six
  // still fan), the second row showing the first's top band
  constexpr float kRowShows = 0.36f; // (of a card's height: its band and a little)
  const auto rowsOf = [](int count) {
    const int shown = std::min(count, OtherPlayerLayout::kCardsShown);
    return std::max(1, (shown + OtherPlayerLayout::kCardsARow - 1) / OtherPlayerLayout::kCardsARow);
  };
  l.cardRows = std::max(rowsOf(view.resourceCards), rowsOf(view.actionCards));
  const float sectionsBelow = between + piecesHigh + between + planetsHigh +
                              (charters.empty() ? 0 : between + l.charters.height());
  const float room = bottom - sectionsBelow - l.cardsTop;
  const float tallest = room / (1 + kRowShows * static_cast<float>(l.cardRows - 1));
  l.cardWidth = std::max(0.0f, CardFace::widthToFit(std::min(36 * u, l.columnWidth / 2), tallest));
  l.cardHeight = CardFace::heightOf(l.cardWidth);
  l.rowStep = kRowShows * l.cardHeight;

  // Each under the one before; what room's spare left at the bottom
  const float piecesTop = std::max(l.cardsBottom(), l.points.bottom) + between;
  l.piecesMiddle = piecesTop + l.pieceHalf;
  for (std::size_t i = 0; i < l.piecesX.size(); ++i)
    l.piecesX[i] = l.left + static_cast<float>(i) * (l.right - l.left) / 4;
  l.pieceCounts = Scene::stackAround(l.piecesMiddle, std::array{k}, 0, measure.lineHeight)[0];
  l.pieceNames =
      Scene::stackDown(std::max(l.piecesMiddle + l.pieceHalf, l.pieceCounts.bottom) + gap,
                       std::array{k}, 0, measure.lineHeight)[0];
  const float planetsTop = l.pieceNames.bottom + between;
  l.planetsY = planetsTop + (planets == 0 ? line(k) / 2 : l.planetRadius);
  l.planetsLabel = Scene::stackAround(l.planetsY, std::array{k}, 0, measure.lineHeight)[0];
  return l;
}

void drawOtherPlayer(const TopFrame &f, const PlayerView &view, float down, float across) {
  Scene::Overlay &overlay = f.overlay;
  const std::string name = f.names.shortOf(view.player);
  // (laid out on the grown show area, as big as a desktop's other shows,
  // under the PAUSED band: heldShowArea; sliding down from above the screen with the backdrop over
  // the whole screen)
  const ShowArea area = heldShowArea(f.stage, f.width, f.height);
  const OtherPlayerLayout l = otherPlayerLayout(view, name, area.width, area.height);
  const float k = l.textScale, u = l.unit;
  const float slid = -f.height * (1 - down), top = area.y + slid;
  const Scene::Colour colour = BoardColours::ofPlayer(view.player);
  // (the backdrop once, behind both panels while they slide past)
  if (across <= 0)
    backdrop(f, slid, {12, 18, 32}, 29);
  // (everything on it slid sideways together: across to the show area, and
  // for the carousel)
  const Scene::Overlay::Mark start = overlay.mark();
  overlay.rectangle(l.margin, top + l.frameTop, area.width - 2 * l.margin, 1, colour);
  overlay.rectangle(l.margin, top + l.frameBottom, area.width - 2 * l.margin, 1, colour);
  // Name and points
  overlay.text(l.left, top + l.name.top, name, colour, l.nameScale);
  overlay.text(l.left, top + l.points.top,
               std::to_string(view.points) + (view.points == 1 ? " point" : " points"),
               Palette::kWords, k);
  // Their cards, face down, in the agreed backs: fanned, six a row, a
  // second row under the first when there are more (up to 12 shown), the
  // count by the label
  const auto backs = [&](float x, int count, const std::string &label, Art::CardBack design) {
    overlay.text(x, top + l.cardLabels.top, label, Palette::kDimWords, l.labelScale);
    const Scene::Texture back = f.pictures.backs[static_cast<std::size_t>(design)];
    if (!f.pictures.backSquare || !back)
      return;
    const int shown = std::min(count, OtherPlayerLayout::kCardsShown);
    for (int i = 0; i < shown; ++i) {
      const int row = i / OtherPlayerLayout::kCardsARow;
      const int inRow =
          std::min(shown - row * OtherPlayerLayout::kCardsARow, OtherPlayerLayout::kCardsARow);
      // (the cards slide with the panel: they're pictures, not the overlay's)
      picture(f, f.pictures.backSquare, back,
              area.x + x + (across * f.width) +
                  static_cast<float>(i % OtherPlayerLayout::kCardsARow) * l.fanStep(inRow),
              top + l.cardsTop + static_cast<float>(row) * l.rowStep, l.cardWidth, l.cardHeight,
              kPictureDistance * (1 - 0.002f * static_cast<float>(i)));
    }
  };
  backs(l.resourcesX, view.resourceCards, l.resourcesLabel, Art::kResourceBack);
  backs(l.actionsX, view.actionCards, l.actionsLabel, Art::kActionBack);
  // Badges, ships, stations and colonies as the board draws them: each a group of its pieces, up to
  // four, or one and how many; its name small under it
  const float y = top + l.piecesMiddle, h = l.pieceHalf;
  const auto pieces = [&](std::size_t group, int count, std::string_view name, auto &&drawOne) {
    const float x = l.piecesX[group];
    constexpr int kMostDrawn = 4;
    for (int i = 0; i < (count > kMostDrawn ? 1 : count); ++i)
      drawOne(x + h + static_cast<float>(i) * 2 * (h - 0.5f * u), y);
    if (count > kMostDrawn)
      overlay.text(x + 2 * h + 2 * u, top + l.pieceCounts.top, "x" + std::to_string(count),
                   Palette::kWords, k);
    if (count == 0)
      overlay.text(x, top + l.pieceCounts.top, "none", Palette::kDimWords, k);
    overlay.text(x, top + l.pieceNames.top, name, Palette::kDimWords, k);
  };
  pieces(0, view.badges, "badges",
         [&](float x, float yy) { drawBadge(overlay, x, yy, 0.9f * h, true); });
  pieces(1, view.ships, "ships", [&](float x, float yy) {
    overlay.triangle(x, yy - 0.8f * h, x - 0.75f * h, yy + 0.7f * h, x + 0.75f * h, yy + 0.7f * h,
                     colour);
  });
  // (a station and a colony as the map has them, from the side, standing
  // where the ships' feet are)
  const auto standing = [&](bool colony, float x, float yy) {
    BoardPicture::drawStanding(
        BoardPicture::standing(colony, std::floor(x) + 0.5f, std::round(yy + 0.7f * h), 2.2f * h),
        colour, [&](float bx, float by, float bw, float bh, Scene::Colour c) {
          overlay.rectangle(bx, by, bw, bh, c);
        });
  };
  pieces(2, view.stations, "stations", [&](float x, float yy) { standing(false, x, yy); });
  pieces(3, view.colonies, "colonies", [&](float x, float yy) { standing(true, x, yy); });
  // Their planets: a hexagon each in its kind's colour, its number on it;
  // past what fits, the last place says how many more
  overlay.text(l.left, top + l.planetsLabel.top, "PLANETS", Palette::kDimWords, k);
  if (view.planets.empty())
    overlay.text(l.planetsX - l.planetRadius, top + l.planetsLabel.top, "none yet",
                 Palette::kDimWords, k);
  const int planets = static_cast<int>(view.planets.size());
  for (int i = 0; i < l.planetsShown; ++i) {
    const int row = i / l.planetsARow, column = i % l.planetsARow;
    const float x = l.planetsX + static_cast<float>(column) * l.planetStep;
    const float py = top + l.planetsY + static_cast<float>(row) * l.planetRowStep;
    if (i == l.planetsShown - 1 && planets > l.planetsShown) {
      overlay.textCentred(x, py, "+" + std::to_string(planets - i), Palette::kWords, k);
      continue;
    }
    const PlayerView::Planet &planet = view.planets[static_cast<std::size_t>(i)];
    overlay.hexagon(x, py, l.planetRadius, BoardColours::ofKind(planet.kind), true);
    if (planet.colony)
      overlay.hexagon(x, py, 2 * l.planetRadius / 3, colour, true);
    overlay.textCentred(x, py, std::to_string(planet.number), {20, 22, 30}, k);
  }
  // Their revealed Charters
  for (std::size_t i = 0; i < l.chartersLines.size(); ++i)
    overlay.text(l.left,
                 top + l.charters.top +
                     static_cast<float>(i) * Scene::Overlay::lineHeight(l.chartersScale),
                 l.chartersLines[i], Palette::kWords, l.chartersScale);
  overlay.moveSince(start, area.x + across * f.width, 0);
}

} // namespace CosmicHex::Handheld
