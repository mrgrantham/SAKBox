// scene_smoke.cpp - the WebGL 2 backend on its own: opens the web's Display,
// builds the Scene::Renderer (compiling its shaders as GLSL ES 3.00) and draws
// one frame, so the backend is checked without the demo. The exports report
// the frame and a pixel read back.
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <GL/gl.h>
#include <emscripten.h>

namespace {

int g_frame = 0;

// One frame: clear to the environment's background and draw the overlay's text,
// then commit it to the canvas (the renderer's endFrame, through the web's
// present, WindowBackend::show and emscripten_webgl_commit_frame)
void drawFrame(ScratchPadd::Scene::Renderer &renderer) {
  using ScratchPadd::Scene::Camera;
  using ScratchPadd::Scene::Environment;
  Camera camera;
  Environment environment;
  environment.background = ScratchPadd::Scene::Colour::fromUnit(0.1f, 0.2f, 0.8f);
  renderer.beginFrame(camera, environment);
  renderer.overlay().text(10, 10, "WebGL 2", {});
  renderer.endFrame();
  ++g_frame;
}

} // namespace

// How many frames it drew (a C name, Module._scene_smoke_frame_count, for the
// page to call)
extern "C" EMSCRIPTEN_KEEPALIVE int scene_smoke_frame_count() { return g_frame; }

// Whether a frame drew: a pixel read back isn't black (the canvas keeps its
// drawing buffer, src/Window.cpp, so this works headless)
extern "C" EMSCRIPTEN_KEEPALIVE int scene_smoke_pixel_nonzero() {
  GLubyte px[4] = {0, 0, 0, 0};
  glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
  return (px[0] || px[1] || px[2]) ? 1 : 0;
}

int main() {
  using ScratchPadd::Scene::Display;
  using ScratchPadd::Scene::Renderer;
  Display display(640, 480, "WebGL 2 scene", true);
  if (!display.isOpen())
    return 1;                 // the context couldn't be made: src/Window.cpp says why
  Renderer renderer(display); // compiles the shaders as GLSL ES 3.00
  drawFrame(renderer);
  return 0;
}
