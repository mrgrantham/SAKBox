#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Palette.hpp>

#include <ScratchPadd/Motion/Motion.hpp>
#include <ScratchPadd/Scene/LineStack.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
namespace Motion = ScratchPadd::Motion;
using namespace TopViewsDrawing;

namespace {
constexpr float kDealtTop = 8, kDealtGap = 16; // (a DS's pixels)
// The hint under the cards dealt: its line's middle
float dealtHintY(float height, float k) { return height - 6 * k; }
// Where a card played's heading goes, its middle this far under the top of
// its show area (a DS's pixels)
constexpr float kPlayedHeadingDown = 8;
} // namespace

CardBox dealtCardBox(StageLayout stage, float width, float height, std::size_t i,
                     std::size_t count) {
  const ShowArea area = grownShowArea(stage, width, height);
  const float k = designScale(area.width), n = static_cast<float>(std::max<std::size_t>(count, 1));
  const float gap = kDealtGap * k, top = kDealtTop * k;
  const float bottom = dealtHintY(area.height, k) -
                       Scene::Overlay::lineHeight(showWords(stage).hint * k) / 2 - 4 * k;
  const float w = CardFace::widthToFit((area.width - 8 * k - (n - 1) * gap) / n, bottom - top);
  const float left = (area.width - (n * w + (n - 1) * gap)) / 2;
  return {area.x + left + static_cast<float>(i) * (w + gap), area.y + top, w,
          CardFace::heightOf(w)};
}

void drawDealtCards(const TopFrame &f, const DealtShow &show, int chosen) {
  const std::vector<Art::Card> &cards = show.cards();
  if (!show.on() || cards.empty())
    return;
  const float k = showK(f);
  const ShowArea area = grownShowArea(f.stage, f.width, f.height);
  f.overlay.textCentred(f.width / 2, area.y + dealtHintY(area.height, k),
                        "Keep one: touch it below", Palette::kDimWords,
                        showWords(f.stage).hint * k);
  for (std::size_t i = 0; i < cards.size(); ++i) {
    const CardBox home = dealtCardBox(f.stage, f.width, f.height, i, cards.size());
    const float w = home.width, cardH = home.height, homeX = home.x, top = home.y;
    // Thrown in from the bottom left along an arc (bowing up), landing
    // with a settle (DealtShow::thrown)
    const float flown = show.thrown(i, f.now);
    const float x = Motion::arc(-w, homeX, -6 * k, flown);
    const float y = Motion::arc(f.height, top, -30 * k, flown);
    // Then turned over
    const float turned = show.turned(i, f.now);
    const float words = show.words(i, f.now);
    turningCard(f, cards[i], Art::kActionBack, x, y, w, turned,
                {.title = words, .words = words, .wordsK = k});
    if (turned < 1)
      continue;
    if (static_cast<int>(i) == chosen) {
      f.overlay.rectangle(x - 3 * k, y - 3 * k, w + 6 * k, 2 * k, Palette::kHighlight);
      f.overlay.rectangle(x - 3 * k, y + cardH + k, w + 6 * k, 2 * k, Palette::kHighlight);
      f.overlay.rectangle(x - 3 * k, y - 3 * k, 2 * k, cardH + 6 * k, Palette::kHighlight);
      f.overlay.rectangle(x + w + k, y - 3 * k, 2 * k, cardH + 6 * k, Palette::kHighlight);
    }
  }
}

CardBox playedCardBox(StageLayout stage, float width, float height) {
  // (as big as fits under its words at the show area's top, for its own
  // words to read whole on it: cardWordsFit)
  const ShowArea area = grownShowArea(stage, width, height);
  const float k = designScale(area.width);
  const float w = CardFace::widthToFit(area.width, area.height - 24 * k);
  const float h = CardFace::heightOf(w), midY = area.y + area.height / 2 + 6 * k;
  return {area.x + area.width / 2 - w / 2, midY - h / 2, w, h};
}

void drawCardPlay(const TopFrame &f, const CardPlayShow &show, const State &state, int you) {
  const auto m = show.at(f.now);
  const CardPlayShow::Play *play = show.current();
  if (!m || !play)
    return;
  const float k = showK(f);
  dimBoard(f, std::min(1.0f, m->up * 2) * (1 - m->away));
  // From its player (your hand below, or their row of the points bars) up
  // to the middle, face down until it turns; then off up and away
  const CardBox held = playedCardBox(f.stage, f.width, f.height);
  const float w = held.width, cardH = held.height;
  const auto [fromX, fromY] = CardPlaces::at(f, state, play->player, you);
  const float midX = held.x + w / 2, midY = held.y + cardH / 2;
  const float cx =
      Motion::arc(Motion::arc(fromX, midX, -10 * k, m->up), f.width + w, 0.0f, m->away);
  const float cy = Motion::arc(Motion::arc(fromY, midY, -20 * k, m->up), -cardH, -20 * k, m->away);
  const float size = std::max(0.2f, std::min(1.0f, m->up)) * (1 - 0.5f * m->away);
  const float cw = w * size;
  const float x = cx - cw / 2, y = cy - CardFace::heightOf(cw) / 2;
  // (its words only while it's held flat, not as it flies away)
  const float turned = m->away > 0 ? std::min(m->turned, 0.999f) : m->turned;
  turningCard(f, play->card, Art::kActionBack, x, y, cw, turned,
              {.title = m->words, .words = m->words, .wordsK = k});
  if (m->away <= 0) {
    const bool charter = play->card >= Art::Card::CharterThreeOfAKind;
    const std::string who = play->player == you ? "You" : f.names[play->player];
    f.overlay.textCentred(f.width / 2,
                          grownShowArea(f.stage, f.width, f.height).y + kPlayedHeadingDown * k,
                          who + (charter ? " reveal" : " play") + (play->player == you ? "" : "s") +
                              (charter ? " a Charter" : ""),
                          BoardColours::ofPlayer(play->player), showWords(f.stage).heading * k);
  }
  (void)state;
}

