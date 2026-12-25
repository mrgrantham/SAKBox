#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PlanetFlourish.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>

#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
namespace Motion = ScratchPadd::Motion;
using namespace TopViewsDrawing;

namespace {
// make_number_chips.py's chip, in parts of its radius: the cream inside its
// rim (the rim's circle 46 of the picture's 50, its stroke 4 wide), the
// digits' middle above the chip's and their height (18 to 52 of its 100),
// and the dots' row below it, their size and spacing (72, 10 and 14 of 100)
constexpr float kCream = 0.88f, kDigitsUp = 0.33f, kDigitsTall = 0.72f;
constexpr float kDotsDown = 0.44f, kDotSize = 0.16f, kDotSpacing = 0.28f;
constexpr Scene::Colour kChip{242, 234, 216}, kInk{30, 30, 36}; // (make_number_chips.py's)

// A planet's flourish round its tile at `pose` facing you, `radius` its own,
// and its number's round its token
void flourish(const TopFrame &f, const Scene::Transform &pose, float radius,
              const Discovery::Found &found, const Discovery::Moment &moment) {
  // (motes round `middle`, `reach` from it their 1)
  const auto drawn = [&](const Flourish::Motes &motes, const Scene::Vector3 &middle, float reach) {
    float x = 0, y = 0, edgeX = 0, edgeY = 0;
    if (motes.count > 0 && f.toScreen(pose.apply(middle), x, y) &&
        f.toScreen(pose.apply(middle + Scene::Vector3{reach, 0, 0}), edgeX, edgeY))
      Flourish::draw(f.overlay, motes, x, y, std::hypot(edgeX - x, edgeY - y));
  };
  drawn(Flourish::ofPlanet(found.face, moment.sinceFaceUp), {0, 0, 0}, radius);
  drawn(Flourish::ofNumber(found.number, moment.sinceNumber), {0, kChipLift, kChipDown},
        kChipRadius);
}

// A number token's marks over its chip, on a tile at `pose` facing you
// (tokenMarks), the digits and dots fading in by `shown`
void tokenNumber(const TopFrame &f, const Scene::Transform &pose, int number, float shown) {
  float x = 0, y = 0, rightX = 0, rightY = 0, downX = 0, downY = 0;
  if (!f.toScreen(pose.apply({0, kChipLift, kChipDown}), x, y) ||
      !f.toScreen(pose.apply({kChipRadius, kChipLift, kChipDown}), rightX, rightY) ||
      !f.toScreen(pose.apply({0, kChipLift, kChipDown + kChipRadius}), downX, downY))
    return;
  // (the chip on the screen: its narrower way, if it isn't quite facing you)
  const float across =
      2 * std::min(std::hypot(rightX - x, rightY - y), std::hypot(downX - x, downY - y));
  const TokenMarks marks = tokenMarks(number, across);
  if (!marks.shown)
    return;
  for (int i = 0; i < marks.discSides; ++i) {
    const float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(marks.discSides);
    const float b = 2 * kPi * static_cast<float>(i + 1) / static_cast<float>(marks.discSides);
    f.overlay.triangle(x, y, x + marks.cream * std::cos(a), y + marks.cream * std::sin(a),
                       x + marks.cream * std::cos(b), y + marks.cream * std::sin(b), kChip);
  }
  const Scene::Colour ink = fadedIn(kInk, shown, kChip);
  f.overlay.textCentred(x, y + marks.digits.top + marks.digits.height / 2, std::to_string(number),
                        ink, marks.digitsScale);
  for (int i = 0; i < marks.dots; ++i)
    f.overlay.rectangle(std::round(x + marks.dotX(i) - marks.dotSize / 2),
                        std::round(y + marks.dotsY - marks.dotSize / 2), marks.dotSize,
                        marks.dotSize, ink);
}
} // namespace

