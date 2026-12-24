#include <CosmicHex/Handheld/TopViews.hpp>

#include "TopViewsDrawing.hpp"

#include <CosmicHex/Dice/DiceTray.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>

#include <ScratchPadd/Motion/Motion.hpp>
#include <ScratchPadd/Scene/LineStack.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
namespace Motion = ScratchPadd::Motion;
using namespace TopViewsDrawing;

namespace {
// A number rolling up into place: the number rolled sliding
// up into a window just its own height, past where it settles and back
// (Settle's overshoot), over 0.4 s from `seconds` 0, cut to the window
// (Overlay::clipText)
void odometer(const TopFrame &f, float x, float y, int value, float seconds, Scene::Colour colour) {
  const float k = showK(f), scale = std::round(1.5f * k);
  const float high = Scene::Overlay::inkOf("8", scale).height;
  constexpr float kSeconds = 0.4f;
  const float t = std::clamp(seconds / kSeconds, 0.0f, 1.0f);
  // (from a line below to its place: past 1, a little above it)
  const float below = (1 - Motion::along(Motion::Curve::Settle, t)) * (high + 3 * k);
  f.overlay.clipText({.top = y - high / 2 - 1 * k, .bottom = y + high / 2 + 1 * k});
  f.overlay.textCentred(x, y + below, std::to_string(value), colour, scale);
  f.overlay.clipText({});
}

// Who goes first's lines down from the top of its show area: the title, the
// names, their numbers, the order (or the rounds before), and a tie's call
std::array<Scene::LineBox, 5> firstRollLines(const ShowArea &area, float k) {
  return Scene::stackDown(area.y + 3 * k, std::array{2 * k, k, std::round(1.5f * k), k, k}, k);
}
} // namespace

#if defined(COSMIC_HEX_DESKTOP)
float firstRollBandBottom(float width, float height) {
  const ShowArea area = grownShowArea(StageLayout::Desktop, width, height);
  const float k = designScale(area.width);
  return firstRollLines(area, k).back().bottom + k;
}
#endif

