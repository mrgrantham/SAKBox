// ShrunkFrame.hpp - a frame a window's pixels big, at the smaller size it was
// drawn for: a console's screen, 400 x 240, from a stage of 800 x 480 pixels
// on a Retina screen, or 500 x 300 on one scaled to 125%.
#pragma once

#include <ScratchPadd/ConsoleScreens/ScreenLayout.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ScratchPadd::ConsoleScreens {

// `frame` (`from` big, rows from the top) made `to` big in `into`, each pixel
// the average of those under it: its share of the width and of the height,
// each by its own scale, in whole pixels, so none of the frame's left out
// and at 125% some are of one pixel and some of two or four. False, and
// `into` left as it was, if there's no frame.
inline bool shrink(std::span<const Scene::Colour> frame, Size from, Size to,
                   std::vector<Scene::Colour> &into) {
  if (from.width <= 0 || from.height <= 0)
    return false;
  // The frame's pixels under the first `x` of `to`'s
  const auto under = [](int x, int from, int to) {
    return static_cast<int>(static_cast<long long>(x) * from / to);
  };
  for (int y = 0; y < to.height; ++y) {
    const int top = under(y, from.height, to.height);
    const int bottom = std::max(top + 1, under(y + 1, from.height, to.height));
    for (int x = 0; x < to.width; ++x) {
      const int left = under(x, from.width, to.width);
      const int right = std::max(left + 1, under(x + 1, from.width, to.width));
      int r = 0, g = 0, b = 0;
      for (int row = top; row < bottom; ++row)
        for (int column = left; column < right; ++column) {
          const Scene::Colour &c = frame[static_cast<std::size_t>(row) * from.width + column];
          r += c.r;
          g += c.g;
          b += c.b;
        }
      const int n = (bottom - top) * (right - left);
      into[static_cast<std::size_t>(y) * to.width + x] = {static_cast<std::uint8_t>(r / n),
                                                          static_cast<std::uint8_t>(g / n),
                                                          static_cast<std::uint8_t>(b / n)};
    }
  }
  return true;
}

} // namespace ScratchPadd::ConsoleScreens
