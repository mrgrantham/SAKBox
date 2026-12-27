// DiceExits.cpp - how the dice leave (DiceExits.hpp)
#include <CosmicHex/Handheld/DiceExits.hpp>

#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>

#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>
#include <cmath>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
namespace Motion = ScratchPadd::Motion;

namespace {
// The shapes' sizes: how far back the wind-up goes (of the way), how far a
// die leans (radians) and is lifted off the floor (its heights) as it's
// dragged; the crouch's squash and spread; the streak's height and width
constexpr float kWindBack = 0.12f, kLean = 0.15f, kLift = 0.35f;
constexpr float kSquash = 0.3f, kSpread = 0.25f;
constexpr float kStretch = 3, kThin = 0.12f;
// How far past its size the badge swells in its pop (it dips a little
// under on the way back: a damped spring's)
constexpr float kSwell = 0.35f;

float lerp(float a, float b, float t) { return a + (b - a) * t; }
Scene::Vector3 lerp(const Scene::Vector3 &a, const Scene::Vector3 &b, float t) {
  return a + (b - a) * t;
}

// The crouch: squashed down and spread, eased out (fast in, held)
DieShape crouched(float t) {
  const float e = Motion::along(Motion::Curve::EaseOut, t);
  return {.along = 1, .tall = 1 - kSquash * e, .wide = 1 + kSpread * e};
}

// The warp from the crouch: rising (speeding up, sucked away), stretching
// thin as a streak of light, fading as it goes
DieShape warped(float t, float stretch, float thin) {
  const float e = Motion::along(Motion::Curve::EaseOut, t);
  return {.along = 1,
          .rise = Motion::along(Motion::Curve::EaseIn, t),
          .tall = lerp(1 - kSquash, stretch, e),
          .wide = lerp(1 + kSpread, thin, e),
          .light = 1,
          .shown = 1 - t * t};
}

constexpr DieShape kGone{.along = 1, .rise = 1, .light = 1, .shown = 0};

#if !defined(COSMIC_HEX_CONSOLE)
// How far over a piece's top they're carried (the floor's units): a die leans
// as it's dragged, and one left propped on an edge reaches lower as it
// crouches
constexpr float kClearOver = 0.4f;

// Whether a die going from `a` to `b` (its middle, the floor's units; its
// height left out) goes over `piece`: the way cut to the piece's sides, let
// out by how far the die reaches (a slab at a time)
bool passesOver(const Scene::Vector3 &a, const Scene::Vector3 &b, const Dice::Obstacle &piece,
                float reach) {
  float from = 0, to = 1;
  const auto cut = [&](float start, float end, double at, double half) {
    const auto low = static_cast<float>(at - half) - reach,
               high = static_cast<float>(at + half) + reach;
    const float way = end - start;
    if (std::abs(way) < 1e-5f) {
      if (start < low || start > high)
        to = -1; // (never beside it)
      return;
    }
    const float t0 = (low - start) / way, t1 = (high - start) / way;
    from = std::max(from, std::min(t0, t1));
    to = std::min(to, std::max(t0, t1));
  };
  cut(a.x, b.x, piece.x, piece.halfWidth);
  cut(a.z, b.z, piece.z, piece.halfDepth);
  return from <= to;
}

// The tallest of `standing` in the way of a die wound back from `from`, pulled
// to `under` and warped up to `into` (the floor's units: `under` as high as
// it's carried); 0 if none is
float tallestInTheWay(const Scene::Vector3 &from, const Scene::Vector3 &under,
                      const Scene::Vector3 &into, std::span<const Dice::Obstacle> standing,
                      float halfDie) {
  const Scene::Vector3 back = lerp(from, under, -kWindBack);
  // (a die turned any way, and squashed as it crouches)
  const float reach = 1.42f * halfDie, crouching = (1 + kSpread) * reach;
  float tallest = 0;
  for (const Dice::Obstacle &piece : standing) {
    const auto top = static_cast<float>(piece.height);
    if (top <= tallest)
      continue;
    // (up into the badge: only as far as it's still lower than the piece)
    const float climb = std::max(into.y - under.y, 1e-3f);
    const float low = std::clamp((top + kClearOver + halfDie - under.y) / climb, 0.0f, 1.0f);
    if (passesOver(back, under, piece, reach) ||
        passesOver(under, lerp(under, into, low), piece, crouching))
      tallest = top;
  }
  return tallest;
}
#endif
} // namespace

