// SharpFaces.hpp - a desktop's tile faces drawn at the size its window
// shows them (the owner's: sharp at any size), where a console draws them
// once at its own (PlatformProfile::faceSize: 64 pixels on a 3DS, which the
// Mac's board magnified up to ten times). The faces are vector drawings
// (texture recipes, from SVG), so they're drawn again whenever the biggest
// tile on the screen outgrows them or shrinks well under them: as the window
// or the UI size changes, or the camera zooms. Drawn a few faces a frame (as
// many pixels as a few milliseconds draw: at 512 pixels a face takes about
// 5 ms on an M-series Mac, 256 under 2), so a change never stalls a frame,
// the faces as they were shown until all are ready; the sizes drawn are kept (the latest two), so
// zooming back is instant. Texture magnification blurs and minification is mipmapped (Gregory, Game
// Engine Architecture 4th ed. vol. 2, 11.3: texel density); a power-of-two size a little over the
// tile's keeps a texel to about a pixel. Nothing here is a console's.
//
//   FaceSharpness sharpness;
//   if (sharpness.update(tilePixelsAcross(camera, viewPixelsHigh)))
//     faces.want(sharpness.size());
//   faces.step();                               // each frame: a few drawn
//   if (const auto *set = faces.current()) ...  // the faces to draw with
#pragma once

#include <ScratchPadd/Scene/Types.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace CosmicHex::Handheld {

// How many pixels across the nearest tile shows: a tile (a hex 1 from its
// middle to a corner, 2 across) at the camera's target, a view
// `viewPixelsHigh` pixels high, and the tiles nearer the camera than the
// target bigger by about `nearer`
inline float tilePixelsAcross(const ScratchPadd::Scene::Camera &camera, float viewPixelsHigh,
                              float nearer = 1.4f) {
  const auto away = static_cast<float>((camera.target - camera.eye).length());
  const float halfField = static_cast<float>(camera.fieldOfView) * 3.14159265f / 360;
  if (away <= 0 || halfField <= 0)
    return 0;
  const float pixelsAUnit = viewPixelsHigh / (2 * away * std::tan(halfField));
  return 2 * pixelsAUnit * nearer;
}

// The size the faces are drawn at: the power of two at or over the
// biggest tile's pixels, between kSmallest and kLargest (19 faces at 512
// pixels are 19 MB), changed only when the tile outgrows it or shrinks
// under kShrunk of it, so a camera easing back and forth doesn't redraw
class FaceSharpness {
public:
  static constexpr int kSmallest = 128, kLargest = 512;
  static constexpr float kShrunk = 0.4f;

  // The size for a tile `pixels` across, fresh
  static int sizeFor(float pixels) {
    int size = kSmallest;
    while (size < kLargest && static_cast<float>(size) < pixels)
      size *= 2;
    return size;
  }
  // Each frame: the biggest tile's pixels now; whether the size changed
  bool update(float pixels) {
    const int fresh = sizeFor(pixels);
    if (size_ != 0 && fresh < size_ && pixels > kShrunk * static_cast<float>(size_))
      return false; // (a little smaller: kept)
    if (fresh == size_)
      return false;
    size_ = fresh;
    return true;
  }
  int size() const { return size_; } // (0: none yet)

private:
  int size_ = 0;
};

// The faces drawn at the sizes asked for (`Picture` a texture: drawn by
// `draw`, given back by `drop`), `pixelsPerFrame` of them a frame (at
// least one face); the latest complete set the one to draw with, the latest
// kKept sizes kept
template <typename Picture> class SharpFaces {
public:
  using Draw = std::function<Picture(int face, int size)>;
  using Drop = std::function<void(const Picture &)>;
  static constexpr std::size_t kKept = 2;

  static constexpr long kPixelsPerFrame = 2L * 256 * 256;

  SharpFaces(int faces, Draw draw, Drop drop, long pixelsPerFrame = kPixelsPerFrame)
      : faces_(faces), pixelsPerFrame_(pixelsPerFrame), draw_(std::move(draw)),
        drop_(std::move(drop)) {}
  ~SharpFaces() {
    for (Set &set : sets_)
      for (const Picture &picture : set.pictures)
        drop_(picture);
  }
  SharpFaces(const SharpFaces &) = delete;
  SharpFaces &operator=(const SharpFaces &) = delete;

  // The faces wanted at `size` from now on (kept already: at once)
  void want(int size) { wanted_ = size; }
  // Each frame: as many faces of the size wanted drawn as pixelsPerFrame
  // allows (one at least); once all are, it's the current set, and the
  // oldest past kKept given back
  void step() {
    if (wanted_ == 0)
      return;
    Set *set = find(wanted_);
    if (!set) {
      sets_.push_back({.size = wanted_, .pictures = {}, .lastUsed = ++clock_});
      set = &sets_.back();
    }
    const long facePixels = static_cast<long>(set->size) * set->size;
    for (long drawn = 0; static_cast<int>(set->pictures.size()) < faces_ &&
                         (drawn == 0 || drawn + facePixels <= pixelsPerFrame_);
         drawn += facePixels)
      set->pictures.push_back(draw_(static_cast<int>(set->pictures.size()), set->size));
    if (static_cast<int>(set->pictures.size()) < faces_)
      return;
    set->lastUsed = ++clock_;
    current_ = set->size;
    // (the oldest, past the kept, given back: never the current)
    while (sets_.size() > kKept) {
      auto oldest = std::min_element(sets_.begin(), sets_.end(), [](const Set &a, const Set &b) {
        return a.lastUsed < b.lastUsed;
      });
      for (const Picture &picture : oldest->pictures)
        drop_(picture);
      sets_.erase(oldest);
    }
  }
  // The faces to draw with: the latest complete set (none yet: nullptr)
  const std::vector<Picture> *current() const {
    const Set *set = current_ ? find(current_) : nullptr;
    return set ? &set->pictures : nullptr;
  }
  int currentSize() const { return current_; }
  // Whether every face of the size wanted is drawn
  bool ready() const { return wanted_ != 0 && current_ == wanted_; }

private:
  struct Set {
    int size = 0;
    std::vector<Picture> pictures;
    unsigned long lastUsed = 0;
  };
  Set *find(int size) {
    for (Set &set : sets_)
      if (set.size == size)
        return &set;
    return nullptr;
  }
  const Set *find(int size) const {
    for (const Set &set : sets_)
      if (set.size == size)
        return &set;
    return nullptr;
  }

  int faces_;
  long pixelsPerFrame_;
  Draw draw_;
  Drop drop_;
  std::vector<Set> sets_;
  int wanted_ = 0, current_ = 0;
  unsigned long clock_ = 0;
};

} // namespace CosmicHex::Handheld
