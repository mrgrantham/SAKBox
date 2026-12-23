#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/GameWords.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
using namespace TopViewsDrawing;

namespace {
// Where the home die faces you at its smallest (a DS's pixels, scaled): up
// the middle of the screen, `kDieAcross` across its sides; the card held
// under it
constexpr float kDieY = 50, kDieAcross = 40, kCardBelowDie = 28;
// (its card's top this far under its sides' foot, however big it is)
constexpr float kCardGap = kCardBelowDie - kDieAcross / 2;
// The highest a bigger die's top goes (a DS's pixels, scaled): this far
// under the top of a console's screen, under whose home pays (its words'
// middle 8 down); on a desktop's board this far under the HUD's top rows,
// its words above it
constexpr float kDieTopAtMost = 16, kTitleDown = 8;
// (spinning, its corners reach 2 / sqrt(3) of its across up and down)
constexpr float kAcrossCorners = 1.1547005f;
// How far in front of the camera its backdrop may be (board units, as on a
// console: nearness), and the nearest its own front may come: the board's
// nearest pieces are at 8.6 (DiscoveryLayout_test) and the near plane at 3
// (kBoardNearPlane), each with a little to spare
constexpr float kFarthestBackdrop = 8.4f, kNearestFront = 3.3f;
// How far behind its middle its backdrop is, a share of its size (its
// corners reach 1.34 back as it spins)
constexpr float kClearOfItsSpin = 1.4f;
// The least of its card's height a bigger die leaves it, a share of its
// height under the die at its smallest, where even the show area grown
// down to the turn's line (homePayFoot) can't hold it whole: in a small
// window under the move's close-up the die grows no more than that leaves
// room for
constexpr float kLeastCardShare = 1.0f / 3;
// The fewest units of depth a pixel of its across may take: so near and big
// (for its backdrop to stay in front of the board), any bigger on the screen
// would bring its front past kNearestFront
constexpr float kLeastDepthPerAcross =
    kClearOfItsSpin * (kFarthestBackdrop + kNearestFront) / (kFarthestBackdrop - kNearestFront);
// Their scale in a show area (showArea): a DS's sizes by the width, but no
// more than by the height, so the die and its whole card fit the 3DS's
// shorter screen
float homePayScale(const ShowArea &area) { return std::min(area.width / 256, area.height / 192); }
// The opening onto space left while the die is out: just under where the
// die seats (its face shows down to its settle's sink, and is gone into
// space as it dips: HomePayShow's kSeatSink and kDip)
constexpr float kHoleBelow = HomePayShow::kSeatSink + 0.02f;
static_assert(kHoleBelow < HomePayShow::kDip);

// The lowest its card and what it gives may reach: the show area's foot on
// a console; on a desktop's board the show area grows down with a grown die
// as far as the turn's line (its band's top), so the card under it keeps
// its size at the die's smallest (the board under the show area is dimmed
// all the same)
float homePayFoot(StageLayout stage, float height, const ShowArea &area) {
  const float areaFoot = area.y + area.height;
  if (showsAsOnAConsole(stage))
    return areaFoot;
  return std::max(areaFoot, std::floor(turnLineBandTop(height)));
}

// The face a planet's tile shows at `hex`, as the board draws it
std::optional<Art::Face> faceAt(const State &state, Hex hex) {
  for (const Planet &planet : state.planets)
    if (planet.hex == hex)
      return faceOf(planet);
  return std::nullopt;
}

// The home's tile's place while its die is out: empty space, as though no
// tile had ever been there (homeDieHole: the board's own background colour,
// so the die's lower part is hidden in it as it rises out)
void emptyPlace(const TopFrame &f, Hex hex) {
  if (f.pictures.hexTile)
    f.renderer.draw(f.pictures.hexTile, homeDieHole(BoardPieces::centre(hex), kHoleBelow),
                    {.shading = Scene::Material::Shading::Unlit, .colour = BoardColours::kSpace});
}

// Space rippling at the home's place (spaceRipple: a wormhole opening as
// the die leaves, and closing as it seats), `ripple` of the way through
void homeDieRipple(const TopFrame &f, Hex hex, float ripple) {
  if (!f.pictures.hexRing)
    return;
  for (const RippleRing &ring : spaceRipple(ripple))
    if (ring.material.alpha > 0)
      f.renderer.draw(f.pictures.hexRing,
                      BoardPieces::onHex(hex) * Scene::Transform::rotation({0, 1, 0}, ring.turn) *
                          Scene::Transform::scaling({ring.spread, 1, ring.spread}),
                      ring.material);
}

// The die at `pose`, `stretch` of its length (homeDieStretch): its body,
// and on its end the home's own tile (the board's tile mesh, with the face
// texture the board already has loaded)
void homeDieAt(const TopFrame &f, const Scene::Transform &pose, float stretch, Art::Face face) {
  if (f.pictures.homeDie)
    f.renderer.draw(f.pictures.homeDie, homeDieBody(pose, stretch),
                    {.shading = Scene::Material::Shading::Lit});
  if (!f.pictures.hexTile)
    return;
  const Scene::Texture texture = f.pictures.faces[static_cast<std::size_t>(face)];
  f.renderer.draw(
      f.pictures.hexTile, homeDieFace(pose),
      texture ? Scene::Material{.shading = Scene::Material::Shading::Toon, .texture = texture}
              : Scene::Material{.shading = Scene::Material::Shading::Toon,
                                .colour = BoardColours::ofFace(face)});
}

// How much smaller than its own size the die facing you at its smallest is
// drawn: a little on every screen, so it's near enough for the backdrop
// behind it to be in front of the whole board, and on a desktop as every
// piece facing you is (facingShrink)
float homeDieShrink(StageLayout stage, float width, float height) {
  constexpr float kNearer = 0.85f;
  return kNearer * facingShrink(stage, width, height);
}
// How far a die of size 1 is from the camera for each pixel it's across, on
// a screen `height` tall seen with `fieldOfView` (homeDieFacing's)
float depthPerAcross(float height, float fieldOfView) {
  return kHomeDieScale * height / (2 * std::tan(fieldOfView * kPi / 360));
}
// Where the die faces you: up the middle of the screen, as big as
// homeDieLayout has it, as near as its size puts it
Scene::Transform dieFacingYou(const TopFrame &f, const HomeDieLayout &layout) {
  return homeDieFacing(f.camera, f.width, f.height, f.width / 2, layout.y,
                       layout.across / (layout.size * nearness(f.camera)));
}

// The die from its place to facing you, as the show has it now (pulled out
// of its tile, flat at first and stretching: homeDieStretch; its place
// empty space while it's out, rippling where it leaves and seats)
void homeDie(const TopFrame &f, const HomePayShow::Die &die, Hex hex, Art::Face face,
             const HomeDieLayout &layout) {
  if (die.out) {
    emptyPlace(f, hex);
    // (bowing up the screen: it leaps up and over, an arc; from its own
    // size to its size facing you once it's risen out)
    const Scene::Transform pose =
        homeDiePose(homeDieInBoard(BoardPieces::centre(hex)), dieFacingYou(f, layout),
                    viewAxes(f.camera).up * 1.2f, die.lifted, die.sink, die.turn) *
        shrunk(layout.size * nearness(f.camera),
               (die.lifted - kHomeDieRisen) / (1 - kHomeDieRisen));
    homeDieAt(f, pose, homeDieStretch(die.lifted), face);
  }
  if (die.ripple)
    homeDieRipple(f, hex, *die.ripple);
}

// What a home's card gives, written under it: its scale (a DS's)
constexpr float kGivesScale = 1.5f;

// The card out of the die, held big with its name, then off to its player
// (flyingCard), what it gives under it
void homePayCard(const TopFrame &f, const HomePayShow::Card &card, const State &state, int player,
                 bool yours, const HomeDieLayout &layout) {
  const float k = f.k();
  const CardBox &big = layout.card;
  const float givesScale = kGivesScale * k, heldX = f.width / 2;
  // (rising out of the die to under it as it grows)
  const float dieY = layout.y;
  flyingCard(f, {.resource = card.resource,
                 .width = big.width,
                 .from = {heldX, dieY},
                 .held = {heldX, big.y + big.height / 2},
                 .to = CardPlaces::at(f, state, player, yours ? player : -1),
                 .bow = flightBow(yours, k),
                 .grown = card.grown,
                 .turned = card.turned,
                 .away = card.away,
                 .words = card.words});
  // (what it gives under it, once it's turned over, fading in)
  if (card.away <= 0 && card.words > 0) {
    const auto [gives] = Scene::stackDown(big.y + big.height + 4 * k, std::array{givesScale}, 0);
    f.overlay.textCentred(f.width / 2, gives.middle(),
                          "+1 " + std::string(GameWords::of(card.resource)),
                          fadedIn(Palette::kWords, card.words), givesScale);
  }
}
} // namespace

