#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Dice/DiceTray.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>

#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>
#include <vector>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
namespace Motion = ScratchPadd::Motion;
using namespace TopViewsDrawing;

namespace {
// How big the roll's hexagon is (points from its middle to a corner), its
// total's and its pair's scales, and the gap between them
struct RollSizes {
  float radius, total, pair, gap;
};
// (small enough for the words to sit well inside; bigger on the 3DS's wider
// screen)
constexpr RollSizes kDsRoll{42, 3, 1, 6}, kThreeDsRoll{50, 4, 1.5f, 6};
// A die warping up as a streak of light: paler than the beam (the light's
// brightest)
constexpr Scene::Colour kWarpStreak{214, 255, 250};

// The roll on its hexagon at the pixel `middle`, once the dice have settled,
// as big as `sizes` says (always inlined into the consoles' drawRoll)
[[gnu::always_inline]] inline void rollWords(const TopFrame &f, const RollDice &dice,
                                             std::array<float, 2> middle, RollSizes sizes) {
  const auto [first, second] = dice.rolled();
  char total[8], pair[16];
  std::snprintf(total, sizeof total, "%d", first + second);
  std::snprintf(pair, sizeof pair, "%d + %d", first, second);
  Scene::Overlay &overlay = f.overlay;
  const float big = sizes.total, small = sizes.pair, radius = sizes.radius;
  const float x = middle[0], y = middle[1];
  // Popping in as the dice settle (as the home's card does):
  // the hexagon growing a little past its size and settling; then, once
  // it has, its words fading in (never on something still moving); and
  // swelling again as the dice warp up into it (RollExit's pop)
  const float swell =
      dice.stage() == RollDice::Stage::Leaving ? badgeSwell(dice.leftSeconds()) : 1.0f;
  const float popped =
      swell * Motion::along(Motion::Curve::Settle,
                            std::min(1.0f, dice.shownSeconds() / RollDice::kSecondsPop));
  // Both solid: a see-through hexagon's triangles blend twice along the
  // edges they share, showing dark lines
  constexpr Scene::Colour kInside{12, 18, 30, 255};
  overlay.hexagon(x, y, (radius + 3) * popped, Palette::kHighlight); // (an amber edge)
  overlay.hexagon(x, y, radius * popped, kInside);
  const float words =
      dice.stage() == RollDice::Stage::Showing
          ? std::clamp((dice.shownSeconds() - RollDice::kSecondsPop) / kSecondsWordsIn, 0.0f, 1.0f)
          : 1.0f;
  if (words <= 0)
    return;
  const auto faded = [&](Scene::Colour c) { return fadedIn(c, words, kInside); };
  // The total over the two dice, the two lines together centred on the
  // hexagon by their letters' own pixels (Overlay::textCentred)
  const auto totalInk = Scene::Overlay::inkOf(total, big),
             pairInk = Scene::Overlay::inkOf(pair, small);
  const float height = totalInk.height + sizes.gap + pairInk.height;
  overlay.textCentred(x, y - height / 2 + totalInk.height / 2, total, faded(Palette::kHighlight),
                      big);
  overlay.textCentred(x, y + height / 2 - pairInk.height / 2, pair, faded(Palette::kWords), small);
}
} // namespace

