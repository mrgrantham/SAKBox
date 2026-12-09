// DesktopScreens.cpp - a console's two screens in one window on a desktop
// (DesktopScreens.hpp). The stage is drawn into a hidden Display; after
// each of its frames its pixels are read back, and the window draws both
// screens: each picture a texture on a quad filling a view at its place in
// the layout (ScreenLayout.hpp), sampled nearest-neighbour so its pixels
// stay sharp squares at a whole-number scale (Gregory, Game Engine
// Architecture 12.7.2: a full-screen quad mapped with the unfiltered
// scene's texture); the edges and the swap button drawn over them (12.8:
// overlays, quads in screen space).
#include <ScratchPadd/ConsoleScreens/DesktopScreens.hpp>

#include <ScratchPadd/Scene/Desktop/Desktop.hpp>
#include <ScratchPadd/Scene/MeshData.hpp>
#include <ScratchPadd/Scene/Overlay.hpp>
#include <ScratchPadd/Scene/Scene.hpp>
#include <ScratchPadd/Storage/Files.hpp>
#include <ScratchPadd/Storage/Folders.hpp>

#include <GLFW/glfw3.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

namespace ScratchPadd::ConsoleScreens {

namespace {

using Clock = std::chrono::steady_clock;

// The window's colours: dark round the screens, a line round each (the
// small touch screen's lit while the mouse is over it: a click there
// swaps), and the swap button, lighter under the mouse, lighter still held
constexpr Scene::Colour kBorder{14, 15, 22};
constexpr Scene::Colour kScreenEdge{52, 56, 74};
constexpr Scene::Colour kClickable{110, 180, 250};
constexpr Scene::Colour kButton{36, 40, 56};
constexpr Scene::Colour kButtonUnderMouse{58, 64, 90};
constexpr Scene::Colour kButtonHeld{90, 100, 140};
constexpr Scene::Colour kButtonWords{215, 222, 240};
constexpr const char *kButtonLabel = "Swap  X";
// In points: the gap round and between things, the button's room round its
// words, and a screen's edge
constexpr float kMargin = 8, kButtonPadding = 8, kEdge = 1;
// The main screen's scale in a new window, in points (on a Retina screen
// twice that in pixels)
constexpr int kNewWindowScale = 2;
// A recording's frames: one every tenth of a second; stacked, each console
// pixel a square this many across
constexpr auto kFrameEvery = std::chrono::milliseconds(100);
constexpr int kStackedScale = 2;
// Every view in the window is seen by the same camera, its quad kDistance
// away filling it
constexpr float kDistance = 5, kFieldOfView = 60;

// A quad filling the camera's view at kDistance, its picture's top left at
// the view's, for a picture `aspect` times as wide as it's high (its
// builder, which holds what its MeshData points to)
Scene::MeshBuilder quadFilling(float aspect) {
  const float tall = kDistance * std::tan(kFieldOfView / 2 * 3.14159265f / 180);
  const float wide = tall * aspect;
  Scene::MeshBuilder quad;
  quad.quad({-wide, -tall, 0}, {wide, -tall, 0}, {wide, tall, 0}, {-wide, tall, 0},
            {255, 255, 255, 255}, {{{0, 1}, {1, 1}, {1, 0}, {0, 0}}});
  return quad;
}

// A rectangle of the window's pixels as a view: fractions of the window
Scene::Viewport viewOf(const Rect &rect, Size window) {
  const auto w = static_cast<float>(window.width), h = static_cast<float>(window.height);
  return {static_cast<float>(rect.x) / w, static_cast<float>(rect.y) / h,
          static_cast<float>(rect.width) / w, static_cast<float>(rect.height) / h};
}

// The layout's sizes, `pixelsPerPoint` window pixels to a point: the
// screens' own, and the margin and button's in points
LayoutSizes layoutSizes(Size top, Size touch, float pixelsPerPoint) {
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
std::string rememberedPath(const Window &window) {
  return window.remember.empty() ? std::string()
                                 : Storage::Folders::forApp().files + window.remember;
}

// Whether a window at (left, top) has its title bar on one of the desktop's
// screens (a screen since unplugged leaves it nowhere to be seen)
bool onADesktopScreen(int left, int top) {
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

// A line `kEdge` points wide just outside `rect` (in points)
void edgeRound(Scene::Overlay &overlay, float x, float y, float w, float h, Scene::Colour colour) {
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
  bool changed = false;

  // A black picture `size` big (in place of one another size)
  void make(Scene::Renderer &renderer, Size newSize) {
    if (texture)
      renderer.unload(texture);
    if (quad)
      renderer.unload(quad);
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

  void sendIfChanged(Scene::Renderer &renderer) {
    if (changed)
      renderer.replace(texture, Scene::TextureImage{size.width, size.height, pixels});
    changed = false;
  }
};

// The one window: both screens, the swap button, the keys and the mouse
class OneWindow {
public:
  OneWindow(const Window &placed, Size stage)
      : placed_(placed), choice_(placed.screens),
        display_(newSize(placed, stage).width, newSize(placed, stage).height, placed.title,
                 placed.record.empty()), // (hidden, recording: read back)
        renderer_(display_) {
    top_.make(renderer_, stage);
    touch_.make(renderer_, LayoutSizes{}.touch); // (until its first picture)
    if (GLFWwindow *window = display_.glfw()) {
      if (onADesktopScreen(placed.left, placed.top))
        glfwSetWindowPos(window, placed.left, placed.top);
      // (never smaller than the screens at their own size)
      const Size least = smallest(stage);
      glfwSetWindowSizeLimits(window, least.width, least.height, GLFW_DONT_CARE, GLFW_DONT_CARE);
    }
  }
  ~OneWindow() {
    remember();
    if (pointing_)
      glfwDestroyCursor(pointing_);
  }
  OneWindow(const OneWindow &) = delete;
  OneWindow &operator=(const OneWindow &) = delete;

  bool isOpen() const { return display_.isOpen(); }

  // The keys and the mouse, once a frame: X, V and C change how the screens
  // are shown; the mouse swaps them or touches the touch screen
  void follow() {
    display_.pollEvents();
    if (display_.keyPressed(Scene::keyFor('X')))
      choice_.swap();
    if (display_.keyPressed(Scene::keyFor('V')))
      choice_.toggleSideBySide();
    if (display_.keyPressed(Scene::keyFor('C')))
      choice_.toggleSmallHidden();
    layOutAgain();
    const Point mouse = mouseAt();
    touched_ = mouse_.follow(display_.mouseDown(Scene::MouseButton::Left), mouse.x, mouse.y,
                             layout_, choice_);
    layOutAgain(); // (a click may have swapped them)
    showPointerFor(whatAPressDoes(layout_, choice_, mouse.x, mouse.y));
  }

  // The keys down, for the app: not X, V and C, which are the window's
  Input::Keyboard keyboard() const {
    Input::Keyboard keys = display_.keyboard();
    for (const Input::Key windows : {Input::Key::X, Input::Key::V, Input::Key::C})
      keys.set(windows, false);
    return keys;
  }

  std::optional<Point> touched() const { return touched_; }

  // The mouse for the app: over the stage (at its pixel), and its buttons
  Pointer pointer() const {
    const Point mouse = mouseAt();
    Pointer pointer{.left = display_.mouseDown(Scene::MouseButton::Left),
                    .right = display_.mouseDown(Scene::MouseButton::Right)};
    if (const std::optional<Point> at = pixelOn(layout_.top, layout_.topScale, mouse.x, mouse.y)) {
      pointer.onStage = true;
      pointer.x = static_cast<float>(at->x);
      pointer.y = static_cast<float>(at->y);
    }
    return pointer;
  }

  // The touch screen's picture, rows `fromRow` to before `toRow` changed
  void touchPicture(int width, int height, const Scene::Colour *pixels, int fromRow, int toRow) {
    if (touch_.size != Size{width, height}) {
      touch_.make(renderer_, {width, height});
      fromRow = 0, toRow = height;
    }
    const auto row = static_cast<std::size_t>(width);
    std::copy(pixels + static_cast<std::size_t>(fromRow) * row,
              pixels + static_cast<std::size_t>(toRow) * row,
              touch_.pixels.begin() + static_cast<std::ptrdiff_t>(fromRow) * width);
    touch_.changed = true;
  }

  // After each of the stage's frames: its pixels read back, the window
  // drawn, and a recording's frame written when one's due
  void showStage(const Scene::Renderer &stage) {
    readStage(stage);
    draw();
    if (!placed_.record.empty() && Clock::now() >= nextFrame_) {
      nextFrame_ = Clock::now() + kFrameEvery;
      if (placed_.recordAs == Recorded::Stacked)
        recordStacked();
      else
        recordFrame();
    }
  }

private:
  // The window's size for a new window (points): as asked, or the main
  // screen at kNewWindowScale
  static Size newSize(const Window &placed, Size stage) {
    if (placed.width > 0 && placed.height > 0)
      return {placed.width, placed.height};
    return windowFor(kNewWindowScale, layoutSizes(stage, LayoutSizes{}.touch, 1), placed.screens);
  }

  // The least window either arrangement needs at scale 1 (points)
  static Size smallest(Size stage) {
    const LayoutSizes sizes = layoutSizes(stage, LayoutSizes{}.touch, 1);
    const Size big = windowFor(1, sizes, {});
    const Size side = windowFor(1, sizes, {.arrangement = Arrangement::SideBySide});
    return {std::max(big.width, side.width), std::max(big.height, side.height)};
  }

  float pixelsPerPoint() const {
    return display_.width() > 0
               ? static_cast<float>(display_.pixelWidth()) / static_cast<float>(display_.width())
               : 1.0f;
  }
  Size windowPixels() const { return {display_.pixelWidth(), display_.pixelHeight()}; }

  void layOutAgain() {
    layout_ =
        layOut(windowPixels(), layoutSizes(top_.size, touch_.size, pixelsPerPoint()), choice_);
  }

  // The mouse, in the window's pixels
  Point mouseAt() const {
    const float scale = pixelsPerPoint();
    return {static_cast<int>(display_.cursorX() * scale),
            static_cast<int>(display_.cursorY() * scale)};
  }

  // A pointing hand over what a click swaps (the button, the small touch
  // screen), the arrow elsewhere
  void showPointerFor(Press press) {
    const bool pointing = press == Press::Swap;
    if (pointing == pointingShown_ || !display_.glfw())
      return;
    if (!pointing_)
      pointing_ = glfwCreateStandardCursor(GLFW_POINTING_HAND_CURSOR);
    glfwSetCursor(display_.glfw(), pointing ? pointing_ : nullptr);
    pointingShown_ = pointing;
  }

  // The stage's last frame at its own size, each pixel the average of the
  // window pixels under it (a Retina screen's four)
  void readStage(const Scene::Renderer &stage) {
    Scene::Desktop::readFrame(stage, stageFrame_);
    const Size size = top_.size;
    if (stageFrame_.width < size.width || stageFrame_.height < size.height)
      return;
    const int per = stageFrame_.width / size.width;
    for (int y = 0; y < size.height; ++y)
      for (int x = 0; x < size.width; ++x) {
        int r = 0, g = 0, b = 0;
        for (int dy = 0; dy < per; ++dy)
          for (int dx = 0; dx < per; ++dx) {
            const Scene::Colour &c =
                stageFrame_.pixels[static_cast<std::size_t>(y * per + dy) * stageFrame_.width +
                                   static_cast<std::size_t>(x * per + dx)];
            r += c.r;
            g += c.g;
            b += c.b;
          }
        const int n = per * per;
        top_.pixels[static_cast<std::size_t>(y) * size.width + x] = {
            static_cast<std::uint8_t>(r / n), static_cast<std::uint8_t>(g / n),
            static_cast<std::uint8_t>(b / n)};
      }
    top_.changed = true;
  }

  void draw() {
    layOutAgain();
    top_.sendIfChanged(renderer_);
    touch_.sendIfChanged(renderer_);
    const Scene::Camera camera{.eye = {0, 0, kDistance}, .fieldOfView = kFieldOfView};
    renderer_.beginFrame(camera, Scene::Environment{.background = kBorder});
    for (const Screen screen : {Screen::Top, Screen::Touch}) {
      const Rect &rect = layout_.rectOf(screen);
      if (rect.empty())
        continue;
      const ScreenPicture &picture = screen == Screen::Top ? top_ : touch_;
      renderer_.beginView(camera, viewOf(rect, windowPixels()));
      renderer_.draw(picture.quad, Scene::Transform::identity(),
                     {.shading = Scene::Material::Shading::Unlit, .texture = picture.texture});
    }
    drawEdgesAndButton(renderer_.overlay());
    renderer_.endFrame();
  }

  // Over the screens (the overlay's in points): a line round each, and the
  // swap button
  void drawEdgesAndButton(Scene::Overlay &overlay) const {
    const float points = 1 / pixelsPerPoint();
    const Point mouse = mouseAt();
    const bool swapsHere = whatAPressDoes(layout_, choice_, mouse.x, mouse.y) == Press::Swap;
    for (const Screen screen : {Screen::Top, Screen::Touch}) {
      const Rect &rect = layout_.rectOf(screen);
      if (rect.empty())
        continue;
      const bool clickable =
          swapsHere && screen == Screen::Touch && rect.contains(mouse.x, mouse.y);
      edgeRound(overlay, static_cast<float>(rect.x) * points, static_cast<float>(rect.y) * points,
                static_cast<float>(rect.width) * points, static_cast<float>(rect.height) * points,
                clickable ? kClickable : kScreenEdge);
    }
    const Rect &button = layout_.swapButton;
    if (button.empty())
      return;
    const bool underMouse = button.contains(mouse.x, mouse.y);
    const bool held = underMouse && display_.mouseDown(Scene::MouseButton::Left);
    const float x = static_cast<float>(button.x) * points,
                y = static_cast<float>(button.y) * points;
    const float w = static_cast<float>(button.width) * points;
    const float h = static_cast<float>(button.height) * points;
    overlay.rectangle(x, y, w, h, held ? kButtonHeld : underMouse ? kButtonUnderMouse : kButton);
    overlay.textCentred(x + w / 2, y + h / 2, kButtonLabel, kButtonWords);
  }

  // How the screens are shown and the window's size and place, kept for the
  // next run (not a recording's, whose window was never seen)
  void remember() const {
    const std::string path = rememberedPath(placed_);
    if (path.empty() || !placed_.record.empty() || !display_.glfw())
      return;
    RememberedWindow kept{.screens = choice_, .size = Size{display_.width(), display_.height()}};
    Point at;
    glfwGetWindowPos(display_.glfw(), &at.x, &at.y);
    kept.at = at;
    const std::string text = toText(kept);
    std::string error;
    if (!Storage::saveFile(path, {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()},
                           error))
      std::fprintf(stderr, "The window's layout wasn't kept: %s\n", error.c_str());
  }

  // The two screens stacked as a 3DS has them, the touch screen centred under
  // the top one, each console pixel kStackedScale across, as a PNG
  void recordStacked() {
    const int width = std::max(top_.size.width, touch_.size.width) * kStackedScale;
    const int height = (top_.size.height + touch_.size.height) * kStackedScale;
    std::vector<unsigned char> rgb(static_cast<std::size_t>(width) * height * 3);
    for (std::size_t i = 0; i < rgb.size(); i += 3) {
      rgb[i] = kBorder.r;
      rgb[i + 1] = kBorder.g;
      rgb[i + 2] = kBorder.b;
    }
    const auto put = [&](const ScreenPicture &picture, int left, int top) {
      for (int y = 0; y < picture.size.height * kStackedScale; ++y)
        for (int x = 0; x < picture.size.width * kStackedScale; ++x) {
          const Scene::Colour &c =
              picture.pixels[static_cast<std::size_t>(y / kStackedScale) * picture.size.width +
                             static_cast<std::size_t>(x / kStackedScale)];
          unsigned char *at = &rgb[(static_cast<std::size_t>(top + y) * width + left + x) * 3];
          at[0] = c.r;
          at[1] = c.g;
          at[2] = c.b;
        }
    };
    put(top_, (width - top_.size.width * kStackedScale) / 2, 0);
    put(touch_, (width - touch_.size.width * kStackedScale) / 2, top_.size.height * kStackedScale);
    writeFrame(width, height, rgb);
  }

  void writeFrame(int width, int height, const std::vector<unsigned char> &rgb) {
    char name[32];
    std::snprintf(name, sizeof(name), "/frame%05d.png", frames_++);
    stbi_write_png((placed_.record + name).c_str(), width, height, 3, rgb.data(), width * 3);
  }

  // The window's frame, at its size in points (whole console pixels: each
  // is a whole number of points from scale 2 on a Retina screen), as a PNG
  void recordFrame() {
    Scene::Desktop::readFrame(renderer_, windowFrame_);
    const int width = display_.width(), height = display_.height();
    if (width <= 0 || height <= 0 || windowFrame_.width < width)
      return;
    const int per = windowFrame_.width / width;
    std::vector<unsigned char> rgb(static_cast<std::size_t>(width) * height * 3);
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) {
        const Scene::Colour &c =
            windowFrame_.pixels[static_cast<std::size_t>(y * per) * windowFrame_.width +
                                static_cast<std::size_t>(x * per)];
        unsigned char *at = &rgb[(static_cast<std::size_t>(y) * width + x) * 3];
        at[0] = c.r;
        at[1] = c.g;
        at[2] = c.b;
      }
    writeFrame(width, height, rgb);
  }

  Window placed_;
  ScreenChoice choice_;
  Scene::Display display_;
  Scene::Renderer renderer_;
  ScreenPicture top_, touch_;
  Layout layout_;
  MouseAsStylus mouse_;
  std::optional<Point> touched_;
  GLFWcursor *pointing_ = nullptr;
  bool pointingShown_ = false;
  Scene::Desktop::FramePixels stageFrame_, windowFrame_;
  int frames_ = 0;
  Clock::time_point nextFrame_{};
};

// What the calls that aren't a window's own share (main thread only): the
// window as placed, the stage and its renderer, and the one window
Window gPlaced;
Scene::Display *gStage = nullptr;
const Scene::Renderer *gStageRenderer = nullptr;
std::unique_ptr<OneWindow> gWindow;

} // namespace

void placeWindow(Window window) { gPlaced = std::move(window); }

Window remembered(Window window) {
  const std::string path = rememberedPath(window);
  const std::optional<Storage::Bytes> bytes = path.empty() ? std::nullopt : Storage::loadFile(path);
  if (!bytes)
    return window;
  RememberedWindow before{.screens = window.screens};
  if (window.width > 0 && window.height > 0)
    before.size = Size{window.width, window.height};
  const RememberedWindow kept = fromText(
      std::string_view(reinterpret_cast<const char *>(bytes->data()), bytes->size()), before);
  window.screens = kept.screens;
  if (kept.size) {
    window.width = kept.size->width;
    window.height = kept.size->height;
  }
  if (kept.at) {
    window.left = kept.at->x;
    window.top = kept.at->y;
  }
  return window;
}

void openStage(std::optional<Scene::Display> &stage, int width, int height) {
  stage.emplace(width, height, gPlaced.title, false); // (hidden: read back)
  gStage = &*stage;
  gWindow = std::make_unique<OneWindow>(gPlaced, Size{width, height});
  // (each of its frames shown in the window as soon as it's drawn: the
  // startup splash's too, which draws frames without asking keepRunning)
  stage->afterEachFrame([] {
    if (gWindow && gStageRenderer)
      gWindow->showStage(*gStageRenderer);
  });
}

void watchStage(const Scene::Renderer &renderer) { gStageRenderer = &renderer; }

std::optional<Input::Keyboard> keyboard() {
  if (!gWindow)
    return std::nullopt;
  return gWindow->keyboard();
}

std::optional<Pointer> pointer() {
  if (!gWindow)
    return std::nullopt;
  return gWindow->pointer();
}

bool keepRunning() {
  if (!gWindow)
    return gStage && gStage->isOpen();
  if (gStage)
    gStage->pollEvents();
  gWindow->follow();
  return gWindow->isOpen();
}

BottomScreen::~BottomScreen() { gWindow.reset(); }

void BottomScreen::present(int width, int height, const Scene::Colour *pixels, int fromRow,
                           int toRow) {
  toRow = toRow < 0 || toRow > height ? height : toRow;
  fromRow = std::clamp(fromRow, 0, toRow);
  if (gWindow)
    gWindow->touchPicture(width, height, pixels, fromRow, toRow);
}

Input::Touch BottomScreen::touched(Input::Touch pads) const {
  const std::optional<Point> at = gWindow ? gWindow->touched() : std::nullopt;
  if (!at)
    return pads;
  return {
      .down = true, .x = static_cast<std::int16_t>(at->x), .y = static_cast<std::int16_t>(at->y)};
}

} // namespace ScratchPadd::ConsoleScreens
