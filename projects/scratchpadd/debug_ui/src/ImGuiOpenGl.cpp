#include "ImGuiBackend.hpp"

#include "imgui.h"
#include <GLFW/glfw3.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

namespace ScratchPadd::DebugUi::ImGuiBackend {

namespace {
// OpenGL's calls, ImGui's among them, go to the window whose context is
// current, and what ImGui draws with is in the one it was made in: so its
// own window's is asked for first, as another may have been drawn in since
void useWindow(Scene::Display &display) {
  if (glfwGetCurrentContext() != display.glfw())
    glfwMakeContextCurrent(display.glfw());
}
} // namespace

void start(Scene::Display &display) {
  useWindow(display);
  ImGui_ImplGlfw_InitForOpenGL(display.glfw(), true);
  ImGui_ImplOpenGL3_Init("#version 330");
}

void stop(Scene::Display &display) {
  useWindow(display);
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
}

void newFrame(Scene::Display &display) {
  useWindow(display);
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
}

void draw(Scene::Display &display) {
  useWindow(display);
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

} // namespace ScratchPadd::DebugUi::ImGuiBackend
