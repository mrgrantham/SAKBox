#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardsHeld.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/Platform.hpp>

#include <ScratchPadd/Banner/Banner.hpp>

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
using namespace TopViewsDrawing;

namespace {
// A DS's pixels between a pile's cards (their bands show)
constexpr float kPileStep = 5;
// The badge saying how many a card stands for (a pile's past five, a kind's
// past one)
constexpr Scene::Colour kCountBadge{58, 74, 106};
struct NewCard {
  float dropped = 1; // (0 above the screen, 1 in its pile)
  float turned = 1;  // (CardFace::turnOf)
};

// A pile's cards past its front one (five shown at most)
constexpr int kBehindFront = 4;
} // namespace

float pilesLowered(StageLayout stage, float width, float height, float resourceWidth) {
#if defined(COSMIC_HEX_DESKTOP)
  if (showsHaveTheWholeScreen(stage, width, height))
    return 0;
  const ShowArea area = heldShowArea(stage, width, height);
  const float k = designScale(area.width);
  const float high = CardFace::heightOf(resourceWidth * showGrowth(stage, width, height));
  // (the tallest pile's top in the show area; a DS's 4 pixels, scaled, under
  // the band; the piles' foot as far above the screen's as above the area's)
  const float foot = area.y + area.height - 6 * k;
  const float tallest = foot - high - kBehindFront * kPileStep * k;
  const float under = ScratchPadd::Banner::topOn(height) +
                      ScratchPadd::Banner::heightAt(bannerScale(stage, width, height)) + 4 * k;
  return std::clamp(under - tallest, 0.0f, std::max(0.0f, height - 6 * k - foot));
#else
  (void)stage, (void)width, (void)height, (void)resourceWidth;
  return 0;
#endif
}

namespace {
// The five piles of resource cards along the bottom (Show resources' and
// cards gained's): `heldOf` each; each card's height by `showSlid` (0 below
// the screen, 1 in place: by its order across the piles), and a pile's
// newest `fresh` cards, at its back, as `newCard` has each (dropping in
// from above the screen, turning over as it comes). The order counted on
// past the piles, for what's drawn next
int drawPiles(const TopFrame &f, const Resources &heldOf, const std::function<float(int)> &showSlid,
              const Resources &fresh, const std::function<NewCard(Resource, int)> &newCard) {
  // (in the grown show area on a desktop's wide board, the cards and their
  // counts as much bigger: showGrowth)
  const ShowArea area = heldShowArea(f.stage, f.width, f.height);
  const float k = designScale(area.width), grown = showGrowth(f.stage, f.width, f.height);
  const TopPictures &p = f.pictures;
  const float rw = static_cast<float>(p.resourceWidth) * grown, rh = CardFace::heightOf(rw);
  // Five piles across with a little room between, their bottoms just above
  // the show area's edge (a console's screen's), or lower, under a banner's
  // band (pilesLowered)
  const float pileGap = 6 * k;
  const float pilesLeft = (f.width - (5 * rw + 4 * pileGap)) / 2;
  const float pileY = area.y + area.height - rh - 6 * k +
                      pilesLowered(f.stage, f.width, f.height, static_cast<float>(p.resourceWidth));
  int order = 0;
  for (int r = 0; r < kResources; ++r) {
    const int held = heldOf[static_cast<std::size_t>(r)];
    const int shown = std::max(1, std::min(held, kBehindFront + 1));
    const float x = pilesLeft + static_cast<float>(r) * (rw + pileGap);
    const int newest = std::min(fresh[static_cast<std::size_t>(r)], shown);
    for (int j = shown - 1; j >= 0; --j) {
      // (each card under the front one 5 pixels higher: its band shows)
      const float y = pileY - static_cast<float>(j) * kPileStep * k;
      float slid = y + (1 - showSlid(order++)) * (f.height - y + 4);
      // (a newly gained card, at the back: dropping down into its place,
      // turning over as it comes)
      const NewCard arriving =
          j >= shown - newest ? newCard(static_cast<Resource>(r), shown - 1 - j) : NewCard{};
      slid -= (1 - arriving.dropped) * (slid + rh + 4);
      // (the title on the front card's band, in its band's ink, faint
      // when there are none)
      turningCard(
          f, static_cast<Art::Card>(r), Art::kResourceBack, x, slid, rw, arriving.turned,
          {.title = j == 0 ? 1.0f : 0.0f,
           .titleInk = held == 0 ? std::optional(Scene::Colour{120, 128, 145}) : std::nullopt,
           .alpha = static_cast<std::uint8_t>(held == 0 ? 10 : 31),
           .distance = kPictureDistance - CardFace::kCardStep * static_cast<float>(shown - j)});
    }
    // Past five, how many in a badge on the front card, under its icon
    if (held > 5) {
      const float front = pileY + (1 - showSlid(order - 1)) * (f.height - pileY + 4);
      const float bw = 14 * k, bh = 10 * k;
      const Art::CardArea icon = CardFace::iconOf(static_cast<Art::Card>(r));
      const float by = front + (icon.y + icon.height + 4) * rw / Art::kCardWidth;
      f.overlay.rectangle(x + rw / 2 - bw / 2, by, bw, bh, kCountBadge);
      f.overlay.textCentred(x + rw / 2, by + bh / 2, std::to_string(held), Palette::kWords, grown);
    }
  }
  return order;
}
} // namespace

