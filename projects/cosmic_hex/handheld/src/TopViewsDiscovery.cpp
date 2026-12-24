#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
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
// A number token's dots (one for each way two dice make it) over its chip,
// sharp: the chip's own are too small to read close up. make_number_chips.py's
// row: dots at 72 of the chip's 100, 14 apart
void tokenDots(const TopFrame &f, const Scene::Transform &pose, int number, float shown,
               float across) {
  const float dotsDown = kChipDown + 0.44f * kChipRadius; // (the row's middle)
  float x = 0, y = 0;
  if (!f.toScreen(pose.apply({0, kChipLift, dotsDown}), x, y))
    return;
  const int ways = 6 - std::abs(7 - number);
  const float spacing = 0.14f * across, size = std::max(2.0f, std::round(0.08f * across));
  constexpr Scene::Colour kChip{242, 234, 216}, kInk{30, 30, 36}; // (make_number_chips.py's)
  // (a band of the chip's colour over the blurred ones, then the dots)
  const float bandWide = (static_cast<float>(ways) - 1) * spacing + 2 * size;
  f.overlay.rectangle(x - bandWide / 2, y - size, bandWide, 2 * size, kChip);
  const float first = x - (static_cast<float>(ways) - 1) * spacing / 2;
  for (int i = 0; i < ways; ++i)
    f.overlay.rectangle(std::round(first + static_cast<float>(i) * spacing - size / 2),
                        std::round(y - size / 2), size, size, fadedIn(kInk, shown, kChip));
}

// A number token's number over its chip, on a tile at `pose` facing you
void tokenNumber(const TopFrame &f, const Scene::Transform &pose, int number, float shown) {
  const float digitsDown = kChipDown - 0.33f * kChipRadius; // (the digits' middle)
  float x = 0, y = 0, edgeX = 0, edgeY = 0;
  if (!f.toScreen(pose.apply({0, kChipLift, digitsDown}), x, y) ||
      !f.toScreen(pose.apply({kChipRadius, kChipLift, digitsDown}), edgeX, edgeY))
    return;
  const float across = 2 * std::hypot(edgeX - x, edgeY - y); // (the chip, on the screen)
  const std::string words = std::to_string(number);
  // (a whole scale, as the overlay draws sharpest, the digits' height)
  const float scale =
      std::max(1.0f, std::round(0.36f * across / Scene::Overlay::inkOf("8", 1).height));
  const auto ink = Scene::Overlay::inkOf(words, scale);
  constexpr Scene::Colour kChip{242, 234, 216}, kInk{30, 30, 36}; // (make_number_chips.py's)
  const float w = std::max(ink.width + 4, 0.62f * across), h = ink.height + 4;
  f.overlay.rectangle(x - w / 2, y - h / 2, w, h, kChip);
  f.overlay.textCentred(x, y, words, fadedIn(kInk, shown, kChip), scale);
  tokenDots(f, pose, number, shown, across);
}
} // namespace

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
  // Its words, while it faces you (dimmed under salvage's cards)
  if (lifted > 0.98f) {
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
    // The token's number written sharp over its picture (a small texture's
    // digits blur), on the chip's cream where its digits are (20 to 56 of
    // its picture's 100), once it's down (its drop overshoots its place)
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
  if (show.waitingForChoice(f.now))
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
