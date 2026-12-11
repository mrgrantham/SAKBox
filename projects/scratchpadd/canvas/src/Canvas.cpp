#include <ScratchPadd/Canvas/Canvas.hpp>

#include <ScratchPadd/Scene/Font.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace ScratchPadd {

namespace {
// A letter's alpha at (x, y) in its picture (pixels, from its top left;
// between pixels, the four nearest mixed)
float letterAlpha(const Scene::FontAtlas &atlas, const Scene::TextPiece &piece, float x, float y) {
  const auto at = [&](int ax, int ay) {
    ax = std::clamp(ax, 0, piece.atlasWidth - 1);
    ay = std::clamp(ay, 0, piece.atlasHeight - 1);
    return static_cast<float>(atlas.alpha[static_cast<std::size_t>(piece.atlasY + ay) *
                                              static_cast<std::size_t>(atlas.width) +
                                          static_cast<std::size_t>(piece.atlasX + ax)]);
  };
  const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
  const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
  return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) +
         (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
}

// `over` laid on `under`, `a` of the way (0 to 255), `under`'s alpha kept
Scene::Colour mixed(Scene::Colour under, Scene::Colour over, int a) {
  const auto mix = [a](int from, int to) {
    return static_cast<std::uint8_t>(from + (to - from) * a / 255);
  };
  return {mix(under.r, over.r), mix(under.g, over.g), mix(under.b, over.b), under.a};
}
} // namespace

template <CanvasPixel P>
BasicCanvas<P>::BasicCanvas(int width, int height)
    : width_(width), height_(height),
      owned_(static_cast<std::size_t>(width) * static_cast<std::size_t>(height)), pixels_(owned_),
      font_(&Scene::Font::platform()) {}

template <CanvasPixel P>
BasicCanvas<P> BasicCanvas<P>::over(std::span<Pixel> pixels, int width, int height) {
  BasicCanvas canvas;
  canvas.font_ = &Scene::Font::platform();
  canvas.width_ = width;
  canvas.height_ = height;
  canvas.pixels_ = pixels.first(
      std::min(pixels.size(), static_cast<std::size_t>(width) * static_cast<std::size_t>(height)));
  return canvas;
}

// (a copy owns its pixels when the original did, else draws over the same)
template <CanvasPixel P>
BasicCanvas<P>::BasicCanvas(const BasicCanvas &other)
    : width_(other.width_), height_(other.height_), owned_(other.owned_),
      pixels_(other.owned_.empty() ? other.pixels_ : std::span<Pixel>(owned_)), font_(other.font_) {
}

template <CanvasPixel P> BasicCanvas<P> &BasicCanvas<P>::operator=(const BasicCanvas &other) {
  if (this != &other) {
    width_ = other.width_;
    height_ = other.height_;
    owned_ = other.owned_;
    pixels_ = other.owned_.empty() ? other.pixels_ : std::span<Pixel>(owned_);
    font_ = other.font_;
  }
  return *this;
}

template <CanvasPixel P> Scene::Colour BasicCanvas<P>::at(int x, int y) const {
  return toColour(pixels_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                          static_cast<std::size_t>(x)]);
}

template <CanvasPixel P> void BasicCanvas<P>::clear(Colour colour) {
  std::fill(pixels_.begin(), pixels_.end(), pixelOf<P>(colour));
}

template <CanvasPixel P> void BasicCanvas<P>::copy(std::span<const Pixel> pixels) {
  if (pixels.size() == pixels_.size())
    std::copy(pixels.begin(), pixels.end(), pixels_.begin());
}

template <CanvasPixel P>
void BasicCanvas<P>::fillRect(float x, float y, float w, float h, Colour colour) {
  const int x0 = std::max(0, static_cast<int>(std::lround(x)));
  const int y0 = std::max(0, static_cast<int>(std::lround(y)));
  const int x1 = std::min(width_, static_cast<int>(std::lround(x + w)));
  const int y1 = std::min(height_, static_cast<int>(std::lround(y + h)));
  const P fill = pixelOf<P>(colour);
  for (int py = y0; py < y1; ++py)
    std::fill_n(&pixel(x0, py), std::max(0, x1 - x0), fill);
}

