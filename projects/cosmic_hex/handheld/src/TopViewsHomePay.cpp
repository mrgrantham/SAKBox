#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/GameWords.hpp>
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
// Where the home die faces you (a DS's pixels, scaled): up the middle of
// the screen, `kDieAcross` across its sides; the card held under it
constexpr float kDieY = 50, kDieAcross = 40, kCardBelowDie = 28;
// Their scale in a show area (showArea): a DS's sizes by the width, but no
// more than by the height, so the die and its whole card fit the 3DS's
// shorter screen
float homePayScale(const ShowArea &area) { return std::min(area.width / 256, area.height / 192); }
// Where the die faces you, its middle down the screen
float homeDieY(const ShowArea &area) { return area.y + kDieY * homePayScale(area); }
// The opening onto space left while the die is out: just under where the
// die seats (its face shows down to its settle's sink, and is gone into
// space as it dips: HomePayShow's kSeatSink and kDip)
constexpr float kHoleBelow = HomePayShow::kSeatSink + 0.02f;
static_assert(kHoleBelow < HomePayShow::kDip);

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

// How much smaller than its own size the die facing you is drawn: a little
// on every screen, so it's near enough for the backdrop behind it to be in
// front of the whole board (at its own size the nearest tiles were in front
// of it, left bright under a line across them), and on a desktop as every
// piece facing you is (facingShrink)
float homeDieShrink(StageLayout stage, float width, float height) {
  constexpr float kNearer = 0.85f;
  return kNearer * facingShrink(stage, width, height);
}
// Where the die faces you: up the middle of the show area, kDieAcross
// across (a DS's, scaled), as near as its size puts it (homeDieShrink)
Scene::Transform dieFacingYou(const TopFrame &f) {
  const ShowArea area = showArea(f.stage, f.width, f.height);
  return homeDieFacing(f.camera, f.width, f.height, f.width / 2, homeDieY(area),
                       kDieAcross * homePayScale(area) /
                           (homeDieShrink(f.stage, f.width, f.height) * nearness(f.camera)));
}

// The die from its place to facing you, as the show has it now (pulled out
// of its tile, flat at first and stretching: homeDieStretch; its place
// empty space while it's out, rippling where it leaves and seats)
void homeDie(const TopFrame &f, const HomePayShow::Die &die, Hex hex, Art::Face face) {
  if (die.out) {
    emptyPlace(f, hex);
    // (bowing up the screen: it leaps up and over, an arc; shrinking to
    // its size facing you once it's risen out)
    const Scene::Transform pose =
        homeDiePose(homeDieInBoard(BoardPieces::centre(hex)), dieFacingYou(f),
                    viewAxes(f.camera).up * 1.2f, die.lifted, die.sink, die.turn) *
        shrunk(homeDieShrink(f.stage, f.width, f.height) * nearness(f.camera),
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
                 bool yours) {
  const float k = f.k();
  const CardBox big = homePayCardBox(f.stage, f.width, f.height);
  const float givesScale = kGivesScale * k, heldX = f.width / 2;
  // (rising out of the die to under it as it grows)
  const float dieY = homeDieY(showArea(f.stage, f.width, f.height));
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

CardBox homePayCardBox(StageLayout stage, float width, float height) {
  // (as big as fits under the die, with what it gives under it, in the show
  // area)
  const ShowArea area = showArea(stage, width, height);
  const float k = area.width / 256, top = area.y + (kDieY + kCardBelowDie) * homePayScale(area);
  const float givesHeight = Scene::Overlay::lineHeight(kGivesScale * k);
  const float w = std::min(
      70 * k, CardFace::widthToFit(area.width, area.y + area.height - top - givesHeight - 8 * k));
  return {area.x + area.width / 2 - w / 2, top, w, CardFace::heightOf(w)};
}

FacingDepths homeDieDepths(StageLayout stage, float width, float height, float fieldOfView) {
  const float size = homeDieShrink(stage, width, height);
  const float across = kDieAcross * homePayScale(showArea(stage, width, height));
  const float die =
      size * kHomeDieScale * height / (across * 2 * std::tan(fieldOfView * kPi / 360));
  constexpr float kClearOfItsSpin = 1.4f; // (its corners reach 1.34 back as it spins)
  return {.piece = die, .backdrop = die + kClearOfItsSpin * size};
}

void drawHomePay(const TopFrame &f, const HomePayShow &show, const State &state, bool yours) {
  const HomePayShow::Pay *pay = show.current();
  const auto die = show.die(f.now);
  if (!pay || !die)
    return;
  const ShowArea area = showArea(f.stage, f.width, f.height);
  const float k = f.k(), dk = homePayScale(area);
  // A dim backdrop once it faces you, behind it (it rises through its
  // plane on the way up and back, so only near the end)
  const float facing = std::clamp((die->lifted - 0.85f) / 0.15f, 0.0f, 1.0f);
  dimBoard(f, facing, homeDieDepths(f.stage, f.width, f.height, f.camera.fieldOfView).backdrop);
  const std::optional<Hex> home = CardPlaces::homeOf(state, pay->player);
  const std::optional<Art::Face> face = home ? faceAt(state, *home) : std::nullopt;
  if (home && face)
    homeDie(f, *die, *home, *face);
  if (facing > 0.5f) {
    const std::string whose = yours ? "Your home" : f.names[pay->player] + "'s home";
    f.overlay.textCentred(f.width / 2, area.y + 8 * k, whose + " pays",
                          BoardColours::ofPlayer(pay->player), k);
  }
  if (show.waitingForChoice(f.now))
    f.overlay.textCentred(f.width / 2, area.y + (kDieY + kCardBelowDie + 8) * dk,
                          choiceWords(yours), Palette::kHighlight, 1.5f * k);
  if (const auto card = show.card(f.now))
    homePayCard(f, *card, state, pay->player, yours);
}

} // namespace CosmicHex::Handheld
