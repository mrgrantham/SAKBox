#include <ScratchPadd/Scene/3DS/TextureTiles.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace ScratchPadd::Scene {
namespace {

// A picture, its rows from the top
struct Picture {
  int width, height;
  std::vector<Colour> pixels;

  const Colour &at(int x, int y) const {
    return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                  static_cast<std::size_t>(x)];
  }
};

Picture noise(int width, int height, unsigned seed) {
  std::mt19937 random(seed);
  Picture picture{width, height, {}};
  for (int i = 0; i < width * height; ++i) {
    const std::uint32_t bits = random();
    picture.pixels.push_back({static_cast<std::uint8_t>(bits), static_cast<std::uint8_t>(bits >> 8),
                              static_cast<std::uint8_t>(bits >> 16),
                              static_cast<std::uint8_t>(bits >> 24)});
  }
  return picture;
}

// The next smaller copy, each pixel the average of four, worked out plainly
Picture halved(const Picture &picture) {
  Picture half{picture.width / 2, picture.height / 2, {}};
  for (int y = 0; y < half.height; ++y)
    for (int x = 0; x < half.width; ++x) {
      const Colour four[] = {picture.at(x * 2, y * 2), picture.at(x * 2 + 1, y * 2),
                             picture.at(x * 2, y * 2 + 1), picture.at(x * 2 + 1, y * 2 + 1)};
      int r = 0, g = 0, b = 0, a = 0;
      for (const Colour &c : four)
        r += c.r, g += c.g, b += c.b, a += c.a;
      half.pixels.push_back({static_cast<std::uint8_t>(r / 4), static_cast<std::uint8_t>(g / 4),
                             static_cast<std::uint8_t>(b / 4), static_cast<std::uint8_t>(a / 4)});
    }
  return half;
}

// The whole texture a picture makes, a pixel at a time: each level where
// tiledIndex says, one after another
std::vector<std::uint32_t> textureOf(Picture picture, int levels) {
  std::vector<std::uint32_t> texture;
  for (int level = 0; level < levels; ++level) {
    const std::size_t start = texture.size();
    texture.resize(start + picture.pixels.size());
    for (int y = 0; y < picture.height; ++y)
      for (int x = 0; x < picture.width; ++x) {
        // (bytes A, B, G, R in memory: the word's from its lowest)
        const Colour &c = picture.at(x, y);
        texture[start + tiledIndex(x, y, picture.width, picture.height)] =
            c.a + c.b * 0x100u + c.g * 0x10000u + c.r * 0x1000000u;
      }
    if (level + 1 < levels)
      picture = halved(picture);
  }
  return texture;
}

// Its sizes down to 8 a side
int levelsOf(int width, int height) {
  int levels = 1;
  while ((std::min(width, height) >> levels) >= 8)
    ++levels;
  return levels;
}

// A picture written straight into a texture is each of its pixels, and its
// smaller copies', where the GPU reads them
TEST(TextureTilesTest, APictureIsWrittenWithItsSmallerCopies) {
  for (const auto &[width, height] : {std::pair{8, 8}, std::pair{16, 16}, std::pair{64, 16},
                                      std::pair{16, 128}, std::pair{8, 256}, std::pair{128, 64}}) {
    const int levels = levelsOf(width, height);
    const Picture picture = noise(width, height, 1);
    const std::vector<std::uint32_t> expected = textureOf(picture, levels);
    std::vector<std::uint32_t> texture(expected.size());
    std::size_t words = 0;
    writeRows(picture.pixels.data(), width, height, levels, 0, height, texture.data(),
              [&](const std::uint32_t *, std::size_t count) { words += count; });
    EXPECT_EQ(texture, expected) << width << " x " << height;
    EXPECT_EQ(words, expected.size()) << width << " x " << height;
  }
}

// A band of rows, wherever it is, leaves the texture as if the whole picture
// had been written with it, and says which memory it changed
TEST(TextureTilesTest, ABandIsWrittenOverTheRest) {
  constexpr int kWidth = 32, kHeight = 64, kLevels = 3;
  const Picture before = noise(kWidth, kHeight, 1), after = noise(kWidth, kHeight, 2);
  const std::vector<std::uint32_t> old = textureOf(before, kLevels);
  for (const auto &[firstRow, rows] :
       {std::pair{0, 1}, std::pair{0, 16}, std::pair{5, 3}, std::pair{7, 2}, std::pair{16, 32},
        std::pair{31, 18}, std::pair{63, 1}}) {
    const auto start = static_cast<std::ptrdiff_t>(firstRow) * kWidth;
    const std::vector<Colour> band(after.pixels.begin() + start,
                                   after.pixels.begin() + start +
                                       static_cast<std::ptrdiff_t>(rows) * kWidth);
    Picture both = before;
    std::ranges::copy(band, both.pixels.begin() + start);
    std::vector<std::uint32_t> texture = old, told = old;
    writeRows(band.data(), kWidth, kHeight, kLevels, firstRow, rows, texture.data(),
              [&](const std::uint32_t *from, std::size_t count) {
                std::copy_n(from, count, told.begin() + (from - texture.data()));
              });
    EXPECT_EQ(texture, textureOf(both, kLevels)) << rows << " rows from " << firstRow;
    // (what it said it wrote, over the old, is all of it)
    EXPECT_EQ(told, texture) << rows << " rows from " << firstRow;
  }
}

// The GPU reads a texture's first pixel in memory at its bottom left
// (texture coordinates 0, 0): an image's bottom-left pixel goes there
TEST(TextureTilesTest, TheImagesBottomLeftPixelComesFirst) {
  EXPECT_EQ(tiledIndex(0, 15, 16, 16), 0u);
  EXPECT_EQ(tiledIndex(0, 7, 32, 8), 0u);
}

// So its top row is in the GPU's last row of tiles: v 0 (an image's top,
// as Scene has it) is t 1 (the GPU's top), the right way up
TEST(TextureTilesTest, TheImagesTopRowIsInTheLastRowOfTiles) {
  constexpr int kWidth = 16, kHeight = 32;
  const std::size_t lastRowOfTiles = (kHeight / 8 - 1) * (kWidth / 8);
  for (int x = 0; x < kWidth; ++x)
    EXPECT_EQ(tiledIndex(x, 0, kWidth, kHeight) / 64, lastRowOfTiles + x / 8) << x;
}

// Inside a tile, Morton order from its bottom left: right is 1, up is 2,
// up and right is 3, then the next 2 x 2 block along
TEST(TextureTilesTest, InsideATileItsPixelsAreInMortonOrderFromTheBottom) {
  EXPECT_EQ(tiledIndex(1, 7, 8, 8), 1u);
  EXPECT_EQ(tiledIndex(0, 6, 8, 8), 2u);
  EXPECT_EQ(tiledIndex(1, 6, 8, 8), 3u);
  EXPECT_EQ(tiledIndex(2, 7, 8, 8), 4u);
  EXPECT_EQ(tiledIndex(7, 0, 8, 8), 63u); // (the top right, last)
}

// Every pixel has a place of its own, inside the texture
TEST(TextureTilesTest, EveryPixelHasItsOwnPlace) {
  for (const auto &[width, height] : {std::pair{8, 8}, std::pair{32, 16}, std::pair{16, 64}}) {
    std::vector<int> used(static_cast<std::size_t>(width) * height, 0);
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) {
        const std::size_t at = tiledIndex(x, y, width, height);
        ASSERT_LT(at, used.size());
        ++used[at];
      }
    for (const int count : used)
      EXPECT_EQ(count, 1);
  }
}

} // namespace
} // namespace ScratchPadd::Scene
