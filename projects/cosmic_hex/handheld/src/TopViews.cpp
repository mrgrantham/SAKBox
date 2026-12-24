#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>

#include <ScratchPadd/Banner/Banner.hpp>
#include <ScratchPadd/Motion/Motion.hpp>
#include <ScratchPadd/Scene/TextWrap.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
namespace Motion = ScratchPadd::Motion;
using namespace TopViewsDrawing;

namespace {
constexpr float kThreeDsWidth = 400, kThreeDsHeight = 240;
} // namespace

bool showsAsOnAConsole(StageLayout stage) { return stage != StageLayout::Desktop; }

ShowArea showArea(StageLayout stage, float width, float height) {
#if defined(COSMIC_HEX_CONSOLE)
  (void)stage;
  return {.width = width, .height = height}; // (a desktop's alone has more)
#else
  if (showsHaveTheWholeScreen(stage, width, height))
    return {.width = width, .height = height};
  // Between the HUD's top rows and the last move's band, where a 3DS's
  // height still fits (at whole pixels of the UI size, as the overlay draws
  // sharpest)
  const float spare = std::max(0.0f, height - kThreeDsHeight);
  const float top = std::min(std::ceil(topRowsBottom(stage, width, height)), spare);
  if (width <= kThreeDsWidth) {
    const float foot =
        std::max(std::floor(lastMoveBandTop(height, desktopGrowth(stage, width, height))),
                 top + kThreeDsHeight);
    return {.y = top, .width = width, .height = foot - top};
  }
  return {std::floor((width - kThreeDsWidth) / 2), std::max(std::floor(spare / 2), top),
          kThreeDsWidth, std::min(height, kThreeDsHeight)};
#endif
}

ShowArea grownShowArea(StageLayout stage, float width, float height) {
  const ShowArea area = showArea(stage, width, height);
#if defined(COSMIC_HEX_CONSOLE)
  return area;
#else
  if (showsHaveTheWholeScreen(stage, width, height) || width <= kThreeDsWidth)
    return area;
  const float growth = desktopGrowth(stage, width, height);
  const float top = std::ceil(topRowsBottom(stage, width, height));
  const float foot = std::floor(turnLineBandTop(height, growth));
  const float grown = std::min({growth, (foot - top) / kThreeDsHeight, width / kThreeDsWidth});
  if (grown <= 1)
    return area;
  // (at whole points, as the overlay draws sharpest)
  const float w = std::floor(kThreeDsWidth * grown), h = std::floor(kThreeDsHeight * grown);
  return {std::floor((width - w) / 2), std::clamp(std::floor((height - h) / 2), top, foot - h), w,
          h};
#endif
}

namespace {
// The PAUSED band's height on a desktop's board: as big as a desktop draws
// its banners (a 3DS's times desktopGrowth); and how far it is above the
// views it says hold the game (a DS's pixels, scaled)
float heldBandHeight(StageLayout stage, float width, float height) {
  return ScratchPadd::Banner::heightAt(designScale(showArea(stage, width, height).width) *
                                       desktopGrowth(stage, width, height));
}
constexpr float kHeldBandGap = 6;
} // namespace

ShowArea heldShowArea(StageLayout stage, float width, float height) {
  ShowArea area = grownShowArea(stage, width, height);
#if defined(COSMIC_HEX_DESKTOP)
  if (showsHaveTheWholeScreen(stage, width, height))
    return area;
  // (the band's top at the rows' foot, on a whole point; the area under it)
  const float bandTop = std::ceil(topRowsBottom(stage, width, height));
  const float under =
      std::ceil(bandTop + heldBandHeight(stage, width, height) + kHeldBandGap * area.width / 256);
  const float foot = std::floor(turnLineBandTop(height, desktopGrowth(stage, width, height)));
  if (area.y < under && under + area.height <= foot)
    area.y = under;
#else
  (void)stage, (void)width, (void)height;
#endif
  return area;
}

ShowWords showWords(StageLayout stage) {
  return showsAsOnAConsole(stage) ? ShowWords{} : kDesktopShowWords;
}

namespace {
// Where the PAUSED band goes above a desktop's show area, a little apart
// from it; none on a console's screen, or where it would be over the HUD's
// top rows
std::optional<float> heldBandAboveShowArea(StageLayout stage, float width, float height) {
  if (showsHaveTheWholeScreen(stage, width, height))
    return std::nullopt;
  // (above where Show resources and another player's panel are)
  const ShowArea area = heldShowArea(stage, width, height);
  const float top =
      std::floor(area.y - kHeldBandGap * area.width / 256 - heldBandHeight(stage, width, height));
  return top >= topRowsBottom(stage, width, height) ? std::optional(top) : std::nullopt;
}
} // namespace

float heldBandTop(StageLayout stage, float width, float height) {
  // (else at the top, the HUD's top rows giving way to it, as on a console)
  return heldBandAboveShowArea(stage, width, height).value_or(0.0f);
}

bool hudGivesWayToHeldBand(StageLayout stage, float width, float height) {
  return !heldBandAboveShowArea(stage, width, height);
}

