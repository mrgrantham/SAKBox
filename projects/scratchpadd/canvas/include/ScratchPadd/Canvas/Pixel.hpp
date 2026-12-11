// Pixel.hpp - the pixels a Canvas keeps: a colour's own 32 bits (red,
// green, blue and alpha, a byte each: Scene::Colour), or a DS's 16
// (Pixel16: five bits each of red, green and blue, and a bit for opaque, as
// its screens and textures hold them). ScreenPixel is this platform's: the
// DS's 16 bits, which halve what its bottom screen's pictures take of its
// 4 MB (the screen's picture, the map's, the cards drawn ahead), and 32
// elsewhere, where memory isn't short and the screens show more colours.
//
//   const Pixel16 p = toPixel16({255, 128, 0, 255}); // p.bits == 0x821F
//   const Scene::Colour c = toColour(p);              // {255, 132, 0, 255}
//   std::vector<ScreenPixel> picture(256 * 192, pixelOf<ScreenPixel>(kSpace));
#pragma once

#include <ScratchPadd/Scene/Types.hpp>

#include <concepts>
#include <cstdint>
#include <span>
#include <vector>

namespace ScratchPadd {

// A pixel as a DS's screens and textures hold it (its 2D engines' direct
// colour bitmaps, its 3D engine's direct textures): red in the lowest five
// bits, then green, then blue, and bit 15 set where it's opaque (a bitmap
// shows the backdrop where it's clear)
struct Pixel16 {
  static constexpr std::uint16_t kOpaque = 0x8000;
  std::uint16_t bits = 0;
  constexpr bool opaque() const { return (bits & kOpaque) != 0; }
  bool operator==(const Pixel16 &) const = default;
};
static_assert(sizeof(Pixel16) == 2, "a DS's pixel is two bytes: pictures are packed");

// A colour in 16 bits: each channel's top five bits (as the DS's screen
// took them from 32-bit pictures before), opaque where its alpha is at
// least half
constexpr Pixel16 toPixel16(Scene::Colour c) {
  return {static_cast<std::uint16_t>((c.r >> 3) | ((c.g >> 3) << 5) | ((c.b >> 3) << 10) |
                                     (c.a >= 128 ? Pixel16::kOpaque : 0))};
}

// ...and back: each five bits to eight, their top bits repeated in the
// bottom three (31 to 255, white still white), so a colour read and
// written again is the same pixel; alpha 255 or 0
constexpr Scene::Colour toColour(Pixel16 p) {
  const auto eight = [](unsigned five) {
    return static_cast<std::uint8_t>((five << 3) | (five >> 2));
  };
  return {eight(p.bits & 0x1Fu), eight((p.bits >> 5) & 0x1Fu), eight((p.bits >> 10) & 0x1Fu),
          static_cast<std::uint8_t>(p.opaque() ? 255 : 0)};
}
constexpr Scene::Colour toColour(Scene::Colour c) { return c; }

// The pixels a Canvas can keep
template <typename P>
concept CanvasPixel = std::same_as<P, Scene::Colour> || std::same_as<P, Pixel16>;

// A colour as a pixel of either kind
template <CanvasPixel P> constexpr P pixelOf(Scene::Colour c) {
  if constexpr (std::same_as<P, Pixel16>)
    return toPixel16(c);
  else
    return c;
}

// A picture's colours as pixels of either kind (32-bit colours moved
// through as they are)
template <CanvasPixel P> std::vector<P> pixelsOf(std::vector<Scene::Colour> colours) {
  if constexpr (std::same_as<P, Scene::Colour>) {
    return colours;
  } else {
    std::vector<P> pixels(colours.size());
    for (std::size_t i = 0; i < colours.size(); ++i)
      pixels[i] = pixelOf<P>(colours[i]);
    return pixels;
  }
}

// ...and back, as 32-bit colours (a 16-bit picture's widened: its edges
// as they were, each pixel there or not)
template <CanvasPixel P> std::vector<Scene::Colour> coloursOf(const std::vector<P> &pixels) {
  if constexpr (std::same_as<P, Scene::Colour>) {
    return pixels;
  } else {
    std::vector<Scene::Colour> colours(pixels.size());
    for (std::size_t i = 0; i < pixels.size(); ++i)
      colours[i] = toColour(pixels[i]);
    return colours;
  }
}

// The pixels this platform's pictures for a screen are kept in (a
// Canvas's, the pictures drawn ahead to go on one): the DS's own 16 bits
// there, so its bottom screen is a plain copy and its pictures take half
// the memory; a colour's 32 elsewhere
#if defined(__NDS__)
using ScreenPixel = Pixel16;
#else
using ScreenPixel = Scene::Colour;
#endif

} // namespace ScratchPadd
