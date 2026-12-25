#include <CosmicHex/Handheld/PlanetFlourish.hpp>

#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Palette.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace CosmicHex::Handheld::Flourish {

namespace Scene = ScratchPadd::Scene;

namespace {

constexpr float kTurn = 2 * kPi; // (a whole turn)

constexpr Scene::Colour kWater{150, 215, 255};
constexpr Scene::Colour kFuel{255, 190, 80};
constexpr Scene::Colour kCrystal{240, 225, 255};
constexpr Scene::Colour kLeaf{140, 225, 120};
constexpr Scene::Colour kRock{205, 170, 140};

// A place on the tile, as a Mote's x and y
struct Place {
  float x, y;
};

// How a flourish's motes follow one another: each starts `gap` seconds
// after the one before and lasts `lasts`
struct Timing {
  float gap, lasts;
};

// How far mote `i` is through its time (0 to 1); below 0 before it starts,
// and past 1 once it's gone
float through(float seconds, std::size_t i, Timing timing) {
  return (seconds - timing.gap * static_cast<float>(i)) / timing.lasts;
}

// In quickly over the first `in` of its time, out over the last `out`
float grown(float t, float in, float out) {
  if (t <= 0 || t >= 1)
    return 0;
  return std::min({1.0f, t / in, (1 - t) / out});
}

// Slowing as it goes, as a thing thrown out does (0 to 1)
float slowing(float t) { return 1 - (1 - t) * (1 - t); }

// Beads of water swelling on the tile's two lower sides, clear of its
// number's token between them, then falling as far as its lowest corner
// (what it gives is written just under that)
Mote drop(std::size_t i, float t) {
  constexpr std::array<float, 4> kAcross{-0.52f, 0.4f, -0.8f, 0.7f};
  constexpr float kHangs = 0.3f; // (of its time)
  constexpr float kFallsTo = 0.97f;
  // (the sides rise from the corner under the middle, 1 down, at 30 degrees)
  const float edge = 1 - std::abs(kAcross[i]) * std::numbers::inv_sqrt3_v<float>;
  const float falling = std::max(0.0f, t - kHangs) / (1 - kHangs);
  return {.shape = Shape::Drop,
          .x = kAcross[i],
          .y = edge + (kFallsTo - edge) * falling * falling,
          .size = 0.15f * grown(t, kHangs, 0.2f),
          .colour = kWater};
}

// Sparks thrown out all round, one through the middle of each side (the
// words are just past the corners above and below)
Mote spark(std::size_t i, float t) {
  const float angle = kTurn * (static_cast<float>(i) + 0.5f) / 6;
  const float out = 0.75f + 0.38f * slowing(t);
  return {.shape = Shape::Spark,
          .x = out * std::sin(angle),
          .y = -out * std::cos(angle),
          .size = 0.2f * grown(t, 0.15f, 0.7f),
          .turn = angle,
          .colour = kFuel};
}

// Glints that come and go where they are, on the tile's upper half (its
// number's token is on the lower)
Mote glint(std::size_t i, float t) {
  constexpr std::array<Place, 4> kWhere{
      {{-0.45f, -0.35f}, {0.5f, -0.5f}, {0.05f, -0.68f}, {0.68f, 0.05f}}};
  return {.shape = Shape::Glint,
          .x = kWhere[i].x,
          .y = kWhere[i].y,
          .size = 0.3f * grown(t, 0.35f, 0.65f),
          .turn = 0.4f * t,
          .colour = kCrystal};
}

// Leaves sprouting from just inside the tile's top corner, fanned out, each
// a little past its size and back (no higher than the corner: the tile's
// name is just above it)
Mote leaf(std::size_t i, float t) {
  constexpr std::array<float, 3> kFan{0, -0.6f, 0.6f};
  const float springs = 1 + 0.25f * std::sin(kTurn * std::clamp(t, 0.0f, 0.5f));
  const float size = 0.165f * grown(t, 0.25f, 0.2f) * springs;
  // (its stem stays where it is as it grows)
  const float out = 0.6f + size;
  return {.shape = Shape::Leaf,
          .x = out * std::sin(kFan[i]),
          .y = -out * std::cos(kFan[i]),
          .size = size,
          .turn = kFan[i],
          .colour = kLeaf};
}

// Chips of rock thrown up off the tile, tumbling as they fall
Mote rock(std::size_t i, float t) {
  const float side = static_cast<float>(i) - 2; // (-2 to 2)
  return {.shape = Shape::Rock,
          .x = 0.2f * side + 0.3f * side * t,
          .y = -0.55f - 1.7f * t + 2.2f * t * t,
          .size = 0.13f * grown(t, 0.1f, 0.3f),
          .turn = (side < 0 ? -5.0f : 5.0f) * t,
          .colour = kRock};
}

// `howMany` motes, each made by `make` from its number and how far
// through its time it is
Motes made(std::size_t howMany, float seconds, Timing timing, Mote (*make)(std::size_t, float)) {
  Motes motes;
  motes.count = howMany;
  for (std::size_t i = 0; i < howMany; ++i)
    motes.motes[i] = make(i, through(seconds, i, timing));
  return motes;
}

// The gold glints round a token, just outside its rim
Mote gold(std::size_t i, float t) {
  const float angle = kTurn * (static_cast<float>(i) + 0.5f) / 6;
  const float out = 1.15f + 0.25f * slowing(std::clamp(t, 0.0f, 1.0f));
  return {.shape = Shape::Glint,
          .x = out * std::sin(angle),
          .y = -out * std::cos(angle),
          .size = 0.6f * grown(t, 0.3f, 0.7f),
          .colour = Palette::kHighlight};
}

} // namespace

