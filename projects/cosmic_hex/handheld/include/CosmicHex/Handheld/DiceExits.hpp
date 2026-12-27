// DiceExits.hpp - how the dice leave (the user's, after a workshop of
// options): a roll's two pulled under its badge by a faint tractor beam and
// warped up into it (RollExit), and who goes first's last round warping out
// as thin beams of light (WarpOut). Their beats and each die's shape at a
// moment are plain maths; where a die goes is worked out on the screen's
// plane (its squash, its stretch and its lean are the screen's), so the same
// exit plays on the glass in front of a console's board and on a desktop's
// table, which lie at different angles to the camera.
//
//   const RollExitPlaces places = rollExitPlaces(camera, width, height, floor, resting, badge);
//   for (int d = 0; d < 2; ++d) {
//     const LeavingDie die = rollDieLeaving(camera, places, d, restingPose[d], seconds);
//     renderer.draw(dieMesh, die.where, ...);   // (die.light: a streak of light)
//   }
//   drawTractorBeam(overlay, places.beam, seconds); // (then the badge: badgeSwell)
#pragma once

#include <CosmicHex/Dice/TrayObstacles.hpp>

#include <ScratchPadd/Scene/Overlay.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace CosmicHex::Handheld {

// The colour of the dice's light (the beam, the streaks): a pale cyan, for
// the game's space theme (the user's: B's sci-fi charm)
inline constexpr ScratchPadd::Scene::Colour kWarpLight{159, 243, 235};

// A die's shape at a moment of an exit, on the screen's plane
struct DieShape {
  float along = 0;          // how far from where it rested to where it's pulled (0 to 1;
                            // below 0 in the wind-up)
  float lift = 0;           // how far it's lifted off the floor as it's dragged (its heights)
  float rise = 0;           // how far up into the badge, or up the screen (0 to 1)
  float tall = 1, wide = 1; // its height and width on the screen, times its own
  float lean = 0;           // radians, turned on the screen toward where it's going
  float light = 0;          // 0 the die, 1 a streak of light
  float shown = 1;          // how solid (0 gone)
};

// ------------------------------------------------------------ A roll's dice

// Four beats on the game's clock (so Animations Quick halves them and Off
// skips them), 0.4 s in all, once the faces have been read on the dice
// (Lasseter, "Principles of Traditional Animation Applied to 3D Computer
// Animation", SIGGRAPH '87):
//   Pull    the badge comes, empty, and the beam reaches down from it as the
//           dice lean back (the wind-up: p. 38, anticipation), then drags
//           them, leaning into it and lifted a little along an arc (p. 41),
//           to just under the badge, side by side
//   Crouch  they squash, about to spring (anticipation again)
//   Warp    up into the badge, stretching thin into streaks of light
//   Pop     the roll's number is there, and the badge swells past its size
//           and back (p. 39, follow-through)
// Short beats (p. 37, timing: a quick move reads as light and snappy)
struct RollExit {
  enum class Phase : std::uint8_t { Pull, Crouch, Warp, Pop, Done };
  static constexpr float kSecondsPull = 0.15f, kSecondsCrouch = 0.05f, kSecondsWarp = 0.1f,
                         kSecondsPop = 0.1f;
  static constexpr float kSeconds = kSecondsPull + kSecondsCrouch + kSecondsWarp + kSecondsPop;
  // ...when the dice are in the badge, and the number shows (RollDice's
  // Showing, whose start the pop is)
  static constexpr float kSecondsToBadge = kSecondsPull + kSecondsCrouch + kSecondsWarp;
  // (the pull's first part: the beam reaching down, the dice winding up)
  static constexpr float kReachShare = 1.0f / 3;
  // When its sound starts (SoundMoment::DiceWarp): as they crouch, so it
  // swells as they spring up and gives way to the result's, with the pop
  static constexpr float kSoundAt = kSecondsPull;

  struct Beat {
    Phase phase;
    float t; // how far through it (0 to 1)
  };
  static Beat at(float seconds);
};

// Each die's shape, `seconds` into the exit
DieShape rollExitShape(float seconds);
// The tractor beam: how far down it's reached (0 to 1) and how solid (0 to
// 1), `seconds` into the exit
float beamReach(float seconds);
float beamShown(float seconds);
// The badge's size, times its own: coming with the beam as it reaches down
// (from 0), and past it in the pop
float badgeSwell(float seconds);

// A badge on the screen (pixels): its middle and its radius
struct BadgeSpot {
  float x, y, radius;
};

// The tractor beam on the screen: a faint cone from the badge down to the
// floor round the dice where they're pulled (pixels)
struct TractorBeam {
  float x = 0, top = 0, topHalf = 0; // its narrow end, at the badge
  float bottom = 0, bottomHalf = 0;  // its wide end
};