// ------------------------------------------------------------ A roll's dice

RollExit::Beat RollExit::at(float seconds) {
  const float s = std::max(seconds, 0.0f);
  if (s < kSecondsPull)
    return {Phase::Pull, s / kSecondsPull};
  if (s < kSecondsPull + kSecondsCrouch)
    return {Phase::Crouch, (s - kSecondsPull) / kSecondsCrouch};
  if (s < kSecondsPull + kSecondsCrouch + kSecondsWarp)
    return {Phase::Warp, (s - kSecondsPull - kSecondsCrouch) / kSecondsWarp};
  if (s < kSeconds)
    return {Phase::Pop, (s - kSecondsPull - kSecondsCrouch - kSecondsWarp) / kSecondsPop};
  return {Phase::Done, 1};
}

DieShape rollExitShape(float seconds) {
  const auto [phase, t] = RollExit::at(seconds);
  switch (phase) {
  case RollExit::Phase::Pull: {
    if (t < RollExit::kReachShare) {
      // (the wind-up, as the beam reaches down: back a little, leaning
      // away, and upright again as the drag takes it)
      const float u = t / RollExit::kReachShare;
      return {.along = -kWindBack * std::sin(kPi / 2 * u), .lean = -kLean * std::sin(kPi * u)};
    }
    // (dragged: slow, fast, slow, leaning into it and lifted along an arc)
    const float u = (t - RollExit::kReachShare) / (1 - RollExit::kReachShare);
    const float e = Motion::along(Motion::Curve::EaseInOut, u);
    return {.along = lerp(-kWindBack, 1, e),
            .lift = kLift * std::sin(kPi * e),
            .lean = kLean * std::sin(kPi * u)};
  }
  case RollExit::Phase::Crouch:
    return crouched(t);
  case RollExit::Phase::Warp:
    return warped(t, kStretch, kThin);
  case RollExit::Phase::Pop:
  case RollExit::Phase::Done:
    break;
  }
  return kGone;
}

float beamReach(float seconds) {
  const auto [phase, t] = RollExit::at(seconds);
  if (phase != RollExit::Phase::Pull || t >= RollExit::kReachShare)
    return 1;
  return Motion::along(Motion::Curve::EaseOut, t / RollExit::kReachShare);
}

float beamShown(float seconds) {
  const auto [phase, t] = RollExit::at(seconds);
  switch (phase) {
  case RollExit::Phase::Pull:
    return std::min(1.0f, t / RollExit::kReachShare);
  case RollExit::Phase::Crouch:
    return 1;
  case RollExit::Phase::Warp:
    return 1 - t; // (its light gone up with the dice)
  case RollExit::Phase::Pop:
  case RollExit::Phase::Done:
    break;
  }
  return 0;
}

float badgeSwell(float seconds) {
  const auto [phase, t] = RollExit::at(seconds);
  if (phase == RollExit::Phase::Pull)
    return Motion::along(Motion::Curve::Settle, t); // (there as they are)
  if (phase != RollExit::Phase::Pop)
    return 1;
  // (past its size, a little under on the way back, and settled at the end)
  return 1 + kSwell * std::sin(1.5f * kPi * t) * (1 - t);
}