void drawFirstRoll(const TopFrame &f, const FirstRoll &roll, const FirstRollShow &show,
                   const Scene::Transform *table) {
  if (roll.rounds.empty())
    return;
  // (in the grown show area: on a desktop's wide board its words, and the
  // room between the names, as much bigger as its other shows')
  const ShowArea area = grownShowArea(f.stage, f.width, f.height);
  const float k = designScale(area.width);
  Scene::Overlay &overlay = f.overlay;
  // Fading in over the board: the backdrop darkening, the words coming in
  // and settling down into place
  const float in = show.appeared(f.now);
  const float drop = -12 * k * (1 - Motion::along(Motion::Curve::Settle, in));
  // A dark backdrop behind the glass (in 3D: the overlay's shapes would
  // cover the dice), in front of the board; on the table, the board stays
  // to be seen, the words over a band (drawn with them, below)
  if (!table)
    f.renderer.draw(f.pictures.pictureSquare,
                    onScreenAt(f.camera, f.width, f.height, 0, 0, f.width, f.height, 7.5f),
                    {.shading = Scene::Material::Shading::Unlit,
                     .colour = {10, 15, 26},
                     .alpha = static_cast<std::uint8_t>(std::lround(31 * in))});
  // The glass (or the table), and where a point on its floor shows on the
  // screen
  const Scene::Transform glass =
      table ? *table
            : glassFrame(f.camera, f.width / f.height, static_cast<float>(Dice::DiceTray::kWidth),
                         static_cast<float>(Dice::DiceTray::kDepth));
  const auto onFloor = [&](double x, double z) {
    return onScreen(f.camera, f.width, f.height,
                    glass.apply({static_cast<float>(x), 0, static_cast<float>(z)}));
  };
  const int players = static_cast<int>(roll.rounds.front().size());
  const Dice::DiceInTurn *dice = show.dice();
  // Once all have landed: the players moving into their order, the dice
  // and the lanes fading as the first to move goes
  const float sorted = show.sorted(f.now);
  const auto rankOf = [&](int p) { return (p - roll.first + players) % players; };
  // The dice of this round, each in its player's colour, in its own lane
  // (and the last round's warping out of theirs as a tie's begins, `going`
  // seconds in: squashing, then up as a beam of light in their colour)
  const auto drawDice = [&](const Dice::DiceInTurn &these, std::optional<float> going) {
    const auto toFloat = [](cyclone::real r) { return static_cast<float>(static_cast<double>(r)); };
    const float smaller = static_cast<float>(these.dieSize() / Dice::DiceTray::kDieSize);
    const float halfDie = static_cast<float>(these.dieSize() / 2) *
                          static_cast<float>(glass.applyToDirection({1, 0, 0}).length());
    for (int p = 0; p < players; ++p) {
      if (!these.thrown(p))
        continue;
      const cyclone::Vector3 at = these.position(p);
      const cyclone::Quaternion turn = these.orientation(p);
      const Scene::Vector3 position{toFloat(at.x), toFloat(at.y), toFloat(at.z)};
      const Scene::Transform resting =
          dieOnGlass(glass, position,
                     {toFloat(turn.r), toFloat(turn.i), toFloat(turn.j), toFloat(turn.k)}, 0) *
          Scene::Transform::scaling({smaller, smaller, smaller});
      const Scene::Material solid{.shading = Scene::Material::Shading::Lit,
                                  .colour = Palette::player(p),
                                  .alpha = static_cast<std::uint8_t>(31 * (1 - sorted)),
                                  .outline = table != nullptr && sorted <= 0};
      if (!going) {
        f.renderer.draw(f.pictures.die, resting, solid);
        continue;
      }
      const Scene::Vector3 middle = glass.apply(position);
      const LeavingDie die = warpingOut(f.camera, resting, middle, halfDie, *going);
      // (its beam up the screen, lit as it springs and left a moment after:
      // in the overlay, two triangles)
      const auto foot = onScreen(f.camera, f.width, f.height, middle);
      const auto top =
          onScreen(f.camera, f.width, f.height, middle + viewAxes(f.camera).up * (2 * halfDie));
      if (const float beam = warpBeamShown(*going); beam > 0 && foot && top) {
        const float tall = std::abs((*foot)[1] - (*top)[1]);
        Scene::Colour light = kWarpLight;
        light.a = static_cast<std::uint8_t>(std::lround(150 * beam));
        overlay.line((*foot)[0], (*foot)[1], (*foot)[0], (*foot)[1] - (WarpOut::kRise + 2) * tall,
                     light, std::max(1.0f, 0.3f * tall));
      }
      if (die.shown <= 0)
        continue;
      f.renderer.draw(f.pictures.die, die.where,
                      die.light > 0 ? Scene::Material{.shading = Scene::Material::Shading::Unlit,
                                                      .colour = Palette::player(p),
                                                      .alpha = static_cast<std::uint8_t>(
                                                          std::lround(31 * die.shown))}
                                    : solid);
    }
  };
  if (const Dice::DiceInTurn *leaving = show.leaving(); leaving && f.pictures.die)
    drawDice(*leaving, show.goingFor(f.now));
  if (dice && f.pictures.die) {
    drawDice(*dice, std::nullopt);
    // The walls between the lanes: faint lines down the glass
    for (int p = 1; p < players && sorted < 0.5f; ++p) {
      const double x = dice->laneMiddle(p) - dice->laneWidth() / 2;
      const auto top = onFloor(x, -Dice::DiceTray::kDepth / 2),
                 bottom = onFloor(x, Dice::DiceTray::kDepth / 2);
      if (top && bottom)
        overlay.line((*top)[0], std::max((*top)[1], 50 * k), (*bottom)[0], (*bottom)[1],
                     {60, 72, 98}, 1);
    }
  }
  // Its lines down from the top: the title, the names, their numbers, the
  // order (or the rounds before), and a tie's call
  const float numberScale = std::round(1.5f * k);
  const auto [titleLine, namesLine, numbersLine, orderLine, tiedLine] = firstRollLines(area, k);
  // (on the table: a band behind the words, the board under it still seen)
  const auto band = [&](float top, float bottom, float shown) {
    overlay.rectangle(area.x, top, area.width, bottom - top,
                      Palette::faded(Palette::withAlpha(Palette::kBand, kBandAlpha), shown));
  };
  if (table)
    band(area.y, tiedLine.bottom + k, in);
  // (between devices the roll orders everyone, and says so)
  overlay.textCentred(f.width / 2, titleLine.middle() + drop,
                      roll.ordersEveryone ? "THE ORDER OF PLAY" : "WHO GOES FIRST",
                      fadedIn(Palette::kWords, in, Palette::kBand), 2 * k);
  // Each player's name over their lane, and under it their number rolling
  // into place as their die lands (an odometer); the numbers of rounds
  // before (the ties') small under it
  // (a lane's place across the screen; on the table, as far apart as names
  // need, whatever the board's size)
  const auto laneX = [&](int lane) {
    if (dice && !table)
      if (const auto top = onFloor(dice->laneMiddle(lane), -Dice::DiceTray::kDepth / 2))
        return (*top)[0];
    return f.width / 2 + (static_cast<float>(lane) - static_cast<float>(players - 1) / 2) * 58 * k;
  };
  constexpr std::array<std::string_view, 4> kOrdinals{"1st", "2nd", "3rd", "4th"};
  // (between devices every roll counts, placing everyone: none is dimmed)
  const Scene::Colour lower = roll.ordersEveryone ? Palette::kWords : Palette::kDimWords;
  for (int p = 0; p < players; ++p) {
    // From its lane to its place in the order, whimsically: a little wind-up back the other way, a
    // hop up over the others, past its place and back (Anticipate, then Settle); each after the one
    // before
    const float t = show.sorted(f.now, rankOf(p));
    const float swung = t < 0.5f ? 0.5f * Motion::along(Motion::Curve::Anticipate, 2 * t)
                                 : 0.5f + 0.5f * Motion::along(Motion::Curve::Settle, 2 * t - 1);
    const float x = laneX(p) + (laneX(rankOf(p)) - laneX(p)) * swung;
    // (staying put, a smaller hop in place: the order is always shown, even
    // when the first lane's player goes first and nobody moves)
    const float hop = (rankOf(p) == p ? -8 : -14) * k * std::sin(kPi * t);
    if (const float in = show.sortedWords(f.now, rankOf(p));
        in > 0 && rankOf(p) < static_cast<int>(kOrdinals.size()))
      overlay.textCentred(
          x, orderLine.middle(), kOrdinals[static_cast<std::size_t>(rankOf(p))],
          fadedIn(rankOf(p) == 0 ? Palette::kHighlight : Palette::kDimWords, in, Palette::kBand),
          k);
    const auto round = static_cast<std::size_t>(show.round());
    const bool winner = show.allLanded() && p == roll.first;
    // (sorted: those who sat out the last round's ties show their last throw)
    if (sorted > 0 && show.shown(round, p) == 0)
      for (std::size_t r = round; r-- > 0;)
        if (const int n = show.shown(r, p)) {
          overlay.textCentred(x, numbersLine.middle() + hop, std::to_string(n),
                              winner ? Palette::kHighlight : lower, numberScale);
          break;
        }
    // (on one console, once the first is known, the others' numbers
    // dimmed: they decide nothing, so a tie among them is left as it is)
    if (const int n = show.shown(round, p))
      odometer(f, x, numbersLine.middle() + hop, n,
               static_cast<float>(f.now - show.shownAt(round, p)),
               winner             ? Palette::kHighlight
               : show.allLanded() ? lower
                                  : Palette::kWords);
    std::string before;
    for (std::size_t r = 0; r < round && r < roll.rounds.size(); ++r)
      if (const int n = show.shown(r, p))
        before += (before.empty() ? "" : " ") + std::to_string(n);
    if (!before.empty() && sorted <= 0)
      overlay.textCentred(x, orderLine.middle(), before, Palette::kDimWords, k);
    overlay.textCentred(x, namesLine.middle() + hop + drop, f.names.shortOf(p),
                        fadedIn(Palette::player(p), in, Palette::kBand), k);
  }
  if (show.round() > 0 && !show.allLanded())
    overlay.textCentred(f.width / 2, tiedLine.middle(), "tied: they throw again",
                        Palette::kHighlight, k);
  // Once all have landed: only the highest roll counts, the rest taking
  // their turns round the table from the first (said, so a tie below the
  // first isn't taken for a bug), then the order, by name
  if (!show.allLanded())
    return;
  overlay.textCentred(f.width / 2, tiedLine.middle(),
                      roll.ordersEveryone ? "the roll orders everyone"
                                          : "the rest follow round the table",
                      fadedIn(Palette::kSoftWords, sorted, Palette::kBand), k);
  std::string homes = "Homes: ", ships = "Ships: ";
  for (int i = 0; i < players; ++i) {
    homes += (i ? ", " : "") + f.names[(roll.first + i) % players];
    ships += (i ? ", " : "") + f.names[(roll.first + players - 1 - i) % players];
  }
  // (up from the show area's bottom edge; on the table, over a band of
  // their own, the two fading in as the dice there fade)
  const auto [firstLine, homesLine, shipsLine] =
      Scene::stackUp(area.y + area.height - 3 * k, std::array{1.5f * k, k, k}, k);
  const float told = table ? sorted : 1;
  if (table)
    band(firstLine.top - k, area.y + area.height, told);
  overlay.textCentred(f.width / 2, firstLine.middle(), f.names[roll.first] + " goes first",
                      fadedIn(Palette::player(roll.first), told, Palette::kBand), 1.5f * k);
  overlay.textCentred(f.width / 2, homesLine.middle(), homes,
                      fadedIn(Palette::kWords, told, Palette::kBand), k);
  // (the longest line: a long name of yours could take it off the screen)
  const std::string shipsWords = ships + " (back again)";
  overlay.textCentred(f.width / 2, shipsLine.middle(), shipsWords,
                      fadedIn(Palette::kSoftWords, told, Palette::kBand),
                      scaleToFit(shipsWords, area.width - 4 * k, k, 0.75f * k));
}

} // namespace CosmicHex::Handheld
