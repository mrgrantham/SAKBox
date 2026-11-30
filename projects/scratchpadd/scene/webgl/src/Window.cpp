// The WebGL 2 backend's part of a Display (WindowBackend.hpp): the same five
// hooks the desktop's OpenGL backend defines (scene/gl/src/Window.cpp), but for
// the web. Instead of a GLFW window, a WebGL 2 context on the page's "canvas"
// element, made current when the window opens, and a frame committed to the
// canvas to show it. The window has no desktop input yet (a later item feeds the
// keyboard and mouse from the DOM), so its hooks don't touch GLFW.
#include <emscripten/html5_webgl.h>

#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Desktop/WindowBackend.hpp>

namespace ScratchPadd::Scene::WindowBackend {

const std::string kName = "WebGL 2";

// The one WebGL 2 context the page keeps; made in attach and current after. A
// page has one canvas, so one context (as the demo's web/main.cpp proves).
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = 0;

// No GLFW on the web: nothing to do before it starts
void beforeGlfwStarts() {}

// No GLFW hints: a WebGL 2 context has no window hints to ask for
void hint() {}

// Makes a WebGL 2 context on the page's "canvas", makes it current, and sizes
// its viewport. The canvas is the page's, by its id (tools/web/launcher.html)
std::string attach(Display &display) {
  EmscriptenWebGLContextAttributes attrs;
  emscripten_webgl_init_context_attributes(&attrs);
  attrs.majorVersion = 2;
  attrs.minorVersion = 0;
  // Keep the drawing buffer, so a pixel can be read back (the smoke test's "a
  // frame drew" check); also what GL_TESTING relies on under the headless
  // SwiftShader the smoke runs on
  attrs.preserveDrawingBuffer = 1;
  // Antialiasing on the web: the renderer's glEnable(GL_MULTISAMPLE) is a
  // desktop-only state (WebGL 2 has none), so AA is asked for on the context
  // instead, the web's twin of that enable
  attrs.antialias = 1;
  context = emscripten_webgl_create_context("canvas", &attrs);
  if (context == 0)
    return "no WebGL 2 context on 'canvas'";
  if (emscripten_webgl_make_context_current(context) != EMSCRIPTEN_RESULT_SUCCESS)
    return "WebGL 2 context couldn't be made current";
  // The renderer sizes its viewport every frame (beginFrame), so attach leaves
  // it to the renderer; here it only makes the context
  return "";
}

// Shows the frame: commit the canvas to the screen. The renderer has drawn into
// the default framebuffer; this presents it
void show(Display &) {
  emscripten_webgl_commit_frame();
}

} // namespace ScratchPadd::Scene::WindowBackend