Motes ofPlanet(Art::Face face, float seconds) {
  if (seconds <= 0 || seconds >= kSecondsPlanet)
    return {};
  switch (face) {
  case Art::Face::PlanetWater:
    return made(4, seconds, {.gap = 0.08f, .lasts = 0.54f}, drop);
  case Art::Face::PlanetFuel:
    return made(6, seconds, {.gap = 0.03f, .lasts = 0.5f}, spark);
  case Art::Face::PlanetCrystals:
    return made(4, seconds, {.gap = 0.12f, .lasts = 0.4f}, glint);
  case Art::Face::PlanetFood:
    return made(3, seconds, {.gap = 0.08f, .lasts = 0.62f}, leaf);
  case Art::Face::PlanetMinerals:
    return made(5, seconds, {.gap = 0.03f, .lasts = 0.6f}, rock);
  default:
    return {};
  }
}

Motes ofNumber(int number, float seconds) {
  if ((number != 6 && number != 8) || seconds <= 0 || seconds >= kSecondsNumber)
    return {};
  return made(6, seconds, {.gap = 0.03f, .lasts = 0.34f}, gold);
}

void draw(Scene::Overlay &overlay, const Motes &motes, float x, float y, float radius) {
  for (std::size_t i = 0; i < motes.count; ++i) {
    const Mote &mote = motes.motes[i];
    const float size = mote.size * radius;
    if (size < 0.5f) // (under a pixel across)
      continue;
    const float sine = std::sin(mote.turn), cosine = std::cos(mote.turn);
    const float middleX = x + mote.x * radius, middleY = y + mote.y * radius;
    // A kite in the mote's own frame, `along` its length (up the screen at
    // turn 0): its tip, its foot, and its two sides `wide` out at `sides`
    const auto kite = [&](float tip, float foot, float sides, float wide, float turnSine,
                          float turnCosine) {
      const auto at = [&](float across, float along) {
        return Scene::Vector3{middleX + size * (across * turnCosine + along * turnSine),
                              middleY + size * (across * turnSine - along * turnCosine), 0};
      };
      const Scene::Vector3 a = at(0, tip), b = at(wide, sides), c = at(0, foot),
                           d = at(-wide, sides);
      overlay.triangle(a.x, a.y, b.x, b.y, d.x, d.y, mote.colour);
      overlay.triangle(b.x, b.y, c.x, c.y, d.x, d.y, mote.colour);
    };
    switch (mote.shape) {
    case Shape::Drop:
      kite(1, -0.6f, -0.15f, 0.5f, sine, cosine);
      break;
    case Shape::Spark:
      kite(1, -1, 0.3f, 0.22f, sine, cosine);
      break;
    case Shape::Leaf:
      kite(1, -1, -0.2f, 0.5f, sine, cosine);
      break;
    case Shape::Rock:
      kite(1, -1, 0, 0.85f, sine, cosine);
      break;
    case Shape::Glint:
      // (two thin kites crossed)
      kite(1, -1, 0, 0.2f, sine, cosine);
      kite(1, -1, 0, 0.2f, cosine, -sine);
      break;
    }
  }
}

} // namespace CosmicHex::Handheld::Flourish