float homeDieAcrossOnBoard(const Scene::Camera &camera, float height, const Scene::Vector3 &tile) {
  const Scene::Transform inBoard = homeDieInBoard(tile);
  const Scene::Vector3 leaving = homeDiePose(inBoard, inBoard, {}, kHomeDieRisen, 0, 0).position();
  const float depth = (leaving - camera.eye).dot(viewAxes(camera).forward);
  if (depth <= 0)
    return 0; // (behind the camera: not seen)
  return depthPerAcross(height, static_cast<float>(camera.fieldOfView)) / depth;
}

HomeDieLayout homeDieLayout(StageLayout stage, float width, float height, float fieldOfView,
                            float dieOnBoard) {
  const ShowArea area = showArea(stage, width, height);
  const float k = std::min(width, 400.0f) / 256, dk = homePayScale(area);
  const float smallest = kDieAcross * dk, perAcross = depthPerAcross(height, fieldOfView);
  const float givesHeight = Scene::Overlay::lineHeight(kGivesScale * k);
  const float areaFoot = area.y + area.height, grownFoot = homePayFoot(stage, height, area);
  // (a card as wide as fits from `top` down to `bottom`, what it gives
  // under it)
  const auto cardWidthFrom = [&](float top, float bottom) {
    return std::min(70 * k, CardFace::widthToFit(area.width, bottom - top - givesHeight - 8 * k));
  };
  // Where its top may go: as high as its words (or the HUD's top rows)
  // leave room, but no higher than at its smallest; and its foot: no lower
  // than leaves its card its size at the die's smallest (`usual`) above
  // the grown show area's foot, nor than leaves it kLeastCardShare of its
  // height in the show area
  const float foot = area.y + (kDieY + kDieAcross / 2) * dk;
  const float smallestCardTop = area.y + (kDieY + kCardBelowDie) * dk;
  const float usual = cardWidthFrom(smallestCardTop, areaFoot);
  const float smallestTop = foot - smallest / 2 - smallest / 2 * kAcrossCorners;
  const float room = showsAsOnAConsole(stage) ? area.y : topRowsBottom(stage, width, height);
  const float highest = std::min(room + kDieTopAtMost * k, smallestTop);
  const auto footLeaving = [&](float bottom, float cardHeight) {
    return bottom - givesHeight - 8 * k - cardHeight - kCardGap * dk;
  };
  const float lowestFoot =
      std::max(footLeaving(grownFoot, CardFace::heightOf(usual)),
               footLeaving(areaFoot, kLeastCardShare * CardFace::heightOf(usual)));
  // How big: kHomeDieGrowth times as it looked on the board, never smaller
  // than at its smallest, nor bigger than fits between those, nor so big it
  // can't be near enough (and drawn big enough) to stay in front of the
  // board without passing the near plane
  const float fits = 2 * (lowestFoot - highest) / (1 + kAcrossCorners);
  const float across = std::max(
      smallest, std::min({kHomeDieGrowth * dieOnBoard, fits, perAcross / kLeastDepthPerAcross}));
  // Grown up from its smallest's foot as far as it may go; past that, lower
  const float y = std::max(foot - across / 2, highest + across / 2 * kAcrossCorners);
  const float top = y - across / 2 * kAcrossCorners;
  // How big its 3D is drawn: as near as at its smallest where its backdrop
  // stays in front of the board there (drawn as much bigger as it's
  // bigger), else nearer and so less big
  const float atSmallest = homeDieShrink(stage, width, height);
  const float size = std::min(atSmallest * across / smallest,
                              kFarthestBackdrop / (perAcross / across + kClearOfItsSpin));
  // Its card under it, as big as fits above what it gives, down to the
  // grown show area's foot, but no bigger than at the die's smallest
  const float cardTop = std::max(smallestCardTop, y + across / 2 + kCardGap * dk);
  const float w = std::min(usual, cardWidthFrom(cardTop, grownFoot));
  return {.across = across,
          .y = y,
          .size = size,
          .titleY = std::min(area.y + kTitleDown * k, top - kTitleDown * k),
          .card = {area.x + area.width / 2 - w / 2, cardTop, w, CardFace::heightOf(w)}};
}

