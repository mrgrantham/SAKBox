// main.cpp - the web's entry: a minimal WebGL 2 proof. It creates a WebGL 2
// context on the page's canvas, clears a frame to a cycling colour each tick,
// and runs the main loop with emscripten_set_main_loop. The frame count is
// exported so the smoke test can read it (it proves frames are being drawn in
// the browser). The scene's full WebGL backend (a mirror of scene/gl) plugs
// into drawFrame where this clear stands in.
#include <GL/gl.h>
#include <emscripten.h>
#include <emscripten/html5_webgl.h>

#include <cstdio>

namespace {

int g_frame = 0;
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE g_ctx = 0;

// One frame: clear to a colour that cycles with the frame number, so two
// successive frames differ (the smoke test reads a pixel and checks it
// moves). The full backend draws the scene here.
void drawFrame() {
  glClearColor(((float)((g_frame >> 4) & 0xF)) / 15.0f, 0.2f, 0.8f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  g_frame++;
}

} // namespace

// How many frames the main loop has drawn. The smoke test reads it as a raw C
// export (Emscripten 7.0.1 has no Module.ccall, so the JS side calls the
// exported function directly). C linkage gives a clean export name
// (Module._web_frame_count); a C++ name would be mangled (__Z15web_frame_countv).
extern "C" EMSCRIPTEN_KEEPALIVE int web_frame_count() { return g_frame; }

// Whether a glClear actually landed on the canvas: read back one pixel of the
// default framebuffer and report whether it is non-black. -sGL_TESTING=1 keeps
// the drawing buffer available for readback, so this is deterministic under the
// headless SwiftShader the smoke test runs on (no dependence on browser
// compositing). The smoke test asserts this is non-zero, i.e. a frame drew.
extern "C" EMSCRIPTEN_KEEPALIVE int web_pixel_nonzero() {
  GLubyte px[4] = {0, 0, 0, 0};
  glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
  return (px[0] || px[1] || px[2]) ? 1 : 0;
}

int main() {
  // A WebGL 2 context on the page's "canvas" element. No auto-context: 7.0.1
  // creates and makes it current explicitly.
  EmscriptenWebGLContextAttributes attrs;
  emscripten_webgl_init_context_attributes(&attrs);
  attrs.majorVersion = 2;
  attrs.minorVersion = 0;
  // Keep the drawing buffer so a pixel can be read back (the smoke test's
  // "a frame drew" assertion); also what GL_TESTING relies on.
  attrs.preserveDrawingBuffer = 1;
  g_ctx = emscripten_webgl_create_context("canvas", &attrs);
  if (g_ctx == 0) {
    printf("web: no WebGL 2 context\n");
    return 1;
  }
  emscripten_webgl_make_context_current(g_ctx);
  glViewport(0, 0, 640, 480);

  // The main loop: each tick draws a frame. A frame rate of 0 makes Emscripten
  // drive it off requestAnimationFrame (the browser's compositor) -- the smooth
  // path, and why the page's JavaScript can poll between frames; forever, so the
  // loop keeps running after main returns.
  emscripten_set_main_loop(drawFrame, 0, 1);
  return 0;
}