TokenMarks tokenMarks(int number, float across) {
  TokenMarks marks;
  const float radius = across / 2;
  // The disc half a pixel inside the cream; the marks inside its flat
  // sides, with room for their corners' rounding to the screen's pixels
  // (half a pixel each way)
  marks.cream = kCream * radius - 0.5f;
  const float room = marks.cream * std::cos(kPi / static_cast<float>(marks.discSides)) - 0.75f;
  if (room <= 0)
    return marks;
  // The dots: on the picture's row, closer together if its ends would cross
  // the rim (never touching), and higher if even then they would
  marks.dots = 6 - std::abs(7 - number);
  marks.dotSize = std::max(2.0f, std::round(kDotSize * radius));
  marks.dotsY = kDotsDown * radius;
  marks.dotSpacing = kDotSpacing * radius;
  const float half = marks.dotSize / 2, gaps = static_cast<float>(marks.dots - 1);
  if (marks.dots > 1) {
    const float bottom = std::min(marks.dotsY + half, room);
    const float most = 2 * (std::sqrt(room * room - bottom * bottom) - half) / gaps;
    marks.dotSpacing = std::max(marks.dotSize + 1, std::min(marks.dotSpacing, most));
    const float halfRow = marks.dotSpacing * gaps / 2 + half;
    if (halfRow >= room)
      return marks;
    marks.dotsY = std::min(marks.dotsY, std::sqrt(room * room - halfRow * halfRow) - half);
  }
  if (std::hypot(marks.dotX(0) - half, marks.dotsY + half) > room || marks.dotsY - half <= 0)
    return marks;
  // The digits: in whole scales (the overlay draws them sharpest), as tall
  // as the picture's or smaller; as high as the picture's, or lower (not
  // into the dots) if their top corners would cross the rim
  const std::string words = std::to_string(number);
  const float gap = std::max(1.0f, 0.1f * radius);
  const float lowest = marks.dotsY - marks.dotSize / 2 - gap; // (their foot at most)
  for (float scale =
           std::max(1.0f, std::round(kDigitsTall * radius / Scene::Overlay::inkOf("8", 1).height));
       scale >= 1; --scale) {
    const Scene::Overlay::Ink ink = Scene::Overlay::inkOf(words, scale);
    const float halfWide = ink.width / 2;
    if (halfWide >= room)
      continue;
    const float reach = std::sqrt(room * room - halfWide * halfWide); // (up or down)
    const float middle = std::max(-kDigitsUp * radius, ink.height / 2 - reach);
    if (middle + ink.height / 2 > std::min(lowest, reach))
      continue;
    marks.shown = true;
    marks.digitsScale = scale;
    marks.digits = {.left = -halfWide,
                    .top = middle - ink.height / 2,
                    .width = ink.width,
                    .height = ink.height};
    return marks;
  }
  return marks;
}

DiscoveryLayout discoveryLayout(StageLayout stage, float width, float height,
                                Scene::LineHeight lineHeight) {
  const ShowArea area = grownShowArea(stage, width, height);
  const float k = designScale(area.width);
  // (room at the screen's edges, and between the words and the tile)
  const float margin = 3 * k, gap = 2 * k;
  constexpr float kMostOfTheHeight = 0.55f;
  const ShowWords words = showWords(stage);
  DiscoveryLayout layout{.headingScale = words.heading * k,
                         .titleScale = words.title * k,
                         .givesScale = words.label * k};
  const auto top = Scene::stackDown(
      area.y + margin, std::array{layout.headingScale, layout.titleScale}, gap, lineHeight);
  layout.heading = top[0];
  layout.title = top[1];
  // The tile is centred on the show area, so the room it has is twice the
  // nearer of the words above and below its middle
  const float middle = area.y + area.height / 2;
  const float roomAbove = middle - layout.title.bottom - gap;
  const float roomBelow =
      area.y + area.height - margin - lineHeight(layout.givesScale) - gap - middle;
  const float half = std::min({kMostOfTheHeight * area.height / 2, roomAbove, roomBelow});
  layout.tileHeight = 2 * half;
  layout.gives =
      Scene::stackDown(middle + half + gap, std::array{layout.givesScale}, 0, lineHeight)[0];
  return layout;
}

FacingDepths discoveryDepths(float tileShare, float fieldOfView, float tileRadius) {
  // (its corners 2 * tileRadius apart, `tileShare` of the view's height; no
  // nearer than its corners clear the camera's near plane as it turns over,
  // as a wide view, a desktop's fitted to its board, would put it: smaller
  // then, never cut)
  const float tile = std::max(2 * tileRadius / (tileShare * 2 * tanHalfField(fieldOfView)),
                              kBoardNearPlane + tileRadius);
  // The backdrop behind it, clear of the tile as it turns over (its top and
  // bottom corners swing a radius towards and away from you) whatever size
  // the words leave the tile, and well in front of the board
  constexpr float kClearOfItsTurn = 1.5f; // (radii)
  return {.piece = tile, .backdrop = tile + kClearOfItsTurn * tileRadius};
}

