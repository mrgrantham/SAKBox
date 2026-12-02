// main.cpp - the web's entry: the full Scene::Renderer on a WebGL 2 context, the
// desktop's OpenGL backend's twin, driven by Emscripten's main loop off
// requestAnimationFrame. It opens the web's Display (a WebGL 2 context on the
// page's "canvas", scene/webgl/src/Window.cpp), builds the renderer -- which
// compiles its three shaders as GLSL ES 3.00 (scene/gl/src/GLBackend.hpp, the
// renderer shared with the desktop's OpenGL backend) -- and, each tick, draws a
// frame: beginFrame (clears it to the environment's background, the camera
// seeing it) and the overlay's text, then endFrame (which, through the web's
// Display::present and WindowBackend::show, commits it to the canvas with
// emscripten_webgl_commit_frame). The frame count is exported so the smoke test
// can read it (it proves frames keep being drawn in the browser); a pixel read
// back proves a frame landed. Each frame also reads the DOM-driven pad (the
// input/src/PlatformWeb.cpp snapshot, written by the page's keydown / pointer
// handlers) and shows it, so a keydown on the page drives a button that lands in
// the scene -- the driven end the smoke asserts on (web_pad_active).
#include <ScratchPadd/Input/Devices.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <GL/gl.h>
#include <emscripten.h>

#include <cstdint>
#include <cstdio>

namespace {

using ScratchPadd::Input::Kind;
using ScratchPadd::Input::readPlatformPad;
using ScratchPadd::Scene::Camera;
using ScratchPadd::Scene::Colour;
using ScratchPadd::Scene::Display;
using ScratchPadd::Scene::Environment;
using ScratchPadd::Scene::Renderer;

// How many frames the main loop has drawn. The smoke test reads it as a raw C
// export (Emscripten 7.0.1 has no Module.ccall, so the JS side calls the
// exported function directly). C linkage gives a clean export name
// (Module._web_frame_count); a C++ name would be mangled (__Z15web_frame_countv).
int g_frame = 0;

// The renderer the loop draws with. It is reached from the loop's tick, which
// Emscripten drives *after* main returns, so the renderer outlives main: a page
// lives until it's closed, and static gives the renderer that lifetime without a
// heap to manage. main binds it; drawFrame draws through it.
Renderer *g_renderer = nullptr;

// Whether a pad is active this frame, and the buttons the DOM has held: the
// "driven end" of the smoke. The page's keydown / pointer handlers write the
// snapshot (input/src/PlatformWeb.cpp's webSet* setters, reached by name because
// they're extern "C"), and each frame the renderer reads it back as a Gamepad
// (readPlatformPad) and shows it in the overlay. web_pad_active is the C export
// the smoke asserts on: a keydown on the page drives a button, and it lands.
int g_pad_active = 0;
std::uint32_t g_pad_held = 0;

// One frame: clear to the environment's background and draw the overlay's text,
// then commit it to the canvas. The loop's tick calls this; the renderer's
// endFrame presents it through the web's window (scene/webgl/src/Window.cpp,
// emscripten_webgl_commit_frame).
void drawFrame() {
  Camera camera;
  Environment environment;
  environment.background = Colour::fromUnit(0.1f, 0.2f, 0.8f);
  g_renderer->beginFrame(camera, environment);

  // Read the DOM-driven pad this frame and show it: the input the page drove is
  // observable in the scene, not just that frames draw. The chain is page
  // handler -> webSetButton -> the snapshot -> readPlatformPad() -> here.
  const ScratchPadd::Input::Gamepad pad = readPlatformPad();
  g_pad_active = (pad.kind != Kind::None) ? 1 : 0;
  g_pad_held = pad.held;
  g_renderer->overlay().text(10, 10, "WebGL 2", {});
  char padLine[64];
  std::snprintf(padLine, sizeof(padLine), "pad active=%d  held=%u", g_pad_active, g_pad_held);
  g_renderer->overlay().text(10, 32, padLine, {});
  g_renderer->endFrame();
  ++g_frame;
}

} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE int web_frame_count() { return g_frame; }

// Whether a pad is active now (a button the DOM has held, this frame). The smoke
// dispatches a keydown on the page and asserts this goes to 1: the input the
// page drove reached the scene.
extern "C" EMSCRIPTEN_KEEPALIVE int web_pad_active() { return g_pad_active; }

// Whether a frame landed: read back one pixel of the default framebuffer and
// report whether it's non-black. The renderer's endFrame keeps the drawing
// buffer (preserveDrawingBuffer, scene/webgl/src/Window.cpp), so the last
// committed frame is readable under the headless SwiftShader the smoke test runs
// on (no dependence on the browser's compositing). The smoke test asserts this
// is non-zero, i.e. a frame drew.
extern "C" EMSCRIPTEN_KEEPALIVE int web_pixel_nonzero() {
  GLubyte px[4] = {0, 0, 0, 0};
  glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
  return (px[0] || px[1] || px[2]) ? 1 : 0;
}

int main() {
  // The display and the renderer the main loop draws with: a page lives until it
  // is closed, and Emscripten drives the loop off requestAnimationFrame, after
  // main returns -- so static gives them that lifetime, the renderer's ending
  // before the display's.
  static Display display(640, 480, "ScratchPadd web", true);
  if (!display.isOpen()) {
    printf("web: no WebGL 2 context on 'canvas'\n");
    return 1;
  }
  static Renderer renderer(display);  // compiles its shaders as GLSL ES 3.00
  g_renderer = &renderer;

  // The main loop: each tick draws a frame. A frame rate of 0 makes Emscripten
  // drive it off requestAnimationFrame (the browser's compositor) -- the smooth
  // path, and why the page's JavaScript can poll between frames; forever, so the
  // loop keeps running after main returns.
  emscripten_set_main_loop(drawFrame, 0, 1);
  return 0;
}
