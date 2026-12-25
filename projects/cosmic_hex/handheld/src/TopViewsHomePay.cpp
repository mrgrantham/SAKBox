#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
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
#include <string_view>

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
// The room between its card and what it gives under it, and under that (a
// DS's pixels, scaled)
constexpr float kGivesGap = 4;
// The highest a bigger die's top goes (a DS's pixels, scaled): this far
// under the top of a console's screen, under whose home pays (its words'
// middle 8 down); on a desktop's board this far under the HUD's top rows,
// its words above it
constexpr float kDieTopAtMost = 16, kTitleDown = 8;
// (spinning, its corners reach 2 / sqrt(3) of its across up and down)
constexpr float kAcrossCorners = 1.1547005f;
// On a desktop, how far whose home pays is from the die's drawn top under
// it, and from the HUD's top rows over it: half its capitals' height, so it
// sits nearer the die it heads than anything else, and never on it
constexpr float kHeadingGapCaps = 0.5f;
// The tallest a heading's letters reach, top to foot: a capital's top to a
// descender's foot ("Your home pays", "Vega's home pays")
constexpr std::string_view kTallestLetters = "Hy";
// How far in front of the camera its backdrop may be (board units, as on a
// console: nearness), and the nearest its own front may come: the board's
// nearest pieces are at 8.6 (DiscoveryLayout_test) and the near plane at 3
// (kBoardNearPlane), each with a little to spare
constexpr float kFarthestBackdrop = 8.4f, kNearestFront = 3.3f;
// How far behind its middle its backdrop is, a share of its size (its
// corners reach 1.34 back as it spins)
constexpr float kClearOfItsSpin = 1.4f;
// On a console, the least of its card's height a bigger die leaves it, a
// share of its height under the die at its smallest: under the move's
// close-up the die grows no more than that leaves room for
constexpr float kLeastCardShare = 1.0f / 3;
// On a desktop, the least of the die's across its card is tall with what
// it gives under it: where under it would leave the card smaller, what it
// gives goes beside it (in a short window under the move's close-up), so
// the card, what's paid, stays big beside the die
constexpr float kCardShareOfDie = 0.6f;
// ...and how far what it gives is from the card then: a capital's height
constexpr float kBesideGapCaps = 1;
// The fewest units of depth a pixel of its across may take: so near and big
// (for its backdrop to stay in front of the board), any bigger on the screen
// would bring its front past kNearestFront
constexpr float kLeastDepthPerAcross =
    kClearOfItsSpin * (kFarthestBackdrop + kNearestFront) / (kFarthestBackdrop - kNearestFront);
