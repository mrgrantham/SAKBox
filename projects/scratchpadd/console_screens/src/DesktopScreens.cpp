// DesktopScreens.cpp - a console's two screens as two windows on a desktop
// (DesktopScreens.hpp).
#include <ScratchPadd/ConsoleScreens/DesktopScreens.hpp>

#include <ScratchPadd/Scene/Desktop/Desktop.hpp>
#include <ScratchPadd/Scene/MeshData.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <GLFW/glfw3.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace ScratchPadd::ConsoleScreens {

namespace {
// The windows, for the calls that aren't a window's own (main thread only)
Windows gPlaced;
Scene::Display *gStage = nullptr;
Scene::Display *gTouchPanel = nullptr;
const Scene::Renderer *gStageRenderer = nullptr;
// The touch panel's picture as last given (a recording's lower half)
const std::vector<Scene::Colour> *gTouchPixels = nullptr;
int gTouchWidth = 0, gTouchHeight = 0;
// A recording's frames: how many so far, and when the next is due
int gFrames = 0;
std::chrono::steady_clock::time_point gNextFrame{};
constexpr auto kFrameEvery = std::chrono::milliseconds(100);

bool recording() { return !gPlaced.record.empty(); }

// Both screens as one frame, the touch panel under the stage in the middle
// (as a 3DS has them), written to the recording's folder
void recordFrame() {
  if (!gStage || !gStageRenderer)
    return;
  const int width = gStage->width(), stageHeight = gStage->height();
  const int height = stageHeight + gTouchHeight;
  std::vector<unsigned char> rgb(static_cast<std::size_t>(width * height) * 3, 12);
  const auto put = [&](int x, int y, Scene::Colour c) {
    unsigned char *at = rgb.data() + (static_cast<std::size_t>(y) * width + x) * 3;
    at[0] = c.r;
    at[1] = c.g;
    at[2] = c.b;
  };
  for (int y = 0; y < stageHeight; ++y)
    for (int x = 0; x < width; ++x)
      put(x, y,
          Scene::Desktop::readPixel(*gStageRenderer, static_cast<float>(x) + 0.5f,
                                    static_cast<float>(y) + 0.5f));
  if (gTouchPixels) {
    const int left = (width - gTouchWidth) / 2;
    for (int y = 0; y < gTouchHeight; ++y)
      for (int x = 0; x < gTouchWidth && left + x < width; ++x)
        put(left + x, stageHeight + y,
            (*gTouchPixels)[static_cast<std::size_t>(y * gTouchWidth + x)]);
  }
  char name[32];
  std::snprintf(name, sizeof(name), "/frame%05d.png", gFrames++);
  stbi_write_png((gPlaced.record + name).c_str(), width, height, 3, rgb.data(), width * 3);
}
// (the title bar's height on a Mac, so the touch panel's window sits just
// under the stage's)
constexpr int kTitleBar = 28;

bool focused(const Scene::Display *display) {
  return display && display->glfw() && glfwGetWindowAttrib(display->glfw(), GLFW_FOCUSED);
}
} // namespace

void placeWindows(Windows windows) { gPlaced = std::move(windows); }

void openStage(std::optional<Scene::Display> &stage, int width, int height) {
  stage.emplace(width, height, gPlaced.title, !recording()); // (hidden, recording: read back)
  gStage = &*stage;
  if (stage->glfw())
    glfwSetWindowPos(stage->glfw(), gPlaced.left, gPlaced.top);
}

void watchStage(const Scene::Renderer &renderer) { gStageRenderer = &renderer; }

std::optional<Input::Keyboard> keyboard() {
  const Scene::Display *withKeys = focused(gTouchPanel) ? gTouchPanel : gStage;
  if (!withKeys)
    return std::nullopt;
  return withKeys->keyboard();
}

bool keepRunning() {
  if (recording() && std::chrono::steady_clock::now() >= gNextFrame) {
    gNextFrame = std::chrono::steady_clock::now() + kFrameEvery;
    recordFrame();
  }
  bool open = true;
  for (Scene::Display *window : {gStage, gTouchPanel})
    if (window) {
      window->pollEvents();
      open = open && window->isOpen();
    }
  return open;
}

// The touch panel's window: a Display of the picture's size, showing it as a
// texture on a quad that fills the view, sent again when it changes
struct BottomScreen::Window {
  int width, height;
  Scene::Display display;
  Scene::Renderer renderer;
  std::vector<Scene::Colour> pixels;
  Scene::Texture texture;
  Scene::Mesh quad;

  Window(int width, int height)
      : width(width), height(height), display(width, height, gPlaced.title + ": touch panel"),
        renderer(display),
        pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
    texture =
        renderer.load(Scene::TextureImage{.width = width, .height = height, .pixels = pixels});
    // (the camera's view at the quad's distance: kDistance away, 60
    // degrees high)
    const float tall = kDistance * std::tan(3.14159265f / 6);
    const float wide = tall * static_cast<float>(width) / static_cast<float>(height);
    quad = renderer.load(Scene::MeshBuilder()
                             .quad({-wide, -tall, 0}, {wide, -tall, 0}, {wide, tall, 0},
                                   {-wide, tall, 0}, {255, 255, 255, 255},
                                   {{{0, 1}, {1, 1}, {1, 0}, {0, 0}}})
                             .data());
    if (display.glfw())
      glfwSetWindowPos(display.glfw(), gPlaced.left + (400 - width) / 2,
                       gPlaced.top + 240 + kTitleBar);
  }

  void show() {
    renderer.replace(texture,
                     Scene::TextureImage{.width = width, .height = height, .pixels = pixels});
    renderer.beginFrame(Scene::Camera{.eye = {0, 0, kDistance}, .fieldOfView = 60}, {});
    renderer.draw(quad, Scene::Transform::identity(),
                  {.shading = Scene::Material::Shading::Unlit, .texture = texture});
    renderer.endFrame();
  }

  static constexpr float kDistance = 5;
};

BottomScreen::BottomScreen() = default;
BottomScreen::~BottomScreen() {
  if (window_ && gTouchPanel == &window_->display) {
    gTouchPanel = nullptr;
    gTouchPixels = nullptr;
  }
}

void BottomScreen::present(int width, int height, const Scene::Colour *pixels, int fromRow,
                           int toRow) {
  if (!window_) {
    window_ = std::make_unique<Window>(width, height);
    gTouchPanel = &window_->display;
    gTouchPixels = &window_->pixels;
    gTouchWidth = width;
    gTouchHeight = height;
  }
  toRow = toRow < 0 || toRow > height ? height : toRow;
  fromRow = std::max(fromRow, 0);
  const auto row = static_cast<std::size_t>(width);
  std::copy(pixels + static_cast<std::size_t>(fromRow) * row,
            pixels + static_cast<std::size_t>(toRow) * row,
            window_->pixels.begin() + static_cast<std::ptrdiff_t>(fromRow) * width);
  window_->show();
}

Input::Touch BottomScreen::touched(Input::Touch pads) const {
  if (!window_ || !window_->display.mouseDown(Scene::MouseButton::Left))
    return pads;
  // (the window's points are the picture's pixels)
  const float x = window_->display.cursorX(), y = window_->display.cursorY();
  if (x < 0 || y < 0 || x >= static_cast<float>(window_->width) ||
      y >= static_cast<float>(window_->height))
    return pads;
  return {.down = true, .x = static_cast<std::int16_t>(x), .y = static_cast<std::int16_t>(y)};
}

} // namespace ScratchPadd::ConsoleScreens