void drawDiscovery(const TopFrame &f, const DiscoveryShow &show,
                   const ScratchPadd::PictureSlot &closeUp,
                   const ScratchPadd::PictureSlot &closeUpBack, float wordsDim) {
  const auto moment = show.moment(f.now);
  const Discovery::Found *found = show.current();
  if (!moment || !found)
    return;
  const DiscoveryLayout layout = discoveryLayout(f.stage, f.width, f.height);
  // (another's find lighter: smaller, the board dimmed less)
  const Discovery::Beats &beats = show.beats();
  const float lifted = moment->lifted();
  // On the board: where it lies, flat (its axes the world's)
  const Scene::Vector3 onBoard = BoardPieces::centre(found->hex);
  const float radius = (BoardPieces::at({found->hex, 0}) - onBoard).length();
  // Facing you: in front of the camera, as tall as its words leave room
  // for (its corners `radius` from its middle, shrunk on a desktop:
  // facingShrink), its face towards you, its top up the screen
  const Scene::Camera &camera = f.camera;
  const float shrink = facingShrink(f.stage, f.width, f.height);
  const FacingDepths depths = discoveryDepths(beats.size * layout.tileHeight / f.height,
                                              camera.fieldOfView, radius * shrink);
  // A dim backdrop while it faces you, behind it: in as it turns over, gone
  // early on its way back (the tile passes through its plane on the way up
  // and down)
  dimBoard(f, beats.dim * moment->turn * std::max(0.0f, 1 - 4 * moment->down), depths.backdrop);
  const auto [forward, right, screenUp] = viewAxes(camera);
  const float near = nearness(camera);
  // (in its show area's middle: a console's screen's)
  const ShowArea area = grownShowArea(f.stage, f.width, f.height);
  const Scene::Vector3 facing = solidOnScreen(camera, f.width, f.height, f.width / 2,
                                              area.y + area.height / 2, 1, depths.piece * near)
                                    .position();
  const Scene::Transform facingYou =
      Scene::Transform::fromAxes(forward.cross(screenUp), forward * -1, screenUp * -1, facing);
  // Between: its axes carried from one to the other (rigidBetween: flat
  // while it dips or settles, it stays rigid), its place along an arc
  // bowing up the screen (not a straight line)
  const Scene::Vector3 place = Motion::arc(onBoard, facing, screenUp * (0.8f * radius), lifted);
  const Scene::Transform pose =
      rigidBetween(Scene::Transform::translation(onBoard), facingYou, lifted, place) *
      shrunk(shrink * near, lifted);
  // Turning over about its x axis, as on the board: face down till halfway
  const float turn = moment->turn * kPi;
  const bool faceUp = turn > kPi / 2;
  const auto spin = Scene::Transform::rotation({1, 0, 0}, faceUp ? turn - kPi : turn);
  const Art::Face face = faceUp ? found->face : found->faceDown;
  // (each side sharp when its close-up holds it: the face, or the back
  // flying up face down; else the board's own picture)
  const ScratchPadd::PictureSlot &sharp = faceUp ? closeUp : closeUpBack;
  const Scene::Texture texture = sharp.showing(static_cast<int>(face))
                                     ? sharp.texture()
                                     : f.pictures.faces[static_cast<std::size_t>(face)];
  f.renderer.draw(
      f.pictures.hexTile, pose * spin,
      texture ? Scene::Material{.shading = Scene::Material::Shading::Toon, .texture = texture}
              : Scene::Material{.shading = Scene::Material::Shading::Toon,
                                .colour = BoardColours::ofFace(face)});
  // Its number token dropped on from above once it's face up (from up the
  // screen while it faces you), riding it back down
  const Scene::Texture chip = f.pictures.chips[static_cast<std::size_t>(found->number)];
  if (found->number > 0 && moment->turn >= 1 && chip) {
    const float drop = (1 - moment->chip) * 2.5f * radius;
    f.renderer.draw(f.pictures.numberChip, pose * Scene::Transform::translation({0, 0, -drop}),
                    Scene::Material{.shading = Scene::Material::Shading::Toon, .texture = chip});
  }
  // Its flourishes and its words, while it faces you (the words dimmed under
  // salvage's cards; the flourishes under the words)
  if (lifted > 0.98f) {
    flourish(f, pose, radius, *found, *moment);
    const float shown = 1 - std::clamp(wordsDim, 0.0f, 1.0f);
    f.overlay.textCentred(f.width / 2, layout.heading.middle(), f.names[found->by] + " discovers",
                          fadedIn(BoardColours::ofPlayer(found->by), shown), layout.headingScale);
    // (once it's turned over, fading in)
    if (moment->named > 0) {
      f.overlay.textCentred(f.width / 2, layout.title.middle(), found->name,
                            fadedIn(Palette::kWords, moment->named * shown), layout.titleScale);
      caption(f, f.width / 2, layout.gives.middle(), found->gives, Palette::kSoftWords,
              moment->named * shown, layout.givesScale);
    }
    // The token's number and dots written sharp over its picture (a small
    // texture's marks blur), on a disc of the chip's cream inside its rim
    // (tokenMarks), once it's down (its drop overshoots its place)
    if (found->number > 0 && moment->numbered > 0)
      tokenNumber(f, pose, found->number, moment->numbered);
  }
}