std::array<DieShadow, 2> drawRollDice(const TopFrame &f, const RollDice &dice,
                                      const Scene::Transform &floor, BadgeSpot badge,
                                      bool outlined) {
  std::array<DieShadow, 2> shadows{};
  if (dice.idle() || !f.pictures.die)
    return shadows;
  const Dice::DiceTray &tray = dice.tray();
  const auto toFloat = [](cyclone::real r) { return static_cast<float>(static_cast<double>(r)); };
  constexpr auto kHalfDie = static_cast<float>(Dice::DiceTray::kDieSize / 2);
  std::array<Scene::Vector3, 2> resting;
  std::array<Scene::Transform, 2> poses;
  for (std::size_t d = 0; d < 2; ++d) {
    const cyclone::Vector3 at = tray.position(static_cast<int>(d));
    const cyclone::Quaternion turn = tray.orientation(static_cast<int>(d));
    resting[d] = {toFloat(at.x), toFloat(at.y), toFloat(at.z)};
    poses[d] = dieOnGlass(floor, resting[d],
                          {toFloat(turn.r), toFloat(turn.i), toFloat(turn.j), toFloat(turn.k)}, 0);
  }
  const Scene::Material solid{.shading = Scene::Material::Shading::Lit, .outline = outlined};
  const Scene::Vector3 floorUp = floor.applyToDirection({0, kHalfDie, 0});
  if (dice.stage() != RollDice::Stage::Leaving) {
    for (std::size_t d = 0; d < 2; ++d) {
      f.renderer.draw(f.pictures.die, poses[d], solid);
      shadows[d] = {.foot = poses[d].position() - floorUp, .size = 1};
    }
    return shadows;
  }
  // Leaving: pulled under the badge by its beam, then up into it as light
  const float seconds = dice.leftSeconds();
  const RollExitPlaces places = rollExitPlaces(f.camera, f.width, f.height, floor, resting,
                                               kHalfDie, badge, dice.obstacles());
  for (std::size_t d = 0; d < 2; ++d) {
    const LeavingDie die = rollDieLeaving(f.camera, places, static_cast<int>(d), poses[d], seconds);
    if (die.shown <= 0)
      continue;
    // (a streak of light: unlit, pale, see-through as it goes)
    f.renderer.draw(f.pictures.die, die.where,
                    die.light > 0 ? Scene::Material{.shading = Scene::Material::Shading::Unlit,
                                                    .colour = kWarpStreak,
                                                    .alpha = static_cast<std::uint8_t>(std::lround(
                                                        31 * std::clamp(die.shown, 0.0f, 1.0f)))}
                                  : solid);
    shadows[d] = {.foot = die.foot, .size = die.shadow};
  }
  drawTractorBeam(f.overlay, places.beam, seconds, f.width < 300 ? kDsBeam : kBeam);
  return shadows;
}

// The dice on the glass, in front of the board; once they've settled, the
// roll in big words in the middle of the screen on a hexagon; then the dice
// pulled under it and warped up into it (RollExit)
void drawRoll(const TopFrame &f, const RollDice &dice) {
  if (dice.idle() || !f.pictures.die)
    return;
  const Scene::Transform glass =
      glassFrame(f.camera, f.width / f.height, static_cast<float>(Dice::DiceTray::kWidth),
                 static_cast<float>(Dice::DiceTray::kDepth));
  const RollSizes sizes = f.width >= 400 ? kThreeDsRoll : kDsRoll;
  // (the glass's middle)
  const auto middle = onScreen(f.camera, f.width, f.height, glass.apply({0, 0, 0}));
  const BadgeSpot badge{.x = middle ? (*middle)[0] : f.width / 2,
                        .y = middle ? (*middle)[1] : f.height / 2,
                        .radius = sizes.radius};
  drawRollDice(f, dice, glass, badge, false);
  // (once they've settled)
  if (dice.stage() != RollDice::Stage::Rolling && middle)
    rollWords(f, dice, *middle, sizes);
}

#if defined(COSMIC_HEX_DESKTOP)
// (a desktop's alone: its dice on the table, TableEffects)
RollBadge rollBadgeOnTable(float width, float height) {
  // (as a 3DS's in the grown show area, as big as the other shows: twice a
  // 3DS's at 1440 x 900; never smaller than half as big again as a 3DS's,
  // as it was where the area doesn't grow, the board round it being the
  // window's; as much smaller on a narrower board, as its other shows are)
  constexpr float kAtLeast = 1.5f, kThreeDsWidth = 400;
  const ShowArea area = showArea(StageLayout::Desktop, width, height),
                 grownArea = grownShowArea(StageLayout::Desktop, width, height);
  const float grown = std::max(kAtLeast * area.width, grownArea.width) / kThreeDsWidth;
  return {grownArea.x + grownArea.width / 2, grownArea.y + grownArea.height / 2,
          kThreeDsRoll.radius * grown, grown};
}

BadgeSpot badgeSpotOf(const RollBadge &badge) {
  return {.x = badge.x, .y = badge.y, .radius = badge.radius};
}

void drawRollWords(const TopFrame &f, const RollDice &dice) {
  if (dice.stage() == RollDice::Stage::Rolling || dice.idle())
    return;
  const RollBadge badge = rollBadgeOnTable(f.width, f.height);
  const float g = badge.grown;
  rollWords(f, dice, {badge.x, badge.y},
            {badge.radius, kThreeDsRoll.total * g, kThreeDsRoll.pair * g, kThreeDsRoll.gap * g});
}
#endif