// Where a roll's dice go as they leave, worked out from where they rest
struct RollExitPlaces {
  std::array<ScratchPadd::Scene::Vector3, 2> from;  // their middles at rest (world)
  std::array<ScratchPadd::Scene::Vector3, 2> under; // ...pulled under the badge
  std::array<ScratchPadd::Scene::Vector3, 2> into;  // ...in the badge's middle
  std::array<float, 2> toward{};                    // which way each goes across the screen
  ScratchPadd::Scene::Vector3 floorUp;              // the floor's normal (world)
  float halfDie = 0;                                // half a die's size (world)
  float over = 0; // how high they're carried, over the pieces in their way (world; 0: none is)
  TractorBeam beam;
};
// ...the dice resting with their middles at `resting` (in the floor's
// units: DiceTray's) on `floor` (a desktop's table, trayOnTable's; a
// console's glass, glassFrame's), `halfDie` (the floor's units) above it,
// seen from `camera` on a screen `width` x `height`, the badge at `badge`.
// Pulled to just under the badge, the one further left on the screen to the
// left, so they never cross; and where a piece `standing` on the floor (a
// desktop's: RollDice::obstacles) is in either's way, there or up into the
// badge, both carried over it: lifted straight up as the beam reaches them,
// and held that high to the end, under the badge still as it's seen
RollExitPlaces rollExitPlaces(const ScratchPadd::Scene::Camera &camera, float width, float height,
                              const ScratchPadd::Scene::Transform &floor,
                              const std::array<ScratchPadd::Scene::Vector3, 2> &resting,
                              float halfDie, BadgeSpot badge,
                              std::span<const Dice::Obstacle> standing = {});

// A die as it leaves: where it's drawn, how much a streak of light it is
// and how solid, and its shadow's foot on the floor and its size (times its
// own: a desktop's table's)
struct LeavingDie {
  ScratchPadd::Scene::Transform where;
  float light = 0, shown = 1;
  ScratchPadd::Scene::Vector3 foot;
  float shadow = 1;
};
// Die `d` (`restingPose`: as drawn at rest, dieOnGlass's) `seconds` into
// the exit
LeavingDie rollDieLeaving(const ScratchPadd::Scene::Camera &camera, const RollExitPlaces &places,
                          int d, const ScratchPadd::Scene::Transform &restingPose, float seconds);

// How the beam's drawn: in how many bands, each fainter toward the floor
// (two triangles a band: as cheap on a DS), and how solid the first, where
// it leaves the badge, at its most (0 to 255). Brighter on a desktop and a
// 3DS, where it was hard to see over the dark board (its most solid band is
// mostly behind the badge); see-through still, not a searchlight
struct BeamLook {
  int bands;
  float alpha;
};
inline constexpr BeamLook kBeam{.bands = 3, .alpha = 160}, kDsBeam{.bands = 2, .alpha = 96};

// The beam drawn into `overlay` `seconds` into the exit (before the badge,
// so under it)
void drawTractorBeam(ScratchPadd::Scene::Overlay &overlay, const TractorBeam &beam, float seconds,
                     BeamLook look = kBeam);

// ------------------------------------------------- Who goes first's dice

// The last round's dice going as a tie's begins: each squashes, then
// stretches up into a thin beam of light and is gone (p. 38: the squash
// first), the beam left a moment after (p. 39: follow-through); on the
// shows' clock, about as long as the shrink they replace (0.2 s)
struct WarpOut {
  static constexpr float kSecondsCrouch = 0.05f, kSecondsWarp = 0.15f, kSecondsAfter = 0.05f;
  static constexpr float kSeconds = kSecondsCrouch + kSecondsWarp + kSecondsAfter;
  // (how far up the screen it goes, in its own heights)
  static constexpr float kRise = 3;
};
DieShape warpOutShape(float seconds);
// The beam over a die warping out: how solid (0 to 1)
float warpBeamShown(float seconds);
// Its shadow's size, times its own (going with it)
float warpOutShadow(float seconds);

// A die warping out: `restingPose` as drawn at rest, its middle `middle`,
// half its size `halfDie` (world), `seconds` into the exit
LeavingDie warpingOut(const ScratchPadd::Scene::Camera &camera,
                      const ScratchPadd::Scene::Transform &restingPose,
                      const ScratchPadd::Scene::Vector3 &middle, float halfDie, float seconds);

// ------------------------------------------------------------ Shared

// The pose `restingPose` (a die's, its middle `middle`, half its size
// `halfDie`) reshaped about its foot on the screen (half its size down
// `axis`, a unit vector on the screen's plane): `tall` along `axis`, `wide`
// across it, turned `lean` radians on the screen (clockwise as seen), its
// foot moved to `foot`
ScratchPadd::Scene::Transform reshapedOnScreen(const ScratchPadd::Scene::Camera &camera,
                                               const ScratchPadd::Scene::Transform &restingPose,
                                               const ScratchPadd::Scene::Vector3 &middle,
                                               float halfDie,
                                               const ScratchPadd::Scene::Vector3 &axis, float tall,
                                               float wide, float lean,
                                               const ScratchPadd::Scene::Vector3 &foot);

// The world point at the pixel (x, y) of a `width` x `height` screen seen
// from `camera`, `ahead` along its view from its eye
ScratchPadd::Scene::Vector3 atPixel(const ScratchPadd::Scene::Camera &camera, float width,
                                    float height, float x, float y, float ahead);
// ...or where the ray through that pixel meets the plane through `point`
// facing `normal` (none if it points away from it or along it)
std::optional<ScratchPadd::Scene::Vector3>
onPlaneAtPixel(const ScratchPadd::Scene::Camera &camera, float width, float height, float x,
               float y, const ScratchPadd::Scene::Vector3 &point,
               const ScratchPadd::Scene::Vector3 &normal);

} // namespace CosmicHex::Handheld