RollExitPlaces rollExitPlaces(const Scene::Camera &camera, float width, float height,
                              const Scene::Transform &floor,
                              const std::array<Scene::Vector3, 2> &resting, float halfDie,
                              BadgeSpot badge,
                              [[maybe_unused]] std::span<const Dice::Obstacle> standing) {
  const ViewAxes axes = viewAxes(camera);
  RollExitPlaces places;
  places.floorUp = floor.applyToDirection({0, 1, 0}).normalised();
  places.halfDie = halfDie * static_cast<float>(floor.applyToDirection({1, 0, 0}).length());
  // Where they rest, on the screen, and how big a die shows there
  std::array<std::array<float, 2>, 2> fromOnScreen{};
  float diePixels = 0;
  for (std::size_t d = 0; d < 2; ++d) {
    places.from[d] = floor.apply(resting[d]);
    const auto middle = onScreen(camera, width, height, places.from[d]);
    const auto top =
        onScreen(camera, width, height, places.from[d] + axes.up * (2 * places.halfDie));
    fromOnScreen[d] = middle.value_or(std::array<float, 2>{badge.x, badge.y});
    if (middle && top)
      diePixels += std::abs((*middle)[1] - (*top)[1]) / 2;
  }
  if (diePixels <= 0)
    diePixels = badge.radius / 2;
  // Just under the badge, side by side, a little apart (and on the screen)
  const float underY =
      std::min(badge.y + badge.radius + 0.6f * diePixels, height - 0.6f * diePixels);
  const std::size_t left = fromOnScreen[0][0] <= fromOnScreen[1][0] ? 0 : 1;
  // (`over` the floor, world: the same place on the screen, nearer the eye)
  const auto place = [&](float over) {
    places.over = over;
    const Scene::Vector3 middles = floor.apply({0, halfDie, 0}) + places.floorUp * over;
    for (std::size_t d = 0; d < 2; ++d) {
      const float x = badge.x + (d == left ? -0.6f : 0.6f) * diePixels;
      places.under[d] = onPlaneAtPixel(camera, width, height, x, underY, middles, places.floorUp)
                            .value_or(places.from[d]);
      places.toward[d] = x < fromOnScreen[d][0] ? -1.0f : 1.0f;
      // (in the badge's middle, as far from the eye as it was under it)
      const float ahead = static_cast<float>((places.under[d] - camera.eye).dot(axes.forward));
      places.into[d] = atPixel(camera, width, height, badge.x, badge.y, ahead);
    }
  };
  place(0);
#if !defined(COSMIC_HEX_CONSOLE)
  // Over the pieces in their way, both as high as the tallest needs. Higher
  // up they're nearer the eye, so over other pieces: looked at again till
  // none's taller (each time a taller one, so no more often than there are
  // heights of piece)
  const Scene::Vector3 across = floor.applyToDirection({1, 0, 0}),
                       up = floor.applyToDirection({0, 1, 0}),
                       nearer = floor.applyToDirection({0, 0, 1});
  const float unit = static_cast<float>(across.length());
  const auto onFloor = [&](const Scene::Vector3 &at) {
    const Scene::Vector3 off = at - floor.position();
    return Scene::Vector3{static_cast<float>(off.dot(across)) / (unit * unit),
                          static_cast<float>(off.dot(up)) / (unit * unit),
                          static_cast<float>(off.dot(nearer)) / (unit * unit)};
  };
  for (float tallest = 0; !standing.empty();) {
    float taller = tallest;
    for (std::size_t d = 0; d < 2; ++d)
      taller = std::max(taller, tallestInTheWay(resting[d], onFloor(places.under[d]),
                                                onFloor(places.into[d]), standing, halfDie));
    if (taller <= tallest)
      break;
    tallest = taller;
    place((tallest + kClearOver) * unit);
  }
#endif
  places.beam = {.x = badge.x,
                 .top = badge.y + badge.radius / 2,
                 .topHalf = 0.35f * badge.radius,
                 .bottom = underY + 0.55f * diePixels,
                 .bottomHalf = 1.4f * diePixels};
  return places;
}

