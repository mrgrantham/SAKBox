// ImGuiWeb.cpp - Dear ImGui's GL renderer on the web (Emscripten), without
// GLFW. It is the web's twin of src/ImGuiOpenGl.cpp: the same four functions the
// backend contract (ImGuiBackend.hpp) declares, and the same GL renderer
// (imgui_impl_opengl3), but with GLFW's platform half dropped -- the web's
// window is a WebGL 2 context on the page's canvas (scene/webgl/src/Window.cpp),
// not a GLFW window, and the frame is driven by Emscripten's main loop
// (emscripten_set_main_loop), not a GLFW poll.
//
// The GL renderer is reused as-is: imgui's opengl3 backend auto-detects
// Emscripten (on __EMSCRIPTEN__ it pulls GL from Emscripten's gl2ext.h, so the
// scene's WebGL 2 context is the one it draws through, and no GL loader is needed
// -- Emscripten links a GL call to its JS glue). The context is current on the
// main thread (the scene's window made it), so start and newFrame need only the
// renderer. A full window for any system (DisplayPadd, built on this Ui) can
// render over the scene this way.
#include "ImGuiBackend.hpp"

#include "imgui.h"
#include <imgui_impl_opengl3.h>

namespace ScratchPadd::DebugUi::ImGuiBackend {

// The GL renderer, started without a GLFW window: nullptr picks imgui's
// auto-detected GLSL version on Emscripten (#version 100, which a WebGL 2
// context renders); the desktop's "#version 330" is not valid GLSL there.
void start(Scene::Display &) {
  ImGui_ImplOpenGL3_Init(nullptr);
}

void stop() {
  ImGui_ImplOpenGL3_Shutdown();
}

// Before ImGui::NewFrame: start the renderer's frame. No GLFW newFrame -- the
// frame's timing is Emscripten's main loop, and the window's poll is the DOM's
// (a later item feeds it). The desktop's newFrame (ImGuiOpenGl.cpp) sets ImGui's
// display size from the window through GLFW's newFrame; the web has no GLFW, so
// it takes the display's size here -- its twin of that set -- so ImGui lays out
// and clips its windows to the canvas (a zero size would clip them to nothing).
void newFrame(Scene::Display &display) {
  ImGui_ImplOpenGL3_NewFrame();
  ImGui::GetIO().DisplaySize = ImVec2(display.width(), display.height());
}

// ImGui's draw data, rendered over the frame (in Display::present's last
// drawings), the same as on the desktop.
void draw(Scene::Display &) { ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); }

} // namespace ScratchPadd::DebugUi::ImGuiBackend
