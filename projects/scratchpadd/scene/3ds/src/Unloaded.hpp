// Unloaded.hpp - what's been unloaded and waits to be freed. A frame's draws
// are kept until its end, and the GPU draws them after that, so a mesh or a
// texture unloaded can still be needed: by the frame being made, and by the
// last one sent. Kept apart from the renderer (no citro3d), so it's tested
// on desktops.
//
//   unloaded.add([=] { linearFree(vertices); });  // (unloading)
//   unloaded.frameBegins();                       // (beginFrame)
//   ...                                           // the GPU has finished
//   unloaded.freeDrawn();                         // the frames it was sent
//   ...                                           // this one's sent to it
//   unloaded.frameSent();
#pragma once

#include <functional>
#include <utility>
#include <vector>

namespace ScratchPadd::Scene {

class Unloaded {
public:
  // `free` frees it, once nothing can draw it
  void add(std::function<void()> free) {
    (making_ ? thisFrames_ : drawn_).push_back(std::move(free));
  }

  // A frame's being made: what's unloaded from now on, it may draw
  void frameBegins() { making_ = true; }
  // It's been sent to the GPU, with all it draws
  void frameSent() {
    making_ = false;
    for (std::function<void()> &free : std::exchange(thisFrames_, {}))
      drawn_.push_back(std::move(free));
  }

  // Frees what no frame draws any more, now the GPU has finished every one
  // it was sent; whether there was anything
  bool freeDrawn() {
    const std::vector<std::function<void()>> drawn = std::exchange(drawn_, {});
    for (const std::function<void()> &free : drawn)
      free();
    return !drawn.empty();
  }

private:
  bool making_ = false;
  // Unloaded while a frame was made, which may draw it; and unloaded before
  // it, so drawn by those sent at most
  std::vector<std::function<void()>> thisFrames_, drawn_;
};

} // namespace ScratchPadd::Scene
