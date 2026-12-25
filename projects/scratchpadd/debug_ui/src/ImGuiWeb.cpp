// ImGuiWeb.cpp - Dear ImGui's GL renderer on the web (Emscripten), without
// GLFW: the web's window is a WebGL 2 context on the page's canvas, not a GLFW
// window. In place of GLFW's platform half, each frame gives ImGui the page's
// keyboard and mouse from the page's snapshot (input's WebSnapshot.hpp).
#include "ImGuiBackend.hpp"

#include <ScratchPadd/Input/WebSnapshot.hpp>

#include "imgui.h"
#include <emscripten.h>
#include <imgui_impl_opengl3.h>

#include <array>
#include <cstddef>

namespace ScratchPadd::DebugUi::ImGuiBackend {

namespace {

// What the page's input was at the last frame, so ImGui is told only what
// changed (it takes input as events)
Input::Keyboard lastKeys;
std::array<bool, 3> lastButtons{};
double lastSeconds = 0;

ImGuiKey imguiKey(Input::Key key) {
  using Input::Key;
  const int k = static_cast<int>(key);
  if (key <= Key::Z)
    return static_cast<ImGuiKey>(ImGuiKey_A + k);
  if (key <= Key::Digit9)
    return static_cast<ImGuiKey>(ImGuiKey_0 + (k - static_cast<int>(Key::Digit0)));
  switch (key) {
  case Key::Space:
    return ImGuiKey_Space;
  case Key::Enter:
    return ImGuiKey_Enter;
  case Key::Tab:
    return ImGuiKey_Tab;
  case Key::Escape:
    return ImGuiKey_Escape;
  case Key::Backspace:
    return ImGuiKey_Backspace;
  case Key::Left:
    return ImGuiKey_LeftArrow;
  case Key::Right:
    return ImGuiKey_RightArrow;
  case Key::Up:
    return ImGuiKey_UpArrow;
  case Key::Down:
    return ImGuiKey_DownArrow;
  case Key::LeftShift:
    return ImGuiKey_LeftShift;
  case Key::RightShift:
    return ImGuiKey_RightShift;
  case Key::LeftAlt:
    return ImGuiKey_LeftAlt;
  case Key::RightAlt:
    return ImGuiKey_RightAlt;
  case Key::LeftControl:
    return ImGuiKey_LeftCtrl;
  case Key::RightControl:
    return ImGuiKey_RightCtrl;
  default:
    return ImGuiKey_None;
  }
}

// The character a key types, or 0 (the snapshot has keys, not text, so this
// covers letters, digits and space)
unsigned int characterOf(Input::Key key, bool shift) {
  using Input::Key;
  const int k = static_cast<int>(key);
  if (key <= Key::Z)
    return static_cast<unsigned int>((shift ? 'A' : 'a') + k);
  if (key <= Key::Digit9)
    return static_cast<unsigned int>('0' + (k - static_cast<int>(Key::Digit0)));
  return key == Key::Space ? ' ' : 0;
}

// The page's keys, mouse and time since the last frame, as ImGui's events
void feedInput(ImGuiIO &io) {
  using Input::Key;
  const Input::WebSnapshot &page = Input::webSnapshot();
  const Input::Keyboard keys = page.keyboard();
  const double seconds = emscripten_get_now() / 1000.0;
  io.DeltaTime = lastSeconds > 0 && seconds > lastSeconds
                     ? static_cast<float>(seconds - lastSeconds)
                     : 1.0f / 60.0f;
  lastSeconds = seconds;

  io.AddMousePosEvent(keys.cursorX, keys.cursorY);
  for (std::size_t b = 0; b < lastButtons.size(); b++) {
    const bool down = page.mouseButtonDown(static_cast<int>(b));
    if (down != lastButtons[b])
      io.AddMouseButtonEvent(static_cast<int>(b), down); // (ImGui's numbers are ours)
    lastButtons[b] = down;
  }

  const bool shift = keys.isDown(Key::LeftShift) || keys.isDown(Key::RightShift);
  io.AddKeyEvent(ImGuiMod_Shift, shift);
  io.AddKeyEvent(ImGuiMod_Ctrl, keys.isDown(Key::LeftControl) || keys.isDown(Key::RightControl));
  io.AddKeyEvent(ImGuiMod_Alt, keys.isDown(Key::LeftAlt) || keys.isDown(Key::RightAlt));
  for (std::size_t k = 0; k < Input::kKeys; k++) {
    const auto key = static_cast<Key>(k);
    const bool down = keys.isDown(key);
    if (down == lastKeys.isDown(key))
      continue;
    io.AddKeyEvent(imguiKey(key), down);
    if (down && characterOf(key, shift) != 0)
      io.AddInputCharacter(characterOf(key, shift));
  }
  lastKeys = keys;
}

} // namespace

// The GL renderer, started without a GLFW window: nullptr picks imgui's GLSL
// version for Emscripten, as the desktop's "#version 330" isn't valid there
void start(Scene::Display &) { ImGui_ImplOpenGL3_Init(nullptr); }

void stop(Scene::Display &) { ImGui_ImplOpenGL3_Shutdown(); }

// The display's size (GLFW's newFrame sets it on the desktop) and the page's
// input, before ImGui::NewFrame
void newFrame(Scene::Display &display) {
  ImGui_ImplOpenGL3_NewFrame();
  ImGuiIO &io = ImGui::GetIO();
  io.DisplaySize =
      ImVec2(static_cast<float>(display.width()), static_cast<float>(display.height()));
  feedInput(io);
}

void draw(Scene::Display &) { ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); }

} // namespace ScratchPadd::DebugUi::ImGuiBackend