float bannerScale(StageLayout stage, float width, float height) {
  return consoleCappedScale(width) * desktopGrowth(stage, width, height);
}

CardWordsFit cardWordsFit(Art::Card card, float width, float largest, TextMeasure measure) {
  const float u = width / Art::kCardWidth, smallest = std::min(1.0f, largest);
  const auto at = [&](float scale) {
    CardWordsFit fit{.scale = scale};
    for (const auto &line :
         Scene::wrapText(Art::wordsOf(card).words, Art::kCardWords.width * u,
                         [&](std::string_view text) { return measure.width(text, scale); }))
      fit.lines.emplace_back(line);
    const auto count = static_cast<float>(fit.lines.size());
    fit.whole =
        count * measure.lineHeight(scale) + (count - 1) * scale <= Art::kCardWords.height * u;
    return fit;
  };
  // (from the screen's words' size down, in four steps)
  const float step = (largest - smallest) / 4;
  for (float scale = largest; scale > smallest + step / 2; scale -= step)
    if (CardWordsFit fit = at(scale); fit.whole)
      return fit;
  return at(smallest);
}

void drawDimmedBoard(const TopFrame &f) { dimBoard(f, 1); }

namespace TopViewsDrawing {

float scaleToFit(std::string_view text, float width, float largest, float smallest,
                 TextMeasure measure, float height) {
  const float step = (largest - smallest) / 4;
  float scale = largest;
  while (scale > smallest &&
         (measure.width(text, scale) > width || measure.lineHeight(scale) > height))
    scale = std::max(smallest, scale - step);
  return scale;
}

float nearness([[maybe_unused]] const Scene::Camera &camera) {
#if defined(COSMIC_HEX_CONSOLE)
  return 1;
#else
  return static_cast<float>(camera.nearPlane) / kBoardNearPlane;
#endif
}

Scene::Transform showAt(const TopFrame &f, float x, float y, float w, float h, float distance) {
#if defined(COSMIC_HEX_CONSOLE)
  return onScreenAt(f.camera, f.width, f.height, x, y, w, h, distance);
#else
  const float near = nearness(f.camera);
  return onScreenAt(f.camera, f.width, f.height, x, y, w, h, distance * near) *
         Scene::Transform::scaling({1, 1, near});
#endif
}

void picture(const TopFrame &f, Scene::Mesh square, Scene::Texture texture, float x, float y,
             float w, float h, float distance) {
  f.renderer.draw(square, showAt(f, x, y, w, h, distance),
                  {.shading = Scene::Material::Shading::Unlit, .texture = texture});
}

void backdrop(const TopFrame &f, float top, Scene::Colour colour, float alpha, float distance) {
  f.renderer.draw(f.pictures.pictureSquare, showAt(f, 0, top, f.width, f.height, distance),
                  {.shading = Scene::Material::Shading::Unlit,
                   .colour = colour,
                   .alpha = static_cast<std::uint8_t>(std::lround(alpha))});
}

// How strongly every show over the board dims it (of 31)
constexpr float kBoardDim = 24;
void dimBoard(const TopFrame &f, float share, float distance) {
  if (share > 0)
    backdrop(f, 0, Palette::kFadeUnder, kBoardDim * share, distance);
}

bool showsHaveTheWholeScreen(StageLayout stage, float width, float height) {
  return showsAsOnAConsole(stage) || (width <= kThreeDsWidth && height <= kThreeDsHeight);
}

float showK(const TopFrame &f) {
  return designScale(grownShowArea(f.stage, f.width, f.height).width);
}

float showGrowth(StageLayout stage, float width, float height) {
  return grownShowArea(stage, width, height).width / showArea(stage, width, height).width;
}

float facingShrink(StageLayout stage, float width, float height) {
  return grownShowArea(stage, width, height).height / height;
}

Scene::Transform shrunk(float to, float share) {
  const float size = 1 + (to - 1) * std::clamp(share, 0.0f, 1.0f);
  return Scene::Transform::scaling({size, size, size});
}

void cardFace(const TopFrame &f, Art::Card card, float x, float y, float w, const CardLook &look) {
  const auto index = static_cast<std::size_t>(card);
  const float h = CardFace::heightOf(w), u = w / Art::kCardWidth;
  const float cw = w * CardFace::turnOf(look.turned).across, cx = x + (w - cw) / 2,
              cu = cw / Art::kCardWidth;
  if (cw < 0.5f)
    return;
  f.renderer.draw(f.pictures.cardLayers[index], showAt(f, cx, y, cw, h, look.distance),
                  {.shading = Scene::Material::Shading::Unlit,
                   .texture = f.pictures.cardShapes,
                   .alpha = look.alpha});
  const Art::CardArea icon = CardFace::iconOf(card);
  f.renderer.draw(f.pictures.cardIconSquares[index],
                  showAt(f, cx + icon.x * cu, y + icon.y * u, icon.width * cu, icon.height * u,
                         look.distance - CardFace::kIconLift),
                  {.shading = Scene::Material::Shading::Unlit,
                   .texture = f.pictures.cardIcons[index],
                   .alpha = look.alpha});
  if (look.turned < 1)
    return;
  const float k = look.wordsK > 0 ? look.wordsK : f.k();
  const Art::CardWords words = Art::wordsOf(card);
  if (look.title > 0) {
    const Scene::LineBox band{y + Art::kCardTitle.y * u,
                              y + (Art::kCardTitle.y + Art::kCardTitle.height) * u};
    const float scale = scaleToFit(words.shortTitle, Art::kCardTitle.width * u,
                                   std::max(1.0f, 2 * k), 1, TextMeasure{}, band.height());
    // (cut short when even the smallest is too wide: CardFace::titleToFit)
    f.overlay.textCentred(x + w / 2, band.middle(), CardFace::titleToFit(card, w, scale),
                          fadedIn(look.titleInk.value_or(CardFace::titleInkOf(card)), look.title,
                                  CardFace::bandOf(card)),
                          scale);
  }
  if (look.words > 0 && CardFace::hasWords(card)) {
    // (as large as lets them all fit: cardWordsFit; as many as the area
    // holds, should the smallest not)
    constexpr Scene::Colour kInk{40, 40, 48}, kCream{244, 241, 232};
    const Art::CardArea &area = Art::kCardWords;
    const CardWordsFit fit = cardWordsFit(card, w, k);
    const float lineHeight = Scene::Overlay::lineHeight(fit.scale),
                bottom = y + (area.y + area.height) * u;
    float top = y + area.y * u;
    for (const std::string &line : fit.lines) {
      if (top + lineHeight > bottom)
        break;
      f.overlay.text(x + area.x * u, top, line, fadedIn(kInk, look.words, kCream), fit.scale);
      top += lineHeight + fit.scale;
    }
  }
}

void turningCard(const TopFrame &f, Art::Card card, Art::CardBack back, float x, float y, float w,
                 float turned, const CardLook &look) {
  const CardFace::Turn turn = CardFace::turnOf(turned);
  if (turn.face) {
    CardLook over = look;
    over.turned = std::clamp(turned, 0.5f, 1.0f);
    cardFace(f, card, x, y, w, over);
    return;
  }
  const float cw = w * turn.across;
  if (cw >= 0.5f)
    picture(f, f.pictures.backSquare, f.pictures.backs[static_cast<std::size_t>(back)],
            x + (w - cw) / 2, y, cw, CardFace::heightOf(w), look.distance);
}

void caption(const TopFrame &f, float x, float y, std::string_view text,
             Scene::Colour consoleColour, float shown, float scale) {
#if defined(COSMIC_HEX_DESKTOP)
  const bool console = showsAsOnAConsole(f.stage);
#else
  constexpr bool console = true; // (a desktop's alone has the band)
#endif
  if (console) {
    f.overlay.textCentred(x, y, text, fadedIn(consoleColour, shown), scale);
    return;
  }
  // (the band half a capital past the letters' sides and a third of one
  // over and under them, a little darker than the last move's:
  // kCaptionBandAlpha)
  const Scene::Overlay::Ink ink = Scene::Overlay::inkOf(text, scale);
  const float capital = Scene::Overlay::inkOf("H", scale).height;
  const float across = ink.width + capital, down = ink.height + 2 * capital / 3;
  f.overlay.rectangle(x - across / 2, y - down / 2, across, down,
                      Palette::faded(Palette::withAlpha(Palette::kBand, kCaptionBandAlpha), shown));
  f.overlay.textCentred(x, y, text, Palette::faded(kCaptionWords, shown), scale);
}

std::string_view choiceWords(bool yours) { return yours ? "Your choice: below" : "Choosing..."; }

void flyingCard(const TopFrame &f, const FlyingCard &card) {
  const float grown = Motion::along(Motion::Curve::Settle, card.grown);
  const float leave = Motion::along(Motion::Curve::Anticipate, card.away);
  const float w = card.width * grown * (1 - 0.8f * std::max(0.0f, leave));
  const float h = CardFace::heightOf(w);
  const float rose = std::min(1.0f, grown);
  const float riseX = card.from.x + (card.held.x - card.from.x) * rose;
  const float riseY = card.from.y + (card.held.y - card.from.y) * rose;
  const float cx = Motion::arc(riseX, card.to.x, card.bow.x, leave);
  const float cy = Motion::arc(riseY, card.to.y, card.bow.y, leave);
  // (in face down, turned over once it's full size; its name on its band
  // once it's over, fading in)
  if (w > 1)
    turningCard(f, static_cast<Art::Card>(card.resource), Art::kResourceBack, cx - w / 2,
                cy - h / 2, w, card.turned,
                {.title = card.away <= 0 ? card.words : 0, .wordsK = card.wordsK});
}

ScreenPoint flightBow(bool toYourHand, float k) {
  return toYourHand ? ScreenPoint{18 * k, -30 * k} : ScreenPoint{-24 * k, 0};
}

} // namespace TopViewsDrawing
} // namespace CosmicHex::Handheld
