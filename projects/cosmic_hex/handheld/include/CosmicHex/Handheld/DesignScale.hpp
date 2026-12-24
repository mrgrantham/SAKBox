// DesignScale.hpp - what the screens' sizes are laid out in, and the board
// camera's angle maths the pictures share. Sizes are a DS's pixels (its
// screens are kDesignWidth wide), scaled to the screen they're drawn on;
// on a desktop, sizes that stop growing past a 3DS's top screen are capped
// at its width (consoleCappedScale). The camera's field of view is in
// degrees, as Scene::Camera has it.
//
//   const float k = designScale(width);            // 1 on a DS, 1.25 at 320
//   const float tall = 2 * distance * tanHalfField(camera.fieldOfView);
#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace CosmicHex::Handheld {

// A DS screen's width: what every size in a DS's pixels is laid out against
inline constexpr float kDesignWidth = 256;
// A 3DS's top screen's width, where consoleCappedScale stops growing
inline constexpr float kConsoleWidthCap = 400;

inline constexpr float kPi = std::numbers::pi_v<float>;

// How many of the screen's pixels a DS's pixel is on a screen `width` wide
constexpr float designScale(float width) { return width / kDesignWidth; }
constexpr float designScale(int width) { return static_cast<float>(width) / kDesignWidth; }

// ...no more than on a 3DS's top screen (a desktop's wider screen keeps a
// 3DS's sizes, growing only by its own rule: desktopGrowth)
constexpr float consoleCappedScale(float width) {
  return std::min(width, kConsoleWidthCap) / kDesignWidth;
}

// The tangent of half a field of view given in degrees: half the view's
// height a unit in front of the camera
inline float tanHalfField(float fieldOfViewDegrees) {
  return std::tan(fieldOfViewDegrees * kPi / 360);
}

} // namespace CosmicHex::Handheld
