// Spares.hpp - what's been replaced, to be used again. What the last frame
// sent draws can't be written over while the GPU may be reading it, so what
// replaces it goes in another, and it's kept here: taken by the next to be
// replaced once the GPU has finished with it, or freed if a frame goes by
// first. So what's replaced every frame swaps between two, and what's
// replaced once leaves nothing behind. Kept apart from the renderer (no
// citro3d), so it's tested on desktops.
#pragma once

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace ScratchPadd::Scene {

template <typename Thing> class Spares {
public:
  // Replaced: the last frame sent may draw it
  void add(Thing thing) { drawn_.push_back(std::move(thing)); }

  // The GPU has finished every frame it was sent: calls `free` with each
  // that could have been taken since the last time and wasn't
  template <typename Free> void gpuFinished(Free free) {
    std::ranges::for_each(ready_, free);
    ready_.clear();
    std::swap(ready_, drawn_);
  }

  // One the GPU has finished with that `fits`, if there is one
  template <typename Fits> std::optional<Thing> take(Fits fits) {
    const auto found = std::ranges::find_if(ready_, fits);
    if (found == ready_.end())
      return std::nullopt;
    std::optional<Thing> taken = std::move(*found);
    ready_.erase(found);
    return taken;
  }

  // Calls `free` with every one, now the GPU has finished every frame it
  // was sent; whether there were any
  template <typename Free> bool freeAll(Free free) {
    const bool any = !ready_.empty() || !drawn_.empty();
    gpuFinished(free);
    gpuFinished(free);
    return any;
  }

private:
  std::vector<Thing> drawn_, ready_;
};

} // namespace ScratchPadd::Scene
