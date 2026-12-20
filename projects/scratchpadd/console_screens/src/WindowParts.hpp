// WindowParts.hpp - what the desktop's windows for a console app share
// (DesktopScreens.cpp's two screens, DockedWindow's own layout): their
// colours and sizes, a picture as a texture on a quad filling a view, a
// rectangle as a view, the window's line round a picture, where its
// layout is remembered, and a recording's frames. Inside console_screens
// only.
#pragma once

#include <ScratchPadd/ConsoleScreens/DesktopScreens.hpp>

#include <ScratchPadd/Scene/Desktop/Desktop.hpp>
#include <ScratchPadd/Scene/MeshData.hpp>
#include <ScratchPadd/Scene/Overlay.hpp>
#include <ScratchPadd/Scene/Scene.hpp>
#include <ScratchPadd/Storage/Folders.hpp>

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace ScratchPadd::ConsoleScreens {

using Clock = std::chrono::steady_clock;

// The window's colours: dark round the screens, a line round each (the
// small touch screen's lit while the mouse is over it: a click there
// swaps), and the swap button, lighter under the mouse, lighter still held
inline constexpr Scene::Colour kBorder{14, 15, 22};
inline constexpr Scene::Colour kScreenEdge{52, 56, 74};
inline constexpr Scene::Colour kClickable{110, 180, 250};
inline constexpr Scene::Colour kButton{36, 40, 56};
inline constexpr Scene::Colour kButtonUnderMouse{58, 64, 90};
inline constexpr Scene::Colour kButtonHeld{90, 100, 140};
inline constexpr Scene::Colour kButtonWords{215, 222, 240};
inline constexpr const char *kButtonLabel = "Swap  X";
// In points: the gap round and between things, the button's room round its
// words, and a screen's edge
inline constexpr float kMargin = 8, kButtonPadding = 8, kEdge = 1;
// The main screen's scale in a new window, in points (on a Retina screen
// twice that in pixels)
inline constexpr int kNewWindowScale = 2;
// A recording's frames: one every tenth of a second; stacked, each console
// pixel a square this many across
inline constexpr auto kFrameEvery = std::chrono::milliseconds(100);
inline constexpr int kStackedScale = 2;
// Every view in the window is seen by the same camera, its quad kDistance
// away filling it
inline constexpr float kDistance = 5, kFieldOfView = 60;

// A quad filling the camera's view at kDistance (or `distance`: further,
// behind what's nearer), its picture's top left at the view's, for a
// picture `aspect` times as wide as it's high; showing the picture's top
// `shown` of its height (its builder, which holds what its MeshData points
// to)
inline Scene::MeshBuilder quadFilling(float aspect, float distance = kDistance, float shown = 1) {
  const float tall = distance * std::tan(kFieldOfView / 2 * 3.14159265f / 180);
  const float wide = tall * aspect;
  Scene::MeshBuilder quad;
  quad.quad({-wide, -tall, kDistance - distance}, {wide, -tall, kDistance - distance},
            {wide, tall, kDistance - distance}, {-wide, tall, kDistance - distance},
            {255, 255, 255, 255}, {{{0, shown}, {1, shown}, {1, 0}, {0, 0}}});
  return quad;
}

// A rectangle of the window's pixels as a view: fractions of the window
inline Scene::Viewport viewOf(const Rect &rect, Size window) {
  const auto w = static_cast<float>(window.width), h = static_cast<float>(window.height);
  return {static_cast<float>(rect.x) / w, static_cast<float>(rect.y) / h,
          static_cast<float>(rect.width) / w, static_cast<float>(rect.height) / h};
}

// The layout's sizes, `pixelsPerPoint` window pixels to a point: the
// screens' own, and the margin and button's in points
inline LayoutSizes layoutSizes(Size top, Size touch, float pixelsPerPoint) {
  const auto pixels = [pixelsPerPoint](float points) {
    return static_cast<int>(std::lround(points * pixelsPerPoint));
  };
  return {.top = top,
          .touch = touch,
          .margin = pixels(kMargin),
          .button = {pixels(Scene::Overlay::textWidth(kButtonLabel) + 2 * kButtonPadding),
                     pixels(Scene::Overlay::lineHeight() + kButtonPadding)},
          .pixelsPerPoint = std::max(1, pixels(1))};
}

// The remembered file's path (none: nothing's remembered)
inline std::string rememberedPath(const Window &window) {
  return window.remember.empty() ? std::string()
                                 : Storage::Folders::forApp().files + window.remember;
}

// Whether a window at (left, top) has its title bar on one of the desktop's
// screens (a screen since unplugged leaves it nowhere to be seen)
inline bool onADesktopScreen(int left, int top) {
  int count = 0;
  GLFWmonitor **monitors = glfwGetMonitors(&count);
  for (int i = 0; i < count; ++i) {
    int x = 0, y = 0, width = 0, height = 0;
    glfwGetMonitorWorkarea(monitors[i], &x, &y, &width, &height);
    if (left >= x && top >= y && left < x + width && top < y + height)
      return true;
  }
  return false;
}

// The work area (the screen less its menu bar and Dock, in points) of the
// desktop's screen with (left, top) on it, else of its main screen (none:
// no screen)
inline std::optional<Size> workAreaAt(int left, int top) {
  int count = 0;
  GLFWmonitor **monitors = glfwGetMonitors(&count);
  std::optional<Size> main;
  for (int i = 0; i < count; ++i) {
    int x = 0, y = 0, width = 0, height = 0;
    glfwGetMonitorWorkarea(monitors[i], &x, &y, &width, &height);
    if (left >= x && top >= y && left < x + width && top < y + height)
      return Size{width, height};
    if (i == 0) // (glfwGetMonitors lists the main screen first)
      main = Size{width, height};
  }
  return main;
}

// A line `kEdge` points wide just outside `rect` (in points)
inline void edgeRound(Scene::Overlay &overlay, float x, float y, float w, float h,
                      Scene::Colour colour) {
  overlay.rectangle(x - kEdge, y - kEdge, w + 2 * kEdge, kEdge, colour);
  overlay.rectangle(x - kEdge, y + h, w + 2 * kEdge, kEdge, colour);
  overlay.rectangle(x - kEdge, y, kEdge, h, colour);
  overlay.rectangle(x + w, y, kEdge, h, colour);
}

// A console screen's picture, as a texture the window draws on a quad of
// its shape: sent again only when it's changed
struct ScreenPicture {
  Size size;
  std::vector<Scene::Colour> pixels;
  Scene::Texture texture;
  Scene::Mesh quad;
  Scene::Mesh cut; // (its top rows alone: topRows)
  int cutRows = 0;
  bool changed = false;
  bool hidden = false; // (a docked panel left out for now, until its next picture)

  // A black picture `size` big (in place of one another size)
  void make(Scene::Renderer &renderer, Size newSize) {
    if (texture)
      renderer.unload(texture);
    if (quad)
      renderer.unload(quad);
    if (cut)
      renderer.unload(cut);
    cut = {}, cutRows = 0;
    size = newSize;
    pixels.assign(static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height),
                  Scene::Colour{0, 0, 0});
    texture = renderer.load(Scene::TextureImage{size.width, size.height, pixels});
    Scene::Desktop::sampleNearest(renderer, texture);
    quad = renderer.load(
        quadFilling(static_cast<float>(size.width) / static_cast<float>(std::max(1, size.height)))
            .data());
    changed = false;
  }

  // The quad showing its top `rows` alone (a panel cut short at the
  // window's foot), made again only when that changes; all of them: quad
  const Scene::Mesh &topRows(Scene::Renderer &renderer, int rows) {
    if (rows >= size.height || rows <= 0)
      return quad;
    if (rows != cutRows) {
      if (cut)
        renderer.unload(cut);
      cut = renderer.load(quadFilling(static_cast<float>(size.width) / static_cast<float>(rows),
                                      kDistance,
                                      static_cast<float>(rows) / static_cast<float>(size.height))
                              .data());
      cutRows = rows;
    }
    return cut;
  }

  void sendIfChanged(Scene::Renderer &renderer) {
    if (changed)
      renderer.replace(texture, Scene::TextureImage{size.width, size.height, pixels});
    changed = false;
  }
};

// Keeps `kept` in `placed`'s remembered file, if it has one
void keepRemembered(const Window &placed, const RememberedWindow &kept);

// A recording's frame, `width` x `height` (RGB, rows from the top), written
// to `folder` as the PNG numbered `frame`
void writeFrame(const std::string &folder, int frame, int width, int height,
                const std::vector<unsigned char> &rgb);

// A frame of `renderer`'s, read back whole (into `frame`) and taken a pixel
// in each `width` x `height` points' square (a Retina screen's four: half
// its pixels across, for smaller files), as RGB rows from the top; none if
// it's smaller than that
std::vector<unsigned char> framePoints(const Scene::Renderer &renderer, int width, int height,
                                       Scene::Desktop::FramePixels &frame);

} // namespace ScratchPadd::ConsoleScreens
