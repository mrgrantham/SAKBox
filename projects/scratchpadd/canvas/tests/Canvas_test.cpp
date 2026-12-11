#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/Scene/Font.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <utility>

#include <string>
#include <vector>

using ScratchPadd::Canvas;

namespace {
constexpr Canvas::Colour kBlack{0, 0, 0, 255}, kRed{220, 40, 40, 255};

int count(const Canvas &canvas, Canvas::Colour colour) {
  int n = 0;
  for (const Canvas::Colour &c : canvas.pixels())
    n += c == colour;
  return n;
}
} // namespace

// A rectangle fills exactly its pixels; one partly off the picture is cut
TEST(CanvasTest, RectanglesFillTheirPixels) {
  Canvas canvas(20, 10);
  canvas.clear(kBlack);
  canvas.fillRect(2, 3, 4, 5, kRed);
  EXPECT_EQ(count(canvas, kRed), 20);
  EXPECT_EQ(canvas.at(2, 3), kRed);
  EXPECT_EQ(canvas.at(6, 3), kBlack);
  canvas.fillRect(18, 8, 10, 10, kRed);
  EXPECT_EQ(count(canvas, kRed), 24);
}

// A triangle fills the pixels whose middles are inside it, whichever way
// round its corners go; one partly off the picture is cut
TEST(CanvasTest, TrianglesFillThePixelsInsideThem) {
  Canvas canvas(10, 10);
  canvas.clear(kBlack);
  canvas.fillTriangle(0, 0, 8, 0, 0, 8, kRed); // (the top left half of 8 x 8)
  EXPECT_EQ(canvas.at(0, 0), kRed);
  EXPECT_EQ(canvas.at(3, 3), kRed); // (its middle on the long side)
  EXPECT_EQ(canvas.at(4, 4), kBlack);
  EXPECT_EQ(canvas.at(8, 0), kBlack);
  const int drawn = count(canvas, kRed);
  EXPECT_EQ(drawn, 8 + 7 + 6 + 5 + 4 + 3 + 2 + 1);
  canvas.clear(kBlack);
  canvas.fillTriangle(0, 8, 8, 0, 0, 0, kRed); // (the same, the other way round)
  EXPECT_EQ(count(canvas, kRed), drawn);
  canvas.fillTriangle(-20, -20, 30, 5, 5, 30, kRed);
  EXPECT_GT(count(canvas, kRed), drawn);
}

// Words draw some pixels (in Orbitron, many part of the way), centred words
// about their middle
TEST(CanvasTest, WordsAreDrawnAndCentred) {
  Canvas canvas(64, 32);
  canvas.clear(kBlack);
  canvas.textCentred(32, 16, "HEX", kRed);
  EXPECT_GT(64 * 32 - count(canvas, kBlack), 10);
  int left = 64, right = 0;
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < 64; ++x)
      if (canvas.at(x, y) != kBlack) {
        left = std::min(left, x);
        right = std::max(right, x);
      }
  EXPECT_NEAR((left + right) / 2.0, 32, 1.5);
}

// In Silkscreen (the DS's), words are its own pixels: an H at scale 1 is
// its two uprights and its bar; at scale 2 each pixel is 2 x 2
TEST(CanvasTest, SilkscreenWordsAreItsPixels) {
  Canvas canvas(16, 16);
  canvas.useFont(ScratchPadd::Scene::Font::silkscreen());
  canvas.clear(kBlack);
  canvas.text(0, 0, "H", kRed);
  std::string drawn;
  for (int y = 0; y < 7; ++y) {
    for (int x = 0; x < 6; ++x)
      drawn += canvas.at(x, y) == kRed ? '#' : '.';
    drawn += '\n';
  }
  EXPECT_EQ(drawn, "......\n"
                   ".#..#.\n"
                   ".#..#.\n"
                   ".####.\n"
                   ".#..#.\n"
                   ".#..#.\n"
                   "......\n");
  canvas.clear(kBlack);
  canvas.text(0, 0, "H", kRed, 2);
  EXPECT_EQ(count(canvas, kRed), 4 * 12);
  EXPECT_EQ(canvas.at(2, 2), kRed);
  EXPECT_EQ(canvas.at(3, 3), kRed);
}

// In Orbitron (elsewhere), words are smooth: their letters' edges blended
// part of the way, their middles the words' colour
TEST(CanvasTest, OrbitronWordsAreSmooth) {
  Canvas canvas(64, 32);
  canvas.clear(kBlack);
  canvas.text(4, 4, "HEX", kRed, 1.25f);
  int whole = 0, part = 0;
  for (const Canvas::Colour &c : canvas.pixels()) {
    whole += c == kRed;
    part += c != kRed && c != kBlack;
  }
  EXPECT_GT(whole, 20);
  EXPECT_GT(part, 0);
}

// Drawing over another picture's pixels changes them, not a copy
TEST(CanvasTest, DrawingOverAnotherPictureChangesIt) {
  std::vector<Canvas::Colour> picture(16 * 8, kBlack);
  Canvas over = Canvas::over(picture, 16, 8);
  over.fillRect(0, 0, 2, 2, kRed);
  EXPECT_EQ(picture[0], kRed);
  EXPECT_EQ(picture[17], kRed);
  EXPECT_EQ(picture[2], kBlack);
}

