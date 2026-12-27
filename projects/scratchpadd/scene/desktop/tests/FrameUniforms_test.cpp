// What Metal's and Vulkan's shaders are told of a frame (FrameUniforms.hpp).
// No window
#include <ScratchPadd/Scene/Desktop/FrameUniforms.hpp>

#include <gtest/gtest.h>

#include <cstddef>

using namespace ScratchPadd::Scene;

// The shaders' Frame, by std140's rules
static_assert(offsetof(FrameUniforms, viewport) == 64);
static_assert(offsetof(FrameUniforms, ambient) == 80);
static_assert(offsetof(FrameUniforms, lightDirections) == 96);
static_assert(offsetof(FrameUniforms, lightColours) == 160);
static_assert(offsetof(FrameUniforms, fogColour) == 224);
static_assert(offsetof(FrameUniforms, fogDensity) == 240);
static_assert(offsetof(FrameUniforms, lightCount) == 244);
static_assert(sizeof(FrameUniforms) == 256);

TEST(FrameUniformsTest, HaveTheEnvironmentsLightAndFog) {
  Environment environment{.ambient = {255, 0, 51},
                          .fog = {.colour = {0, 255, 51}, .density = 0.25f}};
  environment.addLight({.direction = {0, -2, 0}, .colour = {51, 255, 0}});
  environment.addLight({.direction = {3, 0, 4}, .colour = {255, 255, 255}});
  const FrameUniforms f = FrameUniforms::of(environment);
  EXPECT_FLOAT_EQ(f.ambient[0], 1);
  EXPECT_FLOAT_EQ(f.ambient[1], 0);
  EXPECT_FLOAT_EQ(f.ambient[2], 0.2f);
  EXPECT_EQ(f.lightCount, 2);
  EXPECT_FLOAT_EQ(f.lightDirections[0][1], -1); // (a length of 1)
  EXPECT_FLOAT_EQ(f.lightDirections[1][0], 0.6f);
  EXPECT_FLOAT_EQ(f.lightDirections[1][2], 0.8f);
  EXPECT_FLOAT_EQ(f.lightColours[0][0], 0.2f);
  EXPECT_FLOAT_EQ(f.lightColours[0][1], 1);
  EXPECT_FLOAT_EQ(f.lightColours[2][0], 0); // (no third light)
  EXPECT_FLOAT_EQ(f.fogColour[1], 1);
  EXPECT_FLOAT_EQ(f.fogColour[2], 0.2f);
  EXPECT_FLOAT_EQ(f.fogDensity, 0.25f);
}

TEST(FrameUniformsTest, HaveTheViewTheyreSeenIn) {
  const View view({.eye = {1, 2, 5}}, {10, 20, 300, 200}, DepthRange::ZeroToOne);
  FrameUniforms f = FrameUniforms::of({});
  f.seenIn(view);
  for (int column = 0; column < 4; ++column)
    for (int row = 0; row < 4; ++row)
      EXPECT_EQ(f.viewProj[column * 4 + row], view.viewProj[column][row]);
  EXPECT_EQ(f.viewport[0], 300);
  EXPECT_EQ(f.viewport[1], 200);
}
