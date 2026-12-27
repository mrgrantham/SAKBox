// FrameDraws.hpp - where each of a frame's draws goes, decided the same way by
// each desktop backend (OpenGL, Metal, Vulkan): one out of sight nowhere, a
// see-through one after the rest of its view, any other to the GPU at once;
// and what they come to (Renderer::lastFrame). For backends only; apps use
// Scene::Renderer.
#pragma once

#include <ScratchPadd/Scene/Desktop/Glm.hpp>
#include <ScratchPadd/Scene/Desktop/Loaded.hpp>
#include <ScratchPadd/Scene/Desktop/View.hpp>
#include <ScratchPadd/Scene/Scene.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <glm/glm.hpp>

#include <algorithm>
#include <span>
#include <vector>

namespace ScratchPadd::Scene {

// Whether a draw shows what's behind it, by its material or its mesh's vertices
inline bool isSeeThrough(const MeshFacts &mesh, const Material &material) {
  return material.alpha < 31 || mesh.translucent;
}

// Lines' vertices, two of `ends` each (one left over makes none)
inline std::vector<Vertex> lineVertices(std::span<const Vector3> ends) {
  std::vector<Vertex> vertices;
  vertices.reserve(ends.size());
  for (const Vector3 &end : ends.first(ends.size() / 2 * 2))
    vertices.push_back({end, {0, 1, 0}, Colour{}});
  return vertices;
}

struct FrameDraws {
  // A see-through draw, kept until its view's end
  struct Later {
    Mesh mesh;
    Transform where;
    Material material;
    float distance; // from the eye
  };

  FrameCounts counts; // this frame's so far
  std::vector<Later> later;

  void beginFrame() {
    counts = {};
    later.clear();
  }

  // Whether to draw `mesh` now, seen in `view`. If not, it's wholly out of
  // sight and counted as that (Culling.hpp), or see-through and kept
  bool isForNow(const View &view, Mesh mesh, const MeshFacts &facts, const Transform &where,
                const Material &material) {
    if (view.frustum && view.frustum->outside(facts.bounds, where)) {
      ++counts.culled;
      return false;
    }
    if (!isSeeThrough(facts, material))
      return true;
    later.emplace_back(mesh, where, material, glm::length(toGlm(where.position()) - view.eye));
    return false;
  }

  // Puts `later` in the order to draw it: the farthest first, each blending
  // over what's behind it (those as far as each other as they were drawn)
  void sortLater() {
    std::ranges::stable_sort(
        later, [](const Later &x, const Later &y) { return x.distance > y.distance; });
  }

  // A mesh sent to the GPU, or its outline's hull
  void count(const MeshFacts &mesh) {
    counts += mesh.cost;
    ++counts.draws;
  }
  // Lines sent to it, each counted as the DS draws one: a triangle
  void countLines(std::span<const Vertex> vertices) {
    const auto lines = static_cast<unsigned>(vertices.size() / 2);
    counts += {.polygons = lines, .vertices = lines * 3, .draws = 1};
  }
};

} // namespace ScratchPadd::Scene