// A sprite blends by its alpha
TEST(CanvasTest, SpritesBlendByAlpha) {
  Canvas canvas(4, 4);
  canvas.clear(kBlack);
  const std::vector<Canvas::Colour> sprite{{200, 200, 200, 255}, {200, 200, 200, 0}};
  canvas.blend(sprite, 2, 1, 1, 1);
  EXPECT_EQ(canvas.at(1, 1), (Canvas::Colour{200, 200, 200, 255}));
  EXPECT_EQ(canvas.at(2, 1), kBlack);
}

// The same pictures in a DS's own 16 bits (Pixel.hpp's Pixel16, as a DS's
// canvases keep them), drawn on a desktop
using Canvas16 = ScratchPadd::BasicCanvas<ScratchPadd::Pixel16>;

namespace {
// Each pixel's colour in 16 bits as a DS's screen shows it, the
// 16-bit canvas's own and the 32-bit canvas's converted: how far apart, at
// most, in steps of five bits
int mostStepsApart(const Canvas16 &sixteen, const ScratchPadd::BasicCanvas<Canvas::Colour> &full) {
  int most = 0;
  for (int y = 0; y < full.height(); ++y)
    for (int x = 0; x < full.width(); ++x) {
      const auto a = ScratchPadd::toPixel16(sixteen.at(x, y)).bits;
      const auto b = ScratchPadd::toPixel16(full.at(x, y)).bits;
      for (int shift : {0, 5, 10})
        most = std::max(most, std::abs(((a >> shift) & 31) - ((b >> shift) & 31)));
    }
  return most;
}

// A screen of each thing a canvas draws: a background, rectangles, a glow
// over them, a triangle, words in the DS's font, and a sprite with soft
// edges, whole and dimmed
template <typename C> void drawAScreen(C &canvas) {
  canvas.useFont(ScratchPadd::Scene::Font::silkscreen());
  canvas.clear({18, 24, 40, 255});
  canvas.fillRect(4, 4, 40, 20, {60, 70, 100, 255});
  canvas.outline(4, 4, 40, 20, {255, 200, 60, 255}, 2);
  canvas.blendRect(10, 8, 50, 30, {255, 255, 255, 255}, 0.3f);
  canvas.fillTriangle(50, 4, 62, 30, 44, 26, kRed);
  canvas.text(6, 30, "TRADE 3", {230, 236, 245, 255});
  std::vector<Canvas::Colour> sprite(8 * 8);
  for (int i = 0; i < 64; ++i)
    sprite[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i * 4), 120, 200,
                                           static_cast<std::uint8_t>(i % 8 == 0 ? 60 : 255)};
  canvas.blend(sprite, 8, 8, 2, 40);
  canvas.blend(sprite, 8, 8, 14, 40, 0.45f);
}
} // namespace

// Drawn in 16 bits, a screen shows what the same drawn in 32 shows on a
// DS (each pixel's top five bits): fills exactly, blends within a step
TEST(CanvasTest, SixteenBitPicturesShowAsThirtyTwoDid) {
  Canvas16 sixteen(64, 50);
  ScratchPadd::BasicCanvas<Canvas::Colour> full(64, 50);
  drawAScreen(sixteen);
  drawAScreen(full);
  EXPECT_LE(mostStepsApart(sixteen, full), 1);
  // (the fills, the outline, the words and the triangle exactly)
  for (const auto &[x, y] :
       {std::pair{0, 0}, std::pair{30, 46}, std::pair{4, 4}, std::pair{52, 10}})
    EXPECT_EQ(ScratchPadd::toPixel16(sixteen.at(x, y)), ScratchPadd::toPixel16(full.at(x, y)));
  // (and half the memory)
  EXPECT_EQ(sixteen.pixels().size_bytes() * 2, full.pixels().size_bytes());
}

// A 16-bit sprite (drawn ahead in a DS's own pixels) is there or not, each
// pixel: copied where opaque, left out where not; dimmed, mixed over
// what's there
TEST(CanvasTest, SixteenBitSpritesAreThereOrNot) {
  Canvas16 canvas(4, 2);
  canvas.clear(kBlack);
  const std::vector<ScratchPadd::Pixel16> sprite =
      ScratchPadd::pixelsOf<ScratchPadd::Pixel16>({{200, 200, 200, 255}, {200, 200, 200, 100}});
  canvas.blend(sprite, 2, 1, 1, 0);
  EXPECT_EQ(canvas.at(1, 0), ScratchPadd::toColour(sprite[0]));
  EXPECT_EQ(canvas.at(2, 0), ScratchPadd::toColour(ScratchPadd::toPixel16(kBlack)));
  canvas.blend(sprite, 2, 1, 1, 1, 0.5f);
  const Canvas::Colour half = canvas.at(1, 1);
  EXPECT_NEAR(half.r, 100, 8);
  EXPECT_EQ(half.a, 255);
  // (a 32-bit canvas takes them too, the same)
  Canvas full(4, 1);
  full.clear(kBlack);
  full.blend(sprite, 2, 1, 1, 0);
  EXPECT_EQ(full.at(1, 0), ScratchPadd::toColour(sprite[0]));
  EXPECT_EQ(full.at(2, 0), kBlack);
}

// Drawing over another picture's 16-bit pixels changes them, as over 32
TEST(CanvasTest, DrawingOverSixteenBitPixels) {
  std::vector<ScratchPadd::Pixel16> picture(16 * 8, ScratchPadd::toPixel16(kBlack));
  Canvas16 over = Canvas16::over(picture, 16, 8);
  over.fillRect(0, 0, 2, 2, kRed);
  EXPECT_EQ(picture[17], ScratchPadd::toPixel16(kRed));
  EXPECT_EQ(picture[2], ScratchPadd::toPixel16(kBlack));
}