namespace {
// How far a card's path bows (Motion::arc's bulge, in pixels: negative up
// the screen): up, as a card is thrown; but down over the board when both
// its ends are along the top (the bank behind the ROUND hexagon, the points
// bars: the starting hand dealt, a bot's trade), as up there it would be
// lost under the HUD and off the screen's edge
float cardPathBow(float fromY, float toY, float k) {
  constexpr float kAlongTheTop = 48; // (a DS's pixels: the HUD's top rows)
  const bool alongTheTop = std::max(fromY, toY) < kAlongTheTop * k;
  return alongTheTop ? 56 * k : -28 * k;
}
} // namespace

void drawRollPay(const TopFrame &f, const RollPayShow &show, const State &state, int you) {
  const float k = f.k();
  const TopPictures &p = f.pictures;
  // Each paying planet lit: a tall see-through column round its tile in its
  // resource's colour, in as its first card pops out, out as its last lands
  std::vector<std::pair<int, float>> lit; // (planet, how strongly)
  for (std::size_t i = 0; i < show.cards().size(); ++i)
    if (const auto m = show.at(i, f.now); m && show.cards()[i].planet >= 0) {
      const float strength = m->pop * (1 - m->fly * m->fly);
      const int planet = show.cards()[i].planet;
      const auto it = std::ranges::find(lit, planet, &std::pair<int, float>::first);
      if (it == lit.end())
        lit.emplace_back(planet, strength);
      else
        it->second = std::max(it->second, strength);
    }
  if (p.column)
    for (const auto &[planet, strength] : lit) {
      const Planet &tile = state.planets[static_cast<std::size_t>(planet)];
      f.renderer.draw(p.column, BoardPieces::onHex(tile.hex),
                      {.shading = Scene::Material::Shading::Unlit,
                       .colour = BoardColours::ofKind(tile.kind),
                       .alpha = static_cast<std::uint8_t>(14 * strength)});
    }
  for (std::size_t i = 0; i < show.cards().size(); ++i) {
    const auto m = show.at(i, f.now);
    if (!m)
      continue;
    const RollPayShow::Card &card = show.cards()[i];
    const CardPlaces::Point from = CardPlaces::flightStart(f, state, card, you);
    const CardPlaces::Point to = CardPlaces::at(f, state, card.player, you);
    const float x = Motion::arc(from.x, to.x, 0.0f, m->fly);
    const float y = Motion::arc(from.y, to.y, cardPathBow(from.y, to.y, k), m->fly);
    // Popping out (of a planet, a home), then shrinking as it goes into a
    // bot's row of the points bars, small enough to read as landing in it
    // (yours stays its size, off to your hand; to the bank: shrinking away
    // into the ROUND hexagon)
    const bool yours = card.player == you;
    const float landing = card.player == RollPayShow::kBank ? 1 - m->fly
                          : yours                           ? 1
                                                            : 1 - 0.75f * m->fly;
    const float size = 20 * k * m->pop * landing;
    if (size < 1)
      continue;
    // (a card stolen between two others, or dealt to another: face down, as
    // at a table; its back the whole card, on the backs' own square)
    const bool hidden = card.secret && card.player != you && card.from != you;
    // (one coming to you, or a roll's pay to anyone: in face down, turned
    // over on its way, as every card revealed to you is)
    const bool turns = RollPayShow::turnsOver(card, you);
    // (each card a step nearer than the last: crossing paths, one stays
    // whole in front of the other, its layers never mixed with another's)
    const float tall = CardFace::heightOf(size);
    const float distance = kPictureDistance - CardFace::kCardStep * static_cast<float>(i % 8);
    if (hidden)
      picture(f, p.backSquare, p.backs[static_cast<std::size_t>(Art::kResourceBack)], x - size / 2,
              y - tall / 2, size, tall, distance);
    else
      turningCard(f, static_cast<Art::Card>(card.resource), Art::kResourceBack, x - size / 2,
                  y - tall / 2, size, turns ? m->turned : 1, {.title = 0, .distance = distance});
  }
}

} // namespace CosmicHex::Handheld
