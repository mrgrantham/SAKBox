// The Metal backend leaves nothing autoreleased for its caller's pool, which
// a C++ app hasn't got: what's autoreleased with no pool in place is never
// released. The Objective-C runtime says so of each such object while
// OBJC_DEBUG_MISSING_POOLS is YES (the BUILD target sets it), and this test,
// with no pool of its own, reads what it says while every part of the
// backend is used.
#include <ExpectedCapabilities/ExpectedCapabilities.hpp>
#include <ScratchPadd/Scene/Desktop/Desktop.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Primitives.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <Metal/Metal.hpp>

#include <gtest/gtest.h>

#include <pthread.h>

#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace ScratchPadd::Scene;

namespace {

// What the runtime says is leaked for want of a pool on this thread while
// `use` runs, a line an object (Metal's own threads leak some of theirs, and
// aren't the backend's to mend). An object of the test's own is leaked after
// it: said, it shows the runtime is listening, and it has the runtime say what
// it was still holding back (an object a call has just returned, until the
// next).
std::vector<std::string> leakedBy(const std::function<void()> &use) {
  std::ostringstream thisThread;
  thisThread << "MISSING POOLS: (" << static_cast<const void *>(pthread_self()) << ")";
  testing::internal::CaptureStderr();
  use();
  MTL::TextureDescriptor::alloc()->init()->autorelease();
  std::istringstream said(testing::internal::GetCapturedStderr());
  std::vector<std::string> leaked;
  for (std::string line; std::getline(said, line);)
    if (line.find(thisThread.str()) != std::string::npos)
      leaked.push_back(line);
  if (leaked.empty())
    return {"the runtime isn't listening"};
  leaked.pop_back(); // (the test's own)
  return leaked;
}
const std::vector<std::string> kNothing;

const char *kVertexShader = R"(#version 330 core
layout(location = 0) in vec3 position;
void main() { gl_Position = vec4(position, 1.0); })";
const char *kFragmentShader = R"(#version 330 core
uniform float iTime;
out vec4 colour;
void main() { colour = vec4(iTime, 0.0, 0.0, 1.0); })";

} // namespace

TEST(AutoreleasePoolsTest, TheBackendLeavesNothingForItsCallersPool) {
  // (a first display, to have Cocoa started: until then the runtime has a pool
  // of its own on this thread, and says nothing)
  const Display first(320, 240, "AutoreleasePools_test", false);
  if (!first.isOpen())
    SKIP_OR_FAIL_WITHOUT("display", "no window to draw in: " + first.error());
  leakedBy([] {});
  ASSERT_EQ(leakedBy([] {}), kNothing);

  std::unique_ptr<Display> display;
  EXPECT_EQ(leakedBy([&] {
              display = std::make_unique<Display>(320, 240, "AutoreleasePools_test", false);
            }),
            kNothing);
  ASSERT_TRUE(display->isOpen()) << display->error();
  std::unique_ptr<Renderer> renderer;
  EXPECT_EQ(leakedBy([&] { renderer = std::make_unique<Renderer>(*display); }), kNothing);

  Mesh box;
  Texture texture;
  const std::vector<Colour> pixels(16 * 16, Colour{255, 0, 0});
  EXPECT_EQ(leakedBy([&] {
              box = renderer->load(MeshBuilder().box({}, {1, 1, 1}).data());
              texture = renderer->load(TextureImage{16, 16, pixels});
              Desktop::sampleNearest(*renderer, texture);
              renderer->replace(texture, TextureImage{16, 16, pixels});
            }),
            kNothing);

  // A frame of everything a frame can have, with each kind of outline
  const Camera camera{.eye = {0, 0, 5}};
  for (const Outline::Style style : {Outline::Style::Hull, Outline::Style::ScreenSpace}) {
    Environment environment;
    environment.outline.style = style;
    EXPECT_EQ(leakedBy([&] {
                renderer->beginFrame(camera, environment);
                renderer->draw(box, Transform::identity(), {.texture = texture, .outline = true});
                renderer->draw(box, Transform::identity(), {.alpha = 15});
                renderer->draw(box, Transform::identity(), {.wireframe = true});
                renderer->beginView(camera, {0, 0, 0.5f, 0.5f});
                const std::vector<Vector3> ends{{0, 0, 0}, {1, 1, 1}};
                renderer->drawLines(ends, {255, 255, 255});
                renderer->overlay().textCentred(20, 20, "words", {255, 255, 255});
                renderer->endFrame();
                Desktop::readPixel(*renderer, 5, 5);
              }),
              kNothing);
  }

  std::unique_ptr<Desktop::ShaderPanel> panel;
  EXPECT_EQ(leakedBy([&] {
              const MeshBuilder quad = MeshBuilder().quad({-1, -1, 0}, {1, -1, 0}, {1, 1, 0},
                                                          {-1, 1, 0}, {255, 255, 255, 255});
              panel = std::make_unique<Desktop::ShaderPanel>(64, 64, kVertexShader, kFragmentShader,
                                                             quad.data());
              panel->render(0.5f, 0, 0, false, {255, 255, 255});
            }),
            kNothing);
  EXPECT_TRUE(panel->ok()) << panel->error();

  EXPECT_EQ(leakedBy([&] {
              panel.reset();
              renderer->unload(texture);
              renderer->unload(box);
              renderer.reset();
              display.reset();
            }),
            kNothing);
}
