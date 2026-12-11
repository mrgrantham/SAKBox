#include <ScratchPadd/Canvas/Pixel.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <vector>

using ScratchPadd::Pixel16;
using ScratchPadd::pixelOf;
using ScratchPadd::pixelsOf;
using ScratchPadd::toColour;
using ScratchPadd::toPixel16;
using ScratchPadd::Scene::Colour;

// A colour in 16 bits is the DS's own: red lowest, then green, then blue,
// five bits each, bit 15 opaque (libnds' RGB15(r, g, b) | BIT(15))
TEST(PixelTest, SixteenBitsAreTheDsOwn) {
  EXPECT_EQ(toPixel16({255, 0, 0, 255}).bits, 0x801F);
  EXPECT_EQ(toPixel16({0, 255, 0, 255}).bits, 0x83E0);
  EXPECT_EQ(toPixel16({0, 0, 255, 255}).bits, 0xFC00);
  EXPECT_EQ(toPixel16({255, 128, 0, 255}).bits, 0x821F);
  EXPECT_EQ(toPixel16({0, 0, 0, 255}).bits, Pixel16::kOpaque);
}

// ...each channel's top five bits, as the DS's screen took them from a
// 32-bit picture before: a picture drawn in 16 bits shows the same
TEST(PixelTest, ChannelsAreTheirTopFiveBits) {
  // (the 32-bit picture's copy to the DS's screen, as it was)
  const auto fifteen = [](std::uint32_t c) {
    return ((c >> 3) & 0x1Fu) | ((c >> 6) & 0x3E0u) | ((c >> 9) & 0x7C00u) | 0x8000u;
  };
  for (int v = 0; v < 256; v += 3) {
    const Colour c{static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(255 - v),
                   static_cast<std::uint8_t>(v / 2), 255};
    const std::uint32_t word = c.r | (c.g << 8) | (c.b << 16) | (255u << 24);
    EXPECT_EQ(toPixel16(c).bits, fifteen(word)) << v;
  }
}

// Opaque where alpha is half or more; see-through below
TEST(PixelTest, OpaqueFromHalfAlpha) {
  EXPECT_TRUE(toPixel16({10, 20, 30, 255}).opaque());
  EXPECT_TRUE(toPixel16({10, 20, 30, 128}).opaque());
  EXPECT_FALSE(toPixel16({10, 20, 30, 127}).opaque());
  EXPECT_FALSE(toPixel16({10, 20, 30, 0}).opaque());
  EXPECT_EQ(toColour(toPixel16({10, 20, 30, 200})).a, 255);
  EXPECT_EQ(toColour(toPixel16({10, 20, 30, 20})).a, 0);
}

// Back to 32 bits, black stays black and white white, and every 16-bit
// pixel read and written again is itself (drawing over a pixel without
// changing it leaves it as it was)
TEST(PixelTest, EveryPixelGoesThereAndBack) {
  EXPECT_EQ(toColour(toPixel16({0, 0, 0, 255})), (Colour{0, 0, 0, 255}));
  EXPECT_EQ(toColour(toPixel16({255, 255, 255, 255})), (Colour{255, 255, 255, 255}));
  for (std::uint32_t bits = 0; bits < 0x10000; ++bits) {
    const Pixel16 p{static_cast<std::uint16_t>(bits)};
    ASSERT_EQ(toPixel16(toColour(p)), p) << bits;
  }
}

// A colour through 16 bits is within a step of five bits of itself (each
// channel at most 7 out of 255 off, darker)
TEST(PixelTest, ColoursAreWithinAStep) {
  for (int v = 0; v < 256; ++v) {
    const auto c = static_cast<std::uint8_t>(v);
    const Colour back = toColour(toPixel16({c, c, c, 255}));
    EXPECT_LE(std::abs(back.r - v), 7) << v;
    EXPECT_EQ(back.r, back.g);
    EXPECT_EQ(back.g, back.b);
  }
}

// A picture's colours as pixels of either kind: 32-bit as they are, 16-bit
// converted one by one
TEST(PixelTest, PicturesConvert) {
  const std::vector<Colour> colours{{255, 0, 0, 255}, {0, 0, 0, 0}, {8, 16, 24, 200}};
  EXPECT_EQ(pixelsOf<Colour>(colours), colours);
  const std::vector<Pixel16> pixels = pixelsOf<Pixel16>(colours);
  ASSERT_EQ(pixels.size(), 3u);
  EXPECT_EQ(pixels[0].bits, 0x801F);
  EXPECT_EQ(pixels[1].bits, 0);
  EXPECT_EQ(pixels[2], pixelOf<Pixel16>(colours[2]));
  EXPECT_EQ(pixels[2].bits, 0x8000 | 1 | (2 << 5) | (3 << 10));
  // (and back: 32-bit colours as they are, 16-bit widened)
  EXPECT_EQ(ScratchPadd::coloursOf(colours), colours);
  const std::vector<Colour> back = ScratchPadd::coloursOf(pixels);
  ASSERT_EQ(back.size(), 3u);
  EXPECT_EQ(back[0], (Colour{255, 0, 0, 255}));
  EXPECT_EQ(back[1].a, 0);
  EXPECT_EQ(back[2], toColour(pixels[2]));
}

// The DS keeps its screens' pictures in its own 16 bits; elsewhere 32
TEST(PixelTest, ScreenPixelsAre32BitsOffTheDs) {
  EXPECT_EQ(sizeof(ScratchPadd::ScreenPixel), 4u);
  EXPECT_EQ(sizeof(Pixel16), 2u);
}
