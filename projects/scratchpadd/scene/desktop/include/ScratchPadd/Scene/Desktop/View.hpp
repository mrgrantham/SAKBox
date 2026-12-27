// View.hpp - a camera's view of a part of the screen, worked out the same
// way by each desktop backend (OpenGL, Metal, Vulkan): its matrix, what's out
// of sight, and where a point of the world is on the screen. For backends
// only; apps use Scene::Renderer.
#pragma once

#include <ScratchPadd/Scene/Culling.hpp>
#include <ScratchPadd/Scene/Desktop/Glm.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <optional>

namespace ScratchPadd::Scene {

// The depths a GPU draws between, the near plane's to the far one's
enum class DepthRange {
  MinusOneToOne, // OpenGL's
  ZeroToOne,     // Metal's and Vulkan's
};

struct View {
  // Before the first frame: nothing is known to be out of sight
  View() = default;

  // What `camera` sees, in `rect` (pixels, from the screen's top left)
  View(const Camera &camera, PixelRect rect, DepthRange depths)
      : rect(rect), eye(toGlm(camera.eye)) {
    const float aspect =
        static_cast<float>(rect.width) / static_cast<float>(std::max(rect.height, 1));
    const auto perspective = depths == DepthRange::ZeroToOne ? glm::perspectiveRH_ZO<float>
                                                             : glm::perspectiveRH_NO<float>;
    const glm::mat4 projection =
        perspective(glm::radians(camera.fieldOfView), aspect, camera.nearPlane, camera.farPlane);
    viewProj = projection * glm::lookAt(eye, toGlm(camera.target), toGlm(camera.up));
    frustum.emplace(camera, aspect);
  }

  // Where `point` is, in points from the top left of a screen `points` wide
  // that's `pixels` wide; false if it's behind the camera
  bool toScreen(const Vector3 &point, int points, int pixels, float &x, float &y) const {
    const glm::vec4 clip = viewProj * glm::vec4(toGlm(point), 1.0f);
    if (clip.w <= 0)
      return false;
    const float scale = static_cast<float>(points) / static_cast<float>(std::max(pixels, 1));
    x = (static_cast<float>(rect.x) +
         (clip.x / clip.w * 0.5f + 0.5f) * static_cast<float>(rect.width)) *
        scale;
    y = (static_cast<float>(rect.y) +
         (0.5f - clip.y / clip.w * 0.5f) * static_cast<float>(rect.height)) *
        scale;
    return true;
  }

  PixelRect rect;
  glm::vec3 eye{0.0f};
  glm::mat4 viewProj{1.0f};
  std::optional<Frustum> frustum;
};

} // namespace ScratchPadd::Scene
