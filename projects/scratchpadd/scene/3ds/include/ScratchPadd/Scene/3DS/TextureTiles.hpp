// TextureTiles.hpp - where an image's pixels go in a 3DS texture: the
// order the GPU reads them in. Kept apart from the renderer (no citro3d),
// so the order is tested on desktops.
//
// The GPU stores a texture in 8 x 8 tiles, each tile's pixels in Morton
// order, and counts its rows from the bottom: its texture coordinate t is
// 0 at the last row in memory and 1 at the first. Scene's images and
// texture coordinates run from the top (v 0 is an image's first row), so
// the image's rows go in last row first: then t is v, and every textured
// mesh (and the overlay's font) is the right way up with no change to its
// texture coordinates.
#pragma once

#include <ScratchPadd/Scene/Types.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace ScratchPadd::Scene {

// Where pixel (x, y) of a width x height image (y from its top) goes in
// the GPU's order, in pixels
constexpr std::size_t tiledIndex(int x, int y, int width, int height) {
  const int row = height - 1 - y; // (the GPU's rows count from the bottom)
  const int tile = (row / 8) * (width / 8) + x / 8;
  const int tx = x % 8, ty = row % 8;
  const int inTile = (tx & 1) | ((ty & 1) << 1) | ((tx & 2) << 1) | ((ty & 2) << 2) |
                     ((tx & 4) << 2) | ((ty & 4) << 3);
  return static_cast<std::size_t>(tile) * 64 + static_cast<std::size_t>(inTile);
}

// Rows of tiles, as the GPU counts them: from the bottom, the last included
struct TileRows {
  int first, last;
};

// Half as big: rows `rows` of tiles of a level `width` across into the next
// one. Four pixels one after another in Morton order are a 2 x 2 block, and
// become one, their average; so a tile becomes a quarter of one
inline void halveTiles(const std::uint32_t *level, int width, TileRows rows, std::uint32_t *next) {
  constexpr std::uint32_t kEveryOther = 0x00FF00FF; // (two channels at a time)
  const int across = width / 8;
  for (int ty = rows.first; ty <= rows.last; ++ty)
    for (int tx = 0; tx < across; ++tx) {
      const std::uint32_t *from = level + static_cast<std::ptrdiff_t>(ty * across + tx) * 64;
      const int tile = ty / 2 * (across / 2) + tx / 2, quarter = ty % 2 * 2 + tx % 2;
      std::uint32_t *to = next + static_cast<std::ptrdiff_t>(tile) * 64 + quarter * 16;
      for (int i = 0; i < 16; ++i) {
        std::uint32_t low = 0, high = 0;
        for (int four = 0; four < 4; ++four, ++from) {
          low += *from & kEveryOther;
          high += *from >> 8 & kEveryOther;
        }
        *to++ = (low >> 2 & kEveryOther) | (high >> 2 & kEveryOther) << 8;
      }
    }
}

// `rows` rows of a width x height picture, from row `firstRow` (`pixels` is
// theirs alone, from the top), written straight into a GPU_RGBA8 texture in
// the GPU's order, each pixel as bytes A, B, G, R; and its smaller copies
// (`levels` in all, one after another in memory) made again where that
// changes them. Calls `written(from, count)` with each run of pixels it has
// written, for the CPU's cache to be flushed
template <typename Written>
void writeRows(const Colour *pixels, int width, int height, int levels, int firstRow, int rows,
               std::uint32_t *texture, Written written) {
  // (where a tile's pixels along its bottom row go; up it, twice as far)
  constexpr std::array<int, 8> kMorton = {0, 1, 4, 5, 16, 17, 20, 21};
  for (int y = firstRow; y < firstRow + rows; ++y) {
    const int row = height - 1 - y; // (the GPU's rows count from the bottom)
    std::uint32_t *tile = texture + static_cast<std::ptrdiff_t>(row / 8) * width * 8 +
                          kMorton[static_cast<std::size_t>(row % 8)] * 2;
    for (int x = 0; x < width; x += 8, tile += 64)
      for (const int across : kMorton) {
        const Colour &c = *pixels++;
        tile[across] = static_cast<std::uint32_t>(c.r) << 24 |
                       static_cast<std::uint32_t>(c.g) << 16 |
                       static_cast<std::uint32_t>(c.b) << 8 | c.a;
      }
  }
  TileRows changed{(height - firstRow - rows) / 8, (height - 1 - firstRow) / 8};
  for (int level = 1;; ++level) {
    const std::ptrdiff_t tileRow = static_cast<std::ptrdiff_t>(width) * 8;
    written(texture + changed.first * tileRow,
            static_cast<std::size_t>((changed.last - changed.first + 1) * tileRow));
    if (level == levels)
      return;
    std::uint32_t *next = texture + static_cast<std::ptrdiff_t>(width) * height;
    halveTiles(texture, width, changed, next);
    texture = next;
    width /= 2;
    height /= 2;
    changed = {changed.first / 2, changed.last / 2};
  }
}

} // namespace ScratchPadd::Scene
