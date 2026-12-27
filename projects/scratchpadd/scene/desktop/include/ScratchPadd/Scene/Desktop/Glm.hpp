// Glm.hpp - the scene's vectors, colours and transforms as GLM's, which the
// desktop backends work out a view with and hand to their shaders. For
// backends only; apps use Scene::Renderer.
#pragma once

#include <ScratchPadd/Scene/Types.hpp>

#include <glm/glm.hpp>

namespace ScratchPadd::Scene {

inline glm::vec3 toGlm(const Vector3 &v) { return {v.x, v.y, v.z}; }

// Its red, green and blue, 0 to 1
inline glm::vec3 toGlm(const Colour &c) { return glm::vec3(c.r, c.g, c.b) / 255.0f; }

inline glm::mat4 toGlm(const Transform &t) {
  glm::mat4 m(1.0f);
  for (int row = 0; row < 3; ++row)
    for (int column = 0; column < 4; ++column)
      m[column][row] = t.m[row][column]; // glm is column-major, as GLSL is
  return m;
}

} // namespace ScratchPadd::Scene