template <CanvasPixel P>
void BasicCanvas<P>::blendRect(float x, float y, float w, float h, Colour colour, float opacity) {
  const int x0 = std::max(0, static_cast<int>(std::lround(x)));
  const int y0 = std::max(0, static_cast<int>(std::lround(y)));
  const int x1 = std::min(width_, static_cast<int>(std::lround(x + w)));
  const int y1 = std::min(height_, static_cast<int>(std::lround(y + h)));
  // (in 256ths, whole numbers: no floating point per pixel on a DS)
  const int a = std::clamp(static_cast<int>(std::lround(opacity * 256)), 0, 256);
  if (a == 0)
    return;
  const auto mix = [a](std::uint8_t under, std::uint8_t over) {
    return static_cast<std::uint8_t>((under * (256 - a) + over * a) >> 8);
  };
  for (int py = y0; py < y1; ++py)
    for (int px = x0; px < x1; ++px) {
      P &to = pixel(px, py);
      const Colour under = toColour(to);
      to = pixelOf<P>(
          {mix(under.r, colour.r), mix(under.g, colour.g), mix(under.b, colour.b), under.a});
    }
}

template <CanvasPixel P>
void BasicCanvas<P>::outline(float x, float y, float w, float h, Colour colour, float thickness) {
  fillRect(x, y, w, thickness, colour);
  fillRect(x, y + h - thickness, w, thickness, colour);
  fillRect(x, y, thickness, h, colour);
  fillRect(x + w - thickness, y, thickness, h, colour);
}

template <CanvasPixel P>
void BasicCanvas<P>::fillTriangle(float ax, float ay, float bx, float by, float cx, float cy,
                                  Colour colour) {
  // Each pixel's middle tested against the three sides, in 256ths of a
  // pixel, whole numbers (no floating point a pixel on a DS)
  const auto fixed = [](float v) { return static_cast<std::int64_t>(std::lround(v * 256)); };
  const std::int64_t x0 = fixed(ax), y0 = fixed(ay), x1 = fixed(bx), y1 = fixed(by), x2 = fixed(cx),
                     y2 = fixed(cy);
  const auto side = [](std::int64_t px, std::int64_t py, std::int64_t qx, std::int64_t qy,
                       std::int64_t x,
                       std::int64_t y) { return (qx - px) * (y - py) - (qy - py) * (x - px); };
  const int left = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, cx}))));
  const int top = std::max(0, static_cast<int>(std::floor(std::min({ay, by, cy}))));
  const int right = std::min(width_, static_cast<int>(std::ceil(std::max({ax, bx, cx}))) + 1);
  const int bottom = std::min(height_, static_cast<int>(std::ceil(std::max({ay, by, cy}))) + 1);
  const P fill = pixelOf<P>(colour);
  for (int py = top; py < bottom; ++py)
    for (int px = left; px < right; ++px) {
      const std::int64_t x = px * 256 + 128, y = py * 256 + 128;
      const std::int64_t s0 = side(x0, y0, x1, y1, x, y), s1 = side(x1, y1, x2, y2, x, y),
                         s2 = side(x2, y2, x0, y0, x, y);
      if ((s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0))
        pixel(px, py) = fill;
    }
}

template <CanvasPixel P>
void BasicCanvas<P>::text(float x, float y, std::string_view words, Colour colour, float scale) {
  // In the overlay's font: a pixel font's runs filled, a smooth font's
  // letters blended in by their alpha
  const Scene::Font &font = *font_;
  thread_local std::vector<Scene::TextPiece> pieces; // (no allocation a text)
  font.layOut(words, scale, pieces);
  for (const Scene::TextPiece &piece : pieces) {
    if (piece.solid())
      fillRect(x + piece.x, y + piece.y, piece.width, piece.height, colour);
    else
      blendLetter(font.atlas(), piece, x, y, colour);
  }
}