namespace {
// The picker's row of what you could build, its names and how to take it
// stacked at the foot (LineStack): the row's middle, and its names' top
// below that (a DS's pixels)
constexpr float kPickNamesDown = 8;
float pickRowY(float height, float k) {
  return height - 3 * k - Scene::stackHeight(std::array{k, k}, 2 * k) - kPickNamesDown * k;
}
} // namespace

CardBox pickCardBox(StageLayout stage, float width, float height) {
  // (as big as fits between the title and the row, in the show area)
  const ShowArea area = grownShowArea(stage, width, height);
  const float k = designScale(area.width);
  const float top = area.y + 22 * k, bottom = area.y + pickRowY(area.height, k) - 12 * k;
  const float w = std::min(84 * k, CardFace::widthToFit(area.width, bottom - top));
  const float h = CardFace::heightOf(w);
  return {area.x + area.width / 2 - w / 2, (top + bottom) / 2 - h / 2, w, h};
}

void drawPick(const TopFrame &f, const PickShow &show, std::string_view title,
              const Resources &held, const Settings &settings, Scene::Colour yours) {
  const auto m = show.at(f.now);
  if (!m)
    return;
  const float k = showK(f);
  const ShowWords words = showWords(f.stage);
  dimBoard(f, 1);
  // The card big in the middle (pickCardBox), the next sliding in from the
  // side moved to and the last out of the other
  // (each card's slide starts as far past the screen's edge as past the
  // show area's: a console's whole screen)
  const ShowArea area = grownShowArea(f.stage, f.width, f.height);
  const CardBox box = pickCardBox(f.stage, f.width, f.height);
  const float w = box.width, h = box.height;
  const float midX = f.width / 2, midY = box.y + h / 2;
  const float travel = area.width * 0.75f + (f.width - area.width) / 2;
  const std::array wordScales{words.hint * k, words.hint * k};
  const float rowY = area.y + pickRowY(area.height, k);
  const auto dir = static_cast<float>(m->direction);
  if (m->leaving)
    cardFace(f, static_cast<Art::Card>(*m->leaving), midX - dir * travel * m->in - w / 2,
             midY - h / 2, w, {.title = 0, .wordsK = k});
  const float x = midX + dir * travel * (1 - m->in);
  cardFace(f, static_cast<Art::Card>(m->shown), x - w / 2, midY - h / 2, w,
           {.title = m->words, .wordsK = k});
  f.overlay.textCentred(f.width / 2, area.y + 12 * k, title, Palette::kWords, words.heading * k);
  // What you could build with it: a ship, a station, a colony, a card,
  // each dimmed when you couldn't even with this one
  Resources after = held;
  ++after[static_cast<std::size_t>(m->shown)];
  const auto canAfford = [&](const Resources &cost) {
    for (std::size_t r = 0; r < after.size(); ++r)
      if (after[r] < cost[r])
        return false;
    return true;
  };
  constexpr Scene::Colour kDim{70, 78, 96};
  struct Thing {
    std::string_view name;
    const Resources &cost;
    int shape;
  };
  const std::array<Thing, 4> things{{{"Ship", settings.shipCost, 0},
                                     {"Station", settings.stationCost, 1},
                                     {"Colony", settings.colonyCost, 2},
                                     {"Card", settings.contractCost, 3}}};
  // The row of them, their names under them and how to take it under
  // those
  const auto [namesLine, hintLine] = Scene::stackDown(rowY + kPickNamesDown * k, wordScales, 2 * k);
  const float gap = 52 * k;
  for (std::size_t i = 0; i < things.size(); ++i) {
    const Thing &thing = things[i];
    const bool can = canAfford(thing.cost);
    const Scene::Colour c = can ? yours : kDim;
    const float tx = f.width / 2 + (static_cast<float>(i) - 1.5f) * gap, ty = rowY;
    switch (thing.shape) {
    case 0: // (a ship: the board's dart, from above)
      f.overlay.triangle(tx, ty - 6 * k, tx - 5 * k, ty + 5 * k, tx + 5 * k, ty + 5 * k, c);
      break;
    case 1: // (a station)
      f.overlay.rectangle(tx - 4 * k, ty - 4 * k, 8 * k, 8 * k, c);
      break;
    case 2: // (a colony: bigger, a window in it)
      f.overlay.rectangle(tx - 6 * k, ty - 6 * k, 12 * k, 12 * k, c);
      f.overlay.rectangle(tx - 2 * k, ty - 2 * k, 4 * k, 4 * k, {20, 22, 30});
      break;
    default: // (a card)
      f.overlay.rectangle(tx - 4 * k, ty - 6 * k, 8 * k, 12 * k, can ? Palette::kWords : kDim);
      break;
    }
    f.overlay.textCentred(tx, namesLine.middle(), thing.name, can ? Palette::kWords : kDim,
                          words.hint * k);
  }
  f.overlay.textCentred(f.width / 2, hintLine.middle(), "A takes it", Palette::kDimWords,
                        words.hint * k);
}

} // namespace CosmicHex::Handheld