LeavingDie rollDieLeaving(const Scene::Camera &camera, const RollExitPlaces &places, int d,
                          const Scene::Transform &restingPose, float seconds) {
  const auto i = static_cast<std::size_t>(d & 1);
  const DieShape shape = rollExitShape(seconds);
  const auto [phase, t] = RollExit::at(seconds);
  const Scene::Vector3 up = viewAxes(camera).up;
  const float half = places.halfDie;
  // (carried over pieces: straight up as the beam reaches it, with no
  // winding up into one beside it, then along at that height)
  const bool carried = places.over > 0;
  const float raised = places.over * beamReach(seconds);
  const float along = carried ? std::max(shape.along, 0.0f) : shape.along,
              lean = carried ? std::max(shape.lean, 0.0f) : shape.lean;
  const Scene::Vector3 floorAt =
      lerp(places.from[i], places.under[i] - places.floorUp * places.over, along);
  Scene::Vector3 axis = up, foot;
  if (phase == RollExit::Phase::Warp || phase == RollExit::Phase::Pop ||
      phase == RollExit::Phase::Done) {
    // (stretched toward the badge's middle: turning to it as it springs)
    const Scene::Vector3 toBadge = (places.into[i] - places.under[i]).normalised();
    const float turned = phase == RollExit::Phase::Warp ? std::min(1.0f, 3 * t) : 1.0f;
    axis = lerp(up, toBadge, turned).normalised();
    const Scene::Vector3 middle = lerp(places.under[i], places.into[i], shape.rise);
    foot = middle - axis * (half * shape.tall);
  } else {
    foot = floorAt + places.floorUp * (2 * half * shape.lift + raised) - up * half;
  }
  LeavingDie die{.where = reshapedOnScreen(camera, restingPose, places.from[i], half, axis,
                                           shape.tall, shape.wide, lean * places.toward[i], foot),
                 .light = shape.light,
                 .shown = shape.shown};
  // (on the floor under it, smaller as it's lifted and spread as it
  // squashes; going with its light)
  die.foot = floorAt - places.floorUp * half;
  const float lifted = std::min(1.0f, (shape.lift + raised / (2 * half)) / kLift);
  die.shadow =
      shape.shown * (1 - shape.rise) * (1 - 0.4f * lifted) * (shape.light > 0 ? 1 : shape.wide);
  return die;
}

void drawTractorBeam(Scene::Overlay &overlay, const TractorBeam &beam, float seconds,
                     BeamLook look) {
  const float shown = beamShown(seconds);
  const int bands = look.bands;
  if (shown <= 0 || bands < 1)
    return;
  const float reach = beamReach(seconds);
  const float bottom = lerp(beam.top, beam.bottom, reach);
  const float bottomHalf = lerp(beam.topHalf, beam.bottomHalf, reach);
  // (a band at a time, each fainter toward the floor: a gradient in flat
  // triangles)
  for (int b = 0; b < bands; ++b) {
    const float t0 = static_cast<float>(b) / static_cast<float>(bands);
    const float t1 = static_cast<float>(b + 1) / static_cast<float>(bands);
    const float y0 = lerp(beam.top, bottom, t0), y1 = lerp(beam.top, bottom, t1);
    const float h0 = lerp(beam.topHalf, bottomHalf, t0), h1 = lerp(beam.topHalf, bottomHalf, t1);
    Scene::Colour colour = kWarpLight;
    colour.a = static_cast<std::uint8_t>(std::lround(look.alpha * shown * (1 - t0)));
    if (colour.a == 0)
      continue;
    overlay.triangle(beam.x - h0, y0, beam.x + h0, y0, beam.x + h1, y1, colour);
    overlay.triangle(beam.x - h0, y0, beam.x + h1, y1, beam.x - h1, y1, colour);
  }
}

// ------------------------------------------------- Who goes first's dice

DieShape warpOutShape(float seconds) {
  const float s = std::max(seconds, 0.0f);
  if (s < WarpOut::kSecondsCrouch)
    return crouched(s / WarpOut::kSecondsCrouch);
  if (s < WarpOut::kSecondsCrouch + WarpOut::kSecondsWarp)
    return warped((s - WarpOut::kSecondsCrouch) / WarpOut::kSecondsWarp, 3.5f, 0.1f);
  return kGone;
}