CardBox homePayCardBox(StageLayout stage, float width, float height) {
  // (the field of view only limits a die bigger than its smallest)
  constexpr float kAnyFieldOfView = 50, kNoneMeasured = 0;
  return homeDieLayout(stage, width, height, kAnyFieldOfView, kNoneMeasured).card;
}

FacingDepths homeDieDepths(StageLayout stage, float width, float height, float fieldOfView,
                           float dieOnBoard) {
  const HomeDieLayout layout = homeDieLayout(stage, width, height, fieldOfView, dieOnBoard);
  const float die = layout.size * depthPerAcross(height, fieldOfView) / layout.across;
  return {.piece = die, .backdrop = die + kClearOfItsSpin * layout.size};
}

void drawHomePay(const TopFrame &f, const HomePayShow &show, const State &state, bool yours,
                 float dieOnBoard) {
  const HomePayShow::Pay *pay = show.current();
  const auto die = show.die(f.now);
  if (!pay || !die)
    return;
  const float k = f.k();
  const auto fieldOfView = static_cast<float>(f.camera.fieldOfView);
  const HomeDieLayout layout = homeDieLayout(f.stage, f.width, f.height, fieldOfView, dieOnBoard);
  // A dim backdrop once it faces you, behind it (it rises through its
  // plane on the way up and back, so only near the end)
  const float facing = std::clamp((die->lifted - 0.85f) / 0.15f, 0.0f, 1.0f);
  dimBoard(f, facing, homeDieDepths(f.stage, f.width, f.height, fieldOfView, dieOnBoard).backdrop);
  const std::optional<Hex> home = CardPlaces::homeOf(state, pay->player);
  const std::optional<Art::Face> face = home ? faceAt(state, *home) : std::nullopt;
  if (home && face)
    homeDie(f, *die, *home, *face, layout);
  if (facing > 0.5f) {
    const std::string whose = yours ? "Your home" : f.names[pay->player] + "'s home";
    f.overlay.textCentred(f.width / 2, layout.titleY, whose + " pays",
                          BoardColours::ofPlayer(pay->player), k);
  }
  if (show.waitingForChoice(f.now))
    f.overlay.textCentred( // (where its card will be)
        f.width / 2, layout.card.y + kCardGap * homePayScale(showArea(f.stage, f.width, f.height)),
        choiceWords(yours), Palette::kHighlight, 1.5f * k);
  // (two as it pays again: the one before flying off as the next grows)
  for (const HomePayShow::Card &card : show.cards(f.now))
    homePayCard(f, card, state, pay->player, yours, layout);
}

} // namespace CosmicHex::Handheld
