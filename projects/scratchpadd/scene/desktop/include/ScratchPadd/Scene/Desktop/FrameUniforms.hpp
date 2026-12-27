// FrameUniforms.hpp - what each draw of a view shares, as Metal's and Vulkan's
// shaders read it (their Frame): the lights and the fog, and the camera. For
// those backends only; OpenGL's shader takes each as a uniform of its own.
#pragma once

#include <ScratchPadd/Scene/Desktop/Glm.hpp>
#include <ScratchPadd/Scene/Desktop/View.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cstring>

namespace ScratchPadd::Scene {

// Laid out as std140 has it, and Metal's shading language: a matrix's columns,
// an array's items and vectors of four each start on 16 bytes, so pad0 and pad1
// fill what's left after the pairs of numbers before them
struct FrameUniforms {
  float viewProj[16];
  float viewport[2]; // the view's size, in pixels
  float pad0[2];
  float ambient[4];
  float lightDirections[Environment::kMostLights][4];
  float lightColours[Environment::kMostLights][4];
  float fogColour[4];
  float fogDensity;
  int lightCount;
  float pad1[2];

  // A frame's, lit and fogged as `environment` is; no camera yet
  static FrameUniforms of(const Environment &environment) {
    FrameUniforms f{};
    const auto put = [](float (&into)[4], const glm::vec3 &v) {
      into[0] = v.x, into[1] = v.y, into[2] = v.z;
    };
    put(f.ambient, toGlm(environment.ambient));
    for (unsigned i = 0; i < environment.lightCount; ++i) {
      put(f.lightDirections[i], glm::normalize(toGlm(environment.lights[i].direction)));
      put(f.lightColours[i], toGlm(environment.lights[i].colour));
    }
    f.lightCount = static_cast<int>(environment.lightCount);
    put(f.fogColour, toGlm(environment.fog.colour));
    f.fogDensity = environment.fog.density;
    return f;
  }

  // What's drawn next is seen in `view`
  void seenIn(const View &view) {
    std::memcpy(viewProj, glm::value_ptr(view.viewProj), sizeof(viewProj));
    viewport[0] = static_cast<float>(view.rect.width);
    viewport[1] = static_cast<float>(view.rect.height);
  }
};

} // namespace ScratchPadd::Scene
