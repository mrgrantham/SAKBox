// Loaded.hpp - what each desktop backend (OpenGL, Metal, Vulkan) keeps of
// what an app loads, beside the GPU's own part of it: a list by handle, and
// what's known of a mesh whatever draws it. For backends only; apps use
// Scene::Renderer.
#pragma once

#include <ScratchPadd/Scene/Culling.hpp>
#include <ScratchPadd/Scene/MeshData.hpp>
#include <ScratchPadd/Scene/Primitives.hpp>
#include <ScratchPadd/Scene/Types.hpp>

namespace ScratchPadd::Scene {

// What `handle` names in `list`, a vector of what's been loaded, in the order
// it was (a handle's id counts from 1). Null if it names nothing there, or
// something unloaded since: that keeps its place in the list, so the ids after
// it stay right, and tests as false
template <typename List, typename Handle> auto *findLoaded(List &list, Handle handle) {
  return handle && handle.id <= list.size() && list[handle.id - 1] ? &list[handle.id - 1] : nullptr;
}

struct MeshFacts {
  // Drawn translucent whatever its material (see hasTranslucentVertices)
  bool translucent = false;
  bool doubleSided = false;
  FrameCounts cost; // what it costs the DS (Primitives.hpp), counted a draw
  Bounds bounds;    // for frustum culling (Culling.hpp)
};
inline MeshFacts factsOf(const MeshData &mesh) {
  return {.translucent = hasTranslucentVertices(mesh),
          .doubleSided = mesh.doubleSided,
          .cost = costOf(mesh),
          .bounds = boundsOf(mesh)};
}

} // namespace ScratchPadd::Scene