float salvageCardWidth(StageLayout stage, float width, float height, Scene::LineHeight lineHeight) {
  // (a DS's 64 at most, and 2:3 between the find's name and what it gives,
  // clear of both)
  const DiscoveryLayout layout = discoveryLayout(stage, width, height, lineHeight);
  const ShowArea area = grownShowArea(stage, width, height);
  const float k = designScale(area.width);
  return std::min(kSalvageCardWidth * k,
                  CardFace::widthToFit(area.width, layout.gives.top - layout.title.bottom - 4 * k));
}

std::vector<ScreenPoint> salvageCardMiddles(StageLayout stage, float width, float height, int cards,
                                            Scene::LineHeight lineHeight) {
  const DiscoveryLayout layout = discoveryLayout(stage, width, height, lineHeight);
  const float k = designScale(grownShowArea(stage, width, height).width);
  const float w = salvageCardWidth(stage, width, height, lineHeight), gap = 12 * k;
  const float y = (layout.title.bottom + layout.gives.top) / 2;
  const float left =
      width / 2 -
      (static_cast<float>(cards) * w + static_cast<float>(std::max(0, cards - 1)) * gap) / 2;
  std::vector<ScreenPoint> middles;
  middles.reserve(static_cast<std::size_t>(std::max(0, cards)));
  for (int i = 0; i < cards; ++i)
    middles.push_back({left + w / 2 + static_cast<float>(i) * (w + gap), y});
  return middles;
}

void drawSalvage(const TopFrame &f, const SalvageShow &show, const State &state, int you) {
  if (!show.on())
    return;
  const float k = showK(f);
  const std::vector<ScreenPoint> middles =
      salvageCardMiddles(f.stage, f.width, f.height, show.howMany());
  const bool yours = you >= 0 && show.player() == you;
  if (show.waitingForChoice(f.now) && !f.bannerOver)
    f.overlay.textCentred(f.width / 2, middles.front().y, choiceWords(yours), Palette::kHighlight,
                          showWords(f.stage).label * k);
  const float w = salvageCardWidth(f.stage, f.width, f.height), h = CardFace::heightOf(w);
  const CardPlaces::Point to = CardPlaces::at(f, state, show.player(), you);
  for (const SalvageShow::Card &card : show.cards(f.now)) {
    const ScreenPoint held = middles[static_cast<std::size_t>(card.slot) % middles.size()];
    // (up from below the screen, where it was picked)
    flyingCard(f, {.resource = card.resource,
                   .width = w,
                   .from = {held.x, f.height + h},
                   .held = held,
                   .to = to,
                   .bow = flightBow(yours, k),
                   .grown = card.in,
                   .turned = card.turned,
                   .away = card.away,
                   .words = card.words,
                   .wordsK = k});
  }
}

} // namespace CosmicHex::Handheld