template <CanvasPixel P>
void BasicCanvas<P>::blendLetter(const Scene::FontAtlas &atlas, const Scene::TextPiece &piece,
                                 float x, float y, Colour colour) {
  // On whole pixels (a letter between them is blurred), its picture
  // scaled to the piece's size
  const int left = static_cast<int>(std::lround(x + piece.x));
  const int top = static_cast<int>(std::lround(y + piece.y));
  const int w = std::max(1, static_cast<int>(std::lround(piece.width)));
  const int h = std::max(1, static_cast<int>(std::lround(piece.height)));
  const float stepX = static_cast<float>(piece.atlasWidth) / static_cast<float>(w);
  const float stepY = static_cast<float>(piece.atlasHeight) / static_cast<float>(h);
  for (int py = std::max(0, -top); py < h && top + py < height_; ++py) {
    const float sy = (static_cast<float>(py) + 0.5f) * stepY - 0.5f;
    for (int px = std::max(0, -left); px < w && left + px < width_; ++px) {
      const float sx = (static_cast<float>(px) + 0.5f) * stepX - 0.5f;
      const int a = static_cast<int>(letterAlpha(atlas, piece, sx, sy)) * colour.a / 255;
      if (a == 0)
        continue;
      P &to = pixel(left + px, top + py);
      to = pixelOf<P>(mixed(toColour(to), colour, a));
    }
  }
}

template <CanvasPixel P>
void BasicCanvas<P>::textCentred(float x, float y, std::string_view words, Colour colour,
                                 float scale) {
  const Scene::Overlay::Ink ink = font_->ink(words, scale);
  text(x - ink.left - ink.width / 2, y - ink.top - ink.height / 2, words, colour, scale);
}

template <CanvasPixel P>
template <CanvasPixel S>
void BasicCanvas<P>::blend(const std::vector<S> &sprite, int w, int h, int x, int y,
                           float opacity) {
  if (sprite.size() < static_cast<std::size_t>(w) * static_cast<std::size_t>(h))
    return;
  const int keep = static_cast<int>(std::lround(std::clamp(opacity, 0.0f, 1.0f) * 256));
  for (int sy = std::max(0, -y); sy < h && y + sy < height_; ++sy)
    for (int sx = std::max(0, -x); sx < w && x + sx < width_; ++sx) {
      const S &from = sprite[static_cast<std::size_t>(sy) * static_cast<std::size_t>(w) +
                             static_cast<std::size_t>(sx)];
      const Colour s = toColour(from);
      const int a = s.a * keep / 256; // (whole numbers: no floating point on a DS)
      if (a == 0)
        continue;
      P &to = pixel(x + sx, y + sy);
      // (opaque and undimmed: the sprite's own pixel, in the same kind a
      // plain copy)
      if constexpr (std::same_as<S, P>)
        if (a == 255) {
          to = from;
          continue;
        }
      Colour blended = mixed(toColour(to), s, a);
      blended.a = 255;
      to = pixelOf<P>(blended);
    }
}

template class BasicCanvas<Scene::Colour>;
template class BasicCanvas<Pixel16>;
template void BasicCanvas<Scene::Colour>::blend(const std::vector<Scene::Colour> &, int, int, int,
                                                int, float);
template void BasicCanvas<Scene::Colour>::blend(const std::vector<Pixel16> &, int, int, int, int,
                                                float);
template void BasicCanvas<Pixel16>::blend(const std::vector<Scene::Colour> &, int, int, int, int,
                                          float);
template void BasicCanvas<Pixel16>::blend(const std::vector<Pixel16> &, int, int, int, int, float);

} // namespace ScratchPadd
