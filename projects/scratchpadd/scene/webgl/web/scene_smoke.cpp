// scene_smoke.cpp - the web backend's smoke: the full Scene::Renderer on a
// WebGL 2 context, the desktop's OpenGL backend's twin. It's the same renderer
// (scene/gl/src/Renderer.cpp), with GL's headers swapped for Emscripten's gl3.h
// and its shaders' version line for GLSL ES 3.00 (scene/gl/src/GLBackend.hpp),
// and the window's hooks a WebGL 2 context's (src/Window.cpp, no GLFW).
//
// It opens the web's Display (a WebGL 2 context on the page's "canvas"), builds
// the renderer -- which compiles its three shaders as GLSL ES 3.00 -- and draws
// one frame to it. One frame, no loop: the main loop (requestAnimationFrame) is
// a later item; this proves the backend compiles, links and runs a frame on the
// web. A pixel read back (preserveDrawingBuffer keeps it, src/Window.cpp) proves
// a frame drew, as the demo's minimal web/main.cpp does; the JS side reads the
// exports (Emscripten 7.0.1 has no Module.ccall, so they're called directly).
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

// How many frames the smoke has drawn. A raw C export the JS side reads
// (Emscripten 7.0.1 has no Module.ccall, so the JS calls the exported function
// directly). C linkage gives a clean export name (Module._scene_smoke_frame_
// count); a C++ name would be mangled.
extern "C" EMSCRIPTEN_KEEPALIVE int scene_smoke_frame_count() { return g_frame; }

// Whether a frame drew: read back one pixel of the default framebuffer and
// report whether it's non-black. preserveDrawingBuffer (src/Window.cpp) keeps it
// available, so this is deterministic under the headless SwiftShader the smoke
// runs on (no dependence on the browser's compositing)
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
    return 1;  // the context couldn't be made: src/Window.cpp says why
  Renderer renderer(display);  // compiles the shaders as GLSL ES 3.00
  // One frame; the main loop is a later item, so just draw one
  drawFrame(renderer);
  return 0;
}
