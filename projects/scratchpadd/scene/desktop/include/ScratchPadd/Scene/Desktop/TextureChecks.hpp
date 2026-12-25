// TextureChecks.hpp - what a desktop backend asks of a picture before the
// GPU has any part in it, the same for each (OpenGL, Metal, Vulkan): whether
// it can be loaded, and whether it fits in a texture already there. For
// backends only; apps use Scene::Renderer, whose load and replace ask.
#pragma once

#include <ScratchPadd/Scene/TextureMemory.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <cstdint>
#include <optional>

namespace ScratchPadd::Scene {

// Whether `image` has a size, and a colour for each of its pixels
inline bool isWhole(const TextureImage &image) {
  return image.width > 0 && image.height > 0 &&
         image.pixels.size() >=
             static_cast<std::uint64_t>(image.width) * static_cast<std::uint64_t>(image.height);
}

// Whether it can be loaded: whole, or blank (a size and no colours:
// see-through, filled later by replace)
inline bool canLoad(const TextureImage &image) {
  return isWhole(image) || (image.pixels.empty() && image.width > 0 && image.height > 0);
}

// Room for it taken in the console's texture memory the renderer is held to
// (Renderer::setTextureBudget), if it is; false past it: no texture, as there
inline bool takeRoom(std::optional<TextureMemory> &budget, const TextureImage &image) {
  return !budget || budget->takeImage(image.width, image.height);
}

// Whether it can go in a texture `width` x `height`, from row `firstRow`:
// whole, as wide, and no row of it past the bottom
inline bool canReplace(int width, int height, const TextureImage &image, int firstRow) {
  return isWhole(image) && image.width == width && firstRow >= 0 &&
         image.height <= height - firstRow;
}

} // namespace ScratchPadd::Scene
