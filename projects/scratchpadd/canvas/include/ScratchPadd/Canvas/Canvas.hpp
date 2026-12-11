// Canvas.hpp - a picture drawn in pixels by the CPU, for a screen with no
// 3D of its own (a console's bottom screen: ConsoleScreens.hpp puts it
// there): rectangles, outlines, words in the overlay's font (centred by the
// letters' own pixels, as Overlay::textCentred) and sprites (pictures from
// texture recipes) blended over. Made for Cosmic Hex's bottom screen (round
// 101) and moved here for every app.
//
// Its pixels are this platform's screen pixels (Pixel.hpp: ScreenPixel):
// on a DS its own 16 bits, half the memory, elsewhere 32-bit colours.
// Drawing takes colours either way; BasicCanvas draws in either kind
// anywhere (a test of the DS's pictures on a desktop).
//
//   ScratchPadd::Canvas canvas(256, 192);
//   canvas.clear(kBackground);
//   canvas.fillRect(4, 4, 60, 20, kButton);
//   canvas.textCentred(34, 14, "Build", kWords);
#pragma once

#include <ScratchPadd/Canvas/Pixel.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <span>
#include <string_view>
#include <vector>

namespace ScratchPadd {

namespace Scene {
class Font;
struct FontAtlas;
struct TextPiece;
} // namespace Scene

template <CanvasPixel P> class BasicCanvas {
public:
  using Colour = ScratchPadd::Scene::Colour;
  using Pixel = P;
  // A picture of its own, `width` x `height`
  BasicCanvas(int width, int height);
  // Drawing over pixels it doesn't own (another picture's, the same size),
  // so a picture drawn by something else needn't be copied to be drawn on
  // (the board's buttons drawn straight onto the map, not onto a
  // copy of it, 196 KB a redraw on a DS)
  static BasicCanvas over(std::span<Pixel> pixels, int width, int height);

  BasicCanvas(const BasicCanvas &other);
  BasicCanvas &operator=(const BasicCanvas &other);
  BasicCanvas(BasicCanvas &&) noexcept = default;
  BasicCanvas &operator=(BasicCanvas &&) noexcept = default;

  int width() const { return width_; }
  int height() const { return height_; }
  std::span<const Pixel> pixels() const { return pixels_; }
  // The colour at (x, y) (a 16-bit pixel's widened: Pixel.hpp's toColour)
  Colour at(int x, int y) const;

  void clear(Colour colour);
  // Another picture of the same size, as it is (nothing if it isn't)
  void copy(std::span<const Pixel> pixels);
  void fillRect(float x, float y, float w, float h, Colour colour);
  // The same, see-through: `colour` laid over what's there, `opacity` of it
  // (0 to 1; a button's press glow)
  void blendRect(float x, float y, float w, float h, Colour colour, float opacity);
  void outline(float x, float y, float w, float h, Colour colour, float thickness = 1);
  // A triangle, corners (ax, ay), (bx, by) and (cx, cy) either way round:
  // every pixel whose middle is inside it or on its edge (a ship's dart, as
  // the flat map draws one)
  void fillTriangle(float ax, float ay, float bx, float by, float cx, float cy, Colour colour);
  // Words from their top left, or with their letters' pixels centred on
  // (x, y), in the overlay's font (Font::platform: Silkscreen's pixels on
  // the DS, Orbitron's smooth letters elsewhere); `scale` as the overlay's
  void text(float x, float y, std::string_view words, Colour colour, float scale = 1);
  void textCentred(float x, float y, std::string_view words, Colour colour, float scale = 1);
  // Words in another font from now on (a test on a desktop drawing what a
  // DS shows, in Silkscreen)
  void useFont(const Scene::Font &font) { font_ = &font; }
  // `sprite` (`w` x `h`, rows from the top) over the picture, its top
  // left at (x, y), by its alpha; `opacity` dims it (0 to 1). In 32-bit
  // colours its edges blend smoothly; in 16-bit pixels (drawn ahead in a
  // DS's own, half the memory) each pixel is there or not
  template <CanvasPixel S>
  void blend(const std::vector<S> &sprite, int w, int h, int x, int y, float opacity = 1);

private:
  BasicCanvas() = default;
  // A smooth font's letter blended in by its alpha, the text's top left at
  // (x, y)
  void blendLetter(const Scene::FontAtlas &atlas, const Scene::TextPiece &piece, float x, float y,
                   Colour colour);
  Pixel &pixel(int x, int y) {
    return pixels_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                   static_cast<std::size_t>(x)];
  }
  int width_ = 0, height_ = 0;
  std::vector<Pixel> owned_;          // (empty when drawing over another's)
  std::span<Pixel> pixels_;           // what's drawn on: owned_'s, or another's
  const Scene::Font *font_ = nullptr; // (Font::platform, unless useFont)
};

// The canvas for this platform's screens: its pixels ScreenPixel's
using Canvas = BasicCanvas<ScreenPixel>;

} // namespace ScratchPadd
