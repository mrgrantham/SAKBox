// A stage's frame made the size it was drawn for (ShrunkFrame.hpp): all of it
// there, whatever the screen's scale, and each pixel the average of those
// under it.
#include "ShrunkFrame.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

using namespace ScratchPadd;
using ConsoleScreens::Size;
using Scene::Colour;

namespace {

// A frame `size` big, brighter to the right (red) and further down (green),
// 0 at its first pixel's outer edge and 200 at its last one's
std::vector<Colour> gradient(Size size) {
  std::vector<Colour> pixels;
  for (int y = 0; y < size.height; ++y)
    for (int x = 0; x < size.width; ++x)
      pixels.push_back({static_cast<std::uint8_t>((x + 0.5f) * 200 / size.width),
                        static_cast<std::uint8_t>((y + 0.5f) * 200 / size.height), 40});
  return pixels;
}

std::vector<Colour> shrunk(const std::vector<Colour> &frame, Size from, Size to) {
  std::vector<Colour> pixels(static_cast<std::size_t>(to.width) *
                             static_cast<std::size_t>(to.height));
  ConsoleScreens::shrink(frame, from, to, pixels);
  return pixels;
}

} // namespace

// All of the frame shows at every scale a desktop has, whole or not (at 125%
// and 150% its right and its bottom were cut off), and at a different one
// each way (a window's height rounded another way than its width)
TEST(ShrunkFrameTest, AllOfTheFrameShowsAtAnyScale) {
  constexpr Size kStage{400, 240};
  for (const Size from : {Size{400, 240}, Size{500, 300}, Size{600, 360}, Size{700, 420},
                          Size{800, 480}, Size{1200, 720}, Size{800, 360}, Size{500, 480}}) {
    SCOPED_TRACE(testing::Message() << from.width << " x " << from.height);
    const std::vector<Colour> frame = gradient(from), expected = gradient(kStage),
                              pixels = shrunk(frame, from, kStage);
    int worst = 0;
    for (std::size_t i = 0; i < pixels.size(); ++i) {
      worst = std::max(worst, std::abs(pixels[i].r - expected[i].r));
      worst = std::max(worst, std::abs(pixels[i].g - expected[i].g));
      worst = std::max(worst, std::abs(pixels[i].b - expected[i].b));
    }
    EXPECT_LE(worst, 1);
  }
}

// Each pixel's the average of those under it: four on a Retina screen, and
// at 150% one, two or four, none of them left out
TEST(ShrunkFrameTest, APixelIsTheAverageOfThoseUnderIt) {
  const std::vector<Colour> four = {{0, 0, 0}, {100, 0, 0}, {0, 200, 0}, {100, 0, 40}};
  EXPECT_EQ(shrunk(four, {2, 2}, {1, 1}), (std::vector<Colour>{{50, 50, 10}}));

  const std::vector<Colour> row = {{10, 0, 0}, {20, 0, 0}, {40, 0, 0}};
  EXPECT_EQ(shrunk(row, {3, 1}, {2, 1}), (std::vector<Colour>{{10, 0, 0}, {30, 0, 0}}));
}

// A frame there isn't leaves the picture as it was
TEST(ShrunkFrameTest, NoFrameChangesNothing) {
  std::vector<Colour> pixels = {{1, 2, 3}};
  EXPECT_FALSE(ConsoleScreens::shrink({}, {0, 0}, {1, 1}, pixels));
  EXPECT_EQ(pixels[0], (Colour{1, 2, 3}));
}