float warpBeamShown(float seconds) {
  const float s = seconds - WarpOut::kSecondsCrouch;
  if (s <= 0)
    return 0;
  if (s < WarpOut::kSecondsWarp)
    return std::min(1.0f, s / (0.3f * WarpOut::kSecondsWarp)); // (lit as it springs)
  return std::clamp(1 - (s - WarpOut::kSecondsWarp) / WarpOut::kSecondsAfter, 0.0f, 1.0f);
}

float warpOutShadow(float seconds) {
  const DieShape shape = warpOutShape(seconds);
  return shape.shown * (1 - shape.rise);
}

LeavingDie warpingOut(const Scene::Camera &camera, const Scene::Transform &restingPose,
                      const Scene::Vector3 &middle, float halfDie, float seconds) {
  const DieShape shape = warpOutShape(seconds);
  const Scene::Vector3 up = viewAxes(camera).up;
  // (its foot rising up the screen: kRise of its heights by the end)
  const Scene::Vector3 foot = middle + up * (2 * halfDie * WarpOut::kRise * shape.rise - halfDie);
  return {.where = reshapedOnScreen(camera, restingPose, middle, halfDie, up, shape.tall,
                                    shape.wide, 0, foot),
          .light = shape.light,
          .shown = shape.shown,
          .foot = middle,
          .shadow = warpOutShadow(seconds)};
}

// ------------------------------------------------------------ Shared

Scene::Transform reshapedOnScreen(const Scene::Camera &camera, const Scene::Transform &restingPose,
                                  const Scene::Vector3 &middle, float halfDie,
                                  const Scene::Vector3 &axis, float tall, float wide, float lean,
                                  const Scene::Vector3 &foot) {
  // (tall along the axis, wide across it: wide times the identity, and
  // tall - wide more along the axis)
  const auto column = [&](const Scene::Vector3 &e, float component) {
    return e * wide + axis * (component * (tall - wide));
  };
  const Scene::Transform stretch = Scene::Transform::fromAxes(
      column({1, 0, 0}, static_cast<float>(axis.x)), column({0, 1, 0}, static_cast<float>(axis.y)),
      column({0, 0, 1}, static_cast<float>(axis.z)), {});
  const Scene::Vector3 restingFoot = middle - axis * halfDie;
  return Scene::Transform::translation(foot) *
         Scene::Transform::rotation(viewAxes(camera).forward, lean) * stretch *
         Scene::Transform::translation(-restingFoot) * restingPose;
}

namespace {
// The way through the pixel (x, y) from the eye, one unit along the view
Scene::Vector3 throughPixel(const Scene::Camera &camera, float width, float height, float x,
                            float y) {
  const auto [forward, right, up] = viewAxes(camera);
  const float halfTall = tanHalfField(camera.fieldOfView);
  const float across = (x / width * 2 - 1) * halfTall * (width / height);
  const float along = (1 - y / height * 2) * halfTall;
  return forward + right * across + up * along;
}
} // namespace

Scene::Vector3 atPixel(const Scene::Camera &camera, float width, float height, float x, float y,
                       float ahead) {
  return camera.eye + throughPixel(camera, width, height, x, y) * ahead;
}

std::optional<Scene::Vector3> onPlaneAtPixel(const Scene::Camera &camera, float width, float height,
                                             float x, float y, const Scene::Vector3 &point,
                                             const Scene::Vector3 &normal) {
  const Scene::Vector3 way = throughPixel(camera, width, height, x, y);
  const auto facing = static_cast<float>(way.dot(normal));
  if (std::abs(facing) < 1e-5f)
    return std::nullopt;
  const float ahead = static_cast<float>((point - camera.eye).dot(normal)) / facing;
  if (ahead <= 0)
    return std::nullopt;
  return camera.eye + way * ahead;
}

} // namespace CosmicHex::Handheld