// Their scale in a show area (showArea): a DS's sizes by the width, but no
// more than by the height, so the die and its whole card fit the 3DS's
// shorter screen
float homePayScale(const ShowArea &area) {
  return std::min(designScale(area.width), area.height / 192);
}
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
float homePayFoot(StageLayout stage, float width, float height, const ShowArea &area) {
  const float areaFoot = area.y + area.height;
  if (showsAsOnAConsole(stage))
    return areaFoot;
  return std::max(areaFoot,
                  std::floor(turnLineBandTop(height, desktopGrowth(stage, width, height))));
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
  return kHomeDieScale * height / (2 * tanHalfField(fieldOfView));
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

// The card out of the die, held big with its name, then off to its player
// (flyingCard), what it gives under it
void homePayCard(const TopFrame &f, const HomePayShow::Card &card, const State &state, int player,
                 bool yours, const HomeDieLayout &layout) {
  const float k = showK(f);
  const CardBox &big = layout.card;
  const float givesScale = layout.givesScale, heldX = f.width / 2;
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
                 .words = card.words,
                 .wordsK = k});
  // (what it gives under it, or beside it, once it's turned over, fading
  // in)
  if (card.away <= 0 && card.words > 0) {
    const std::string gives = "+1 " + std::string(GameWords::of(card.resource));
    const float x = layout.givesBeside
                        ? layout.gives.x + Scene::Overlay::inkOf(gives, givesScale).width / 2
                        : layout.gives.x;
    caption(f, x, layout.gives.y, gives, Palette::kWords, card.words, givesScale);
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
  const ShowArea area = grownShowArea(stage, width, height);
  const bool desktop = !showsAsOnAConsole(stage);
  const ShowWords words = showWords(stage);
  const float k = designScale(area.width), dk = homePayScale(area);
  const float headingScale = words.heading * k, givesScale = words.label * k;
  const float smallest = kDieAcross * dk, perAcross = depthPerAcross(height, fieldOfView);
  const float givesHeight = Scene::Overlay::lineHeight(givesScale), givesGap = kGivesGap * k;
  const float areaFoot = area.y + area.height, grownFoot = homePayFoot(stage, width, height, area);
  // (a card as wide as fits from `top` down to `bottom`, what it gives
  // under it)
  const auto cardWidthFrom = [&](float top, float bottom) {
    return std::min(70 * k, CardFace::widthToFit(area.width, bottom - top - givesHeight - 8 * k));
  };
  // Where it is at its smallest: its sides' foot, its top, and its card's
  // top and size (`usual`) under it, in the show area
  const float foot = area.y + (kDieY + kDieAcross / 2) * dk;
  const float smallestCardTop = area.y + (kDieY + kCardBelowDie) * dk;
  const float usual = cardWidthFrom(smallestCardTop, areaFoot);
  const float smallestTop = foot - smallest / 2 - smallest / 2 * kAcrossCorners;
  // How big it would be: kHomeDieGrowth times as it looked on the board,
  // never smaller than at its smallest, nor so big it can't be near enough
  // (and drawn big enough) to stay in front of the board without passing
  // the near plane
  const float wanted =
      std::max(smallest, std::min(kHomeDieGrowth * dieOnBoard, perAcross / kLeastDepthPerAcross));
  // (its middle as high as `highest` lets its top go, grown up from its
  // smallest's foot; and its card's top under it)
  const auto middleFor = [&](float across, float highest) {
    return std::max(foot - across / 2, highest + across / 2 * kAcrossCorners);
  };
  const auto cardTopFor = [&](float across, float y) {
    return std::max(smallestCardTop, y + across / 2 + kCardGap * dk);
  };
  if (!desktop) {
    // A console's screen is the show area: its top no higher than under
    // whose home pays, and its foot no lower than leaves its card
    // kLeastCardShare of its height at the die's smallest, what it gives
    // under it
    const float highest = std::min(area.y + kDieTopAtMost * k, smallestTop);
    const float lowestFoot = areaFoot - givesHeight - 8 * k -
                             kLeastCardShare * CardFace::heightOf(usual) - kCardGap * dk;
    const float fits = 2 * (lowestFoot - highest) / (1 + kAcrossCorners);
    const float across = std::max(smallest, std::min(wanted, fits));
    const float y = middleFor(across, highest), top = y - across / 2 * kAcrossCorners;
    const float cardTop = cardTopFor(across, y);
    const float w = std::min(usual, cardWidthFrom(cardTop, areaFoot));
    const CardBox card{area.x + area.width / 2 - w / 2, cardTop, w, CardFace::heightOf(w)};
    return {.across = across,
            .y = y,
            .size = std::min(homeDieShrink(stage, width, height) * across / smallest,
                             kFarthestBackdrop / (perAcross / across + kClearOfItsSpin)),
            .titleY = std::min(area.y + kTitleDown * k, top - kTitleDown * k),
            .card = card,
            .drawnTop = top,
            .headingScale = headingScale,
            .givesScale = givesScale,
            .gives = {card.x + w / 2, card.y + card.height + givesGap + givesHeight / 2}};
  }
  // A desktop's board: its near end, turned towards you, is drawn bigger
  // and reaches higher than its middle's top (homeDieNearEnd); whose home
  // pays goes clear above that, never above the board. Its top no higher
  // than under the HUD's top rows, as a 3DS's sizes have it there, where
  // that leaves it its size; else up into their room (they're faded out
  // while it faces you, back in as it goes home), its words where they were
  const float k3ds = consoleCappedScale(width), middle = height / 2;
  const auto nearEnd = [&](float across) { return homeDieNearEnd(across, height, fieldOfView); };
  const auto drawnTop = [&](float top, float across) {
    return middle + (top - middle) * nearEnd(across);
  };
  const float headingLetters = Scene::Overlay::inkOf(kTallestLetters, headingScale).height;
  const float headingGap = kHeadingGapCaps * Scene::Overlay::inkOf("H", headingScale).height;
  const float headingRoom = headingGap + headingLetters + headingGap;
  const auto highestFor = [&](float across, bool underTheRows) {
    const float underItsWords = middle + (headingRoom - middle) / nearEnd(across);
    const float underThem = topRowsBottom(stage, width, height) + kDieTopAtMost * k3ds;
    return std::min(underTheRows ? std::max(underThem, underItsWords) : underItsWords, smallestTop);
  };
  // Its card under it, down to the grown show area's foot (homePayFoot),
  // what it gives under it, or beside it where under it would leave the
  // card less than kCardShareOfDie of the die's across: as big as fits,
  // but no bigger than at the die's smallest, nor smaller than a 3DS's
  // card; the die gives way only where even that won't fit beside it
  const float usualHeight = CardFace::heightOf(usual), leastHeight = usualHeight * k3ds / k;
  const auto roomUnder = [&](float across, bool underTheRows) {
    const float y = middleFor(across, highestFor(across, underTheRows));
    return grownFoot - cardTopFor(across, y);
  };
  const auto fitsBeside = [&](float across, bool underTheRows) {
    return roomUnder(across, underTheRows) - givesGap >= leastHeight;
  };
  // (under the HUD's top rows where it's its size there: on a short board,
  // 640 units high or less, under the move's close-up, up into their room)
  const bool underTheRows = fitsBeside(wanted, true);
  float across = wanted;
  if (!fitsBeside(wanted, underTheRows)) {
    // (the bigger it is, the higher its near end reaches and the lower its
    // foot: the biggest that still leaves its card room, found by halves)
    float fitting = smallest, tooBig = wanted;
    constexpr int kHalvings = 24;
    for (int i = 0; i < kHalvings; ++i) {
      const float tried = (fitting + tooBig) / 2;
      (fitsBeside(tried, underTheRows) ? fitting : tooBig) = tried;
    }
    across = fitting;
  }
  const float highest = highestFor(across, underTheRows), y = middleFor(across, highest);
  const float top = y - across / 2 * kAcrossCorners;
  const float cardTop = cardTopFor(across, y), room = grownFoot - cardTop;
  const float underHeight = std::min(usualHeight, room - givesGap - givesHeight - givesGap);
  const bool beside =
      underHeight < std::min(usualHeight, std::max(leastHeight, kCardShareOfDie * across));
  const float cardHeight = beside ? std::min(usualHeight, room - givesGap) : underHeight;
  const float w = std::min(usual, CardFace::widthToFit(area.width, cardHeight));
  const CardBox card{area.x + area.width / 2 - w / 2, cardTop, w, CardFace::heightOf(w)};
  const float besideGap = kBesideGapCaps * Scene::Overlay::inkOf("H", givesScale).height;
  // Whose home pays: at the show area's top, or just above the die's drawn
  // top where that's higher
  return {.across = across,
          .y = y,
          .size = std::min(homeDieShrink(stage, width, height) * across / smallest,
                           kFarthestBackdrop / (perAcross / across + kClearOfItsSpin)),
          .titleY = std::min(area.y + kTitleDown * k,
                             drawnTop(top, across) - headingGap - headingLetters / 2),
          .card = card,
          .drawnTop = drawnTop(top, across),
          .headingScale = headingScale,
          .givesScale = givesScale,
          .gives = beside ? ScreenPoint{card.x + w + besideGap, card.y + card.height / 2}
                          : ScreenPoint{card.x + w / 2,
                                        card.y + card.height + givesGap + givesHeight / 2},
          .givesBeside = beside};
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
                          BoardColours::ofPlayer(pay->player), layout.headingScale);
  }
  if (show.waitingForChoice(f.now) && !f.bannerOver)
    f.overlay.textCentred( // (where its card will be)
        f.width / 2,
        layout.card.y + kCardGap * homePayScale(grownShowArea(f.stage, f.width, f.height)),
        choiceWords(yours), Palette::kHighlight, layout.givesScale);
  // (two as it pays again: the one before flying off as the next grows)
  for (const HomePayShow::Card &card : show.cards(f.now))
    homePayCard(f, card, state, pay->player, yours, layout);
}

} // namespace CosmicHex::Handheld