namespace {
// Each kind of action card in `contracts`, once, in the order first held,
// and how many of it
std::vector<HeldCardsLayout::Card> heldKinds(const std::vector<int> &contracts) {
  std::vector<HeldCardsLayout::Card> kinds;
  for (const int id : contracts)
    if (const auto card = cardOf(id)) {
      const auto same = std::ranges::find(kinds, *card, &HeldCardsLayout::Card::card);
      if (same == kinds.end())
        kinds.push_back({*card});
      else
        ++same->count;
    }
  return kinds;
}

// The room Show resources leaves round its action cards and their titles
// (heldCardsLayout), in the screen's pixels: a console's, where a pixel
// counts; a desktop's, a DS's sizes scaled as its other shows' are
struct KindsRoom {
  float margin;      // (at the show area's sides)
  float gap;         // (between cards)
  float aboveTitles; // (under a card)
  float abovePiles;  // (under the titles)
  float titlesApart; // (between neighbours on a line)
  float linesApart;  // (between two lines of titles)
};

// One card for each kind held, side by side across the show area `area`
// from the layout's top (set) down to `foot`, as big as fits; their
// titles on one line where they fit side by side, else on two, each
// title's neighbours on the other line
void layOutKinds(HeldCardsLayout &l, const std::vector<int> &contracts, const ShowArea &area,
                 float foot, float largestCard, float titleScale, const KindsRoom &room,
                 TextMeasure measure) {
  l.cards = heldKinds(contracts);
  if (l.cards.empty())
    return;
  const auto kinds = static_cast<float>(l.cards.size());
  float widest = 0;
  for (const HeldCardsLayout::Card &card : l.cards)
    widest = std::max(widest, measure.width(Art::wordsOf(card.card).shortTitle, titleScale));
  const float across = area.width - 2 * room.margin;
  // (a title's middle to the next one's on its line)
  const float titlesStep = widest + room.titlesApart;
  const bool oneLine = (kinds - 1) * titlesStep + widest <= across;
  const float line = measure.lineHeight(titleScale);
  const float titlesHigh = oneLine ? line : 2 * line + room.linesApart;
  // (as tall as fits between the top and the titles over the piles, and as
  // wide as lets the cards and the end titles across)
  float widestCard = largestCard;
  if (kinds > 1)
    widestCard = std::min({widestCard, (across - (kinds - 1) * room.gap) / kinds,
                           (across - widest) / (kinds - 1) - room.gap});
  l.cardWidth = CardFace::widthToFit(widestCard, foot - room.abovePiles - titlesHigh -
                                                     room.aboveTitles - l.top);
  l.cardHeight = CardFace::heightOf(l.cardWidth);
  // (each card's middle the same step from the last, centred; on two lines,
  // the titles take turns)
  const float step = std::max(l.cardWidth + room.gap, oneLine ? titlesStep : titlesStep / 2);
  const float first = area.x + area.width / 2 - (kinds - 1) * step / 2;
  const float titlesTop = l.top + l.cardHeight + room.aboveTitles;
  for (std::size_t i = 0; i < l.cards.size(); ++i) {
    const float middle = first + static_cast<float>(i) * step;
    const bool lower = !oneLine && i % 2 == 1;
    l.cards[i].left = middle - l.cardWidth / 2;
    l.cards[i].title = {middle, titlesTop + line / 2 + (lower ? line + room.linesApart : 0)};
  }
}
} // namespace

