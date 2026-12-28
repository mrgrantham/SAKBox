// PlanetFlourish.hpp - each planet turns over its own way: a moment after
// a discovery's planet shows its face, a little of what it gives comes off
// it (water drips, fuel sparks, crystals glint, food sprouts leaves,
// minerals throw up chips of rock), and a planet's number that comes up
// most (a 6 or an 8) gets a ring of gold glints as it lands. A small
// surprise in what happens most (Schell, The Art of Game Design 2nd ed.,
// Lens #4 Surprise, p. 37, and Juiciness, p. 265). A moon, which gives
// nothing, stays quiet, and so do deep space's finds. Each has a sound of its
// own that starts with it (DiscoveryShow::soundMarks).
//
//   const Flourish::Motes motes = Flourish::ofPlanet(face, secondsFaceUp);
//   Flourish::draw(overlay, motes, x, y, tileRadius);        // on the screen
//   Flourish::draw(overlay, Flourish::ofNumber(number, secondsLanded),
//                  chipX, chipY, chipRadius);
//
// It plays over the discovery's own beats and adds no time to them. Each
// mote is two flat triangles (a glint four), so a DS draws the same.
#pragma once

#include <CosmicHex/Art.hpp>

#include <ScratchPadd/Scene/Overlay.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace CosmicHex::Handheld::Flourish {

// How long a planet's takes from when its face shows, and a number's from
// when its token is down (each over before a bot's quicker discovery
// starts back down: PlanetFlourish_test)
inline constexpr float kSecondsPlanet = 0.8f;
inline constexpr float kSecondsNumber = 0.5f;

enum class Shape : std::uint8_t {
  Drop,  // round at its foot, drawn out above it
  Spark, // a streak along the way it flies
  Glint, // a four-pointed star
  Leaf,  // broad near its stem, pointed at its tip
  Rock,  // a square chip, tumbling
};

// One mote: its middle and its size (its middle to its furthest point) in
// parts of the radius it's drawn with, across to the right and down the
// screen from the middle; turned clockwise as seen (radians; at 0 it points
// up the screen). Its size is 0 before it starts and once it's gone
struct Mote {
  Shape shape = Shape::Drop;
  float x = 0, y = 0;
  float size = 0;
  float turn = 0;
  ScratchPadd::Scene::Colour colour;
};

inline constexpr std::size_t kMostMotes = 6;
struct Motes {
  std::array<Mote, kMostMotes> motes{};
  std::size_t count = 0; // (0: nothing to draw)
};

// A planet's motes, `seconds` after its face shows, in parts of the tile's
// radius; none for a face that gives nothing, or out of its time
Motes ofPlanet(Art::Face face, float seconds);
// A number's glints, `seconds` after its token is down, in parts of the
// token's radius; none but for the numbers that come up most
constexpr bool ringsGold(int number) { return number == 6 || number == 8; }
Motes ofNumber(int number, float seconds);

// The motes drawn round (x, y), `radius` screen points to their 1
void draw(ScratchPadd::Scene::Overlay &overlay, const Motes &motes, float x, float y, float radius);

} // namespace CosmicHex::Handheld::Flourish