HeldCardsLayout heldCardsLayout(const std::vector<int> &contracts, StageLayout stage, float width,
                                float height, float largestCard, float resourceWidth,
                                TextMeasure measure) {
  HeldCardsLayout l;
  // (in the grown show area on a desktop's wide board, the cards and their
  // titles as much bigger: showGrowth)
  const ShowArea area = heldShowArea(stage, width, height);
  const float k = designScale(area.width), grown = showGrowth(stage, width, height);
  l.titleScale = grown;
  // (the cards keep to the room above the piles' place in the show area,
  // where the piles stand lower under a banner's band: pilesLowered)
  const float piles = area.y + area.height - 6 * k - CardFace::heightOf(resourceWidth * grown) -
                      kBehindFront * kPileStep * k;
  l.pilesTop = piles + pilesLowered(stage, width, height, resourceWidth);
  if (showsHaveTheWholeScreen(stage, width, height)) {
    // A console's screen: from under the PAUSED band at its top (the HUD's
    // top rows give way to it), a pixel or two apart (the 3DS's screen is
    // short for its width)
    constexpr float kUnderBand = 2;
    l.top = heldBandTop(stage, width, height) + ScratchPadd::Banner::heightAt(k) + kUnderBand;
    layOutKinds(l, contracts, area, piles, largestCard, l.titleScale,
                {.margin = 2,
                 .gap = 6 * k,
                 .aboveTitles = 1,
                 .abovePiles = 2,
                 .titlesApart = 3,
                 .linesApart = 1},
                measure);
    return l;
  }
  // A desktop's board: from the top of the show area, under the HUD's top
  // rows and the PAUSED band already (or under the band, where it's at the
  // top in the HUD's place), with room round the titles for the band
  // they're on (drawResources)
  l.top = std::max({28 * k, area.y + 4 * k,
                    heldBandTop(stage, width, height) + ScratchPadd::Banner::heightAt(k) + 2 * k});
  layOutKinds(l, contracts, area, piles, largestCard * grown, l.titleScale,
              {.margin = 2 * k,
               .gap = 8 * k,
               .aboveTitles = 3 * k,
               .abovePiles = 5 * k,
               .titlesApart = 3 * k,
               .linesApart = k},
              measure);
  return l;
}

float drawResources(const TopFrame &f, const Player &player, const CardsShow &show) {
  if (!show.showing(f.now))
    return 0;
  const TopPictures &p = f.pictures;
  int order = drawPiles(
      f, player.resources, [&](int o) { return show.arrived(o, f.now); }, Resources{},
      [](Resource, int) { return NewCard{}; });
  // The action cards across the top, smaller, each easing down, their
  // short titles under them
  const HeldCardsLayout l =
      heldCardsLayout(player.contracts, f.stage, f.width, f.height, static_cast<float>(p.cardWidth),
                      static_cast<float>(p.resourceWidth));
  const float w = l.cardWidth, h = l.cardHeight;
#if defined(COSMIC_HEX_DESKTOP)
  // (over a desktop's board, the titles on a band so bright tiles don't hide
  // them: round every title, on one line or two, under the cards, in the
  // show area)
  if (const ShowArea area = heldShowArea(f.stage, f.width, f.height);
      area.y > 0 && !l.cards.empty()) {
    const float k = designScale(area.width), gap = 8 * k,
                high = Scene::Overlay::lineHeight(l.titleScale) + 2 * k;
    float left = l.cards.front().left, right = l.cards.back().left + w;
    float top = l.cards.front().title.y, bottom = top;
    for (const HeldCardsLayout::Card &card : l.cards) {
      const float wide =
          Scene::Overlay::textWidth(Art::wordsOf(card.card).shortTitle, l.titleScale);
      left = std::min(left, card.title.x - wide / 2);
      right = std::max(right, card.title.x + wide / 2);
      top = std::min(top, card.title.y);
      bottom = std::max(bottom, card.title.y);
    }
    left = std::max(area.x, left - gap);
    right = std::min(area.x + area.width, right + gap);
    f.overlay.rectangle(
        left, top - high / 2, right - left, bottom - top + high,
        Palette::faded(Palette::withAlpha(Palette::kBand, kBandAlpha), show.arrived(order, f.now)));
  }
#endif
  for (const HeldCardsLayout::Card &card : l.cards) {
    const float in = show.arrived(order++, f.now);
    const float y = l.top - (1 - in) * (l.top + h + 4);
    cardFace(f, card.card, card.left, y, w, {.title = 0});
    f.overlay.textCentred(card.title.x, card.title.y, Art::wordsOf(card.card).shortTitle,
                          Palette::kWords, l.titleScale);
    // (a kind held more than once: how many, in a badge on the cream under
    // its art, as a pile says past five)
    if (card.count > 1) {
      const float u = w / Art::kCardWidth,
                  k = designScale(heldShowArea(f.stage, f.width, f.height).width);
      const float bw = std::min(14 * k, Art::kCardWords.width * u),
                  bh = std::min(10 * k, Art::kCardWords.height * u);
      const float bx = card.left + w / 2,
                  by = y + (Art::kCardWords.y + Art::kCardWords.height / 2) * u;
      f.overlay.rectangle(bx - bw / 2, by - bh / 2, bw, bh, kCountBadge);
      f.overlay.textCentred(bx, by, std::to_string(card.count), Palette::kWords, l.titleScale);
    }
  }
  // The board dimmed behind them all: in with the first card, and out with
  // the last
  const float shown = std::max(show.arrived(0, f.now), show.arrived(order - 1, f.now));
  dimBoard(f, shown);
  return shown;
}

void drawGained(const TopFrame &f, const Resources &held, const HandShow &show) {
  if (!show.showing(f.now))
    return;
  const float up = show.piles(f.now);
  drawPiles(
      f, held, [up](int) { return up; }, show.added(),
      [&](Resource r, int index) {
        return NewCard{show.card(r, index, f.now), show.turned(r, index, f.now)};
      });
}

} // namespace CosmicHex::Handheld
