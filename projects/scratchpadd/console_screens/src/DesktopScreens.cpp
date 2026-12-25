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

#include "DockedWindow.hpp"
#include "WindowParts.hpp"

#include <ScratchPadd/Storage/Files.hpp>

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

// The one window: both screens, the swap button, the keys and the mouse
class OneWindow {
public:
  // Its window, opened first: one that couldn't open (its error() says why)
  // has nothing to draw in
  static std::unique_ptr<Scene::Display> open(const Window &placed, Size stage) {
    const Size size = newSize(placed, stage);
    return std::make_unique<Scene::Display>(
        size.width, size.height, placed.title,
        placed.record.empty()); // (hidden, recording: read back)
  }

  // `opened`: open
  OneWindow(const Window &placed, Size stage, std::unique_ptr<Scene::Display> opened)
      : placed_(placed), choice_(placed.screens), opened_(std::move(opened)), display_(*opened_),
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
    // (a press since the last frame counts as down for this one: a
    // trackpad's tap can go down and up between two)
    touched_ = mouse_.follow(display_.mouseDown(Scene::MouseButton::Left) ||
                                 display_.mousePressed(Scene::MouseButton::Left),
                             mouse.x, mouse.y, layout_, choice_);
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
                    .right = display_.mouseDown(Scene::MouseButton::Right) ||
                             display_.mousePressed(Scene::MouseButton::Right),
                    .wheel = display_.scrolled()};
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
    if (!placed_.record.empty() || !display_.glfw())
      return;
    Point at;
    glfwGetWindowPos(display_.glfw(), &at.x, &at.y);
    keepRemembered(placed_, {.layout = WindowLayout::TwoScreens,
                             .uiSize = placed_.uiSize,
                             .screens = choice_,
                             .size = Size{display_.width(), display_.height()},
                             .at = at});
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
    writeFrame(placed_.record, frames_++, width, height, rgb);
  }

  // The window's frame, at its size in points (whole console pixels: each
  // is a whole number of points from scale 2 on a Retina screen), as a PNG
  void recordFrame() {
    const int width = display_.width(), height = display_.height();
    const std::vector<unsigned char> rgb = framePoints(renderer_, width, height, windowFrame_);
    if (!rgb.empty())
      writeFrame(placed_.record, frames_++, width, height, rgb);
  }

  Window placed_;
  ScreenChoice choice_;
  std::unique_ptr<Scene::Display> opened_;
  Scene::Display &display_; // (it)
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
// window as placed, the stage and its renderer, and the window showing it:
// the two screens' one window, or the app's own layout (DockedWindow)
Window gPlaced;
Scene::Display *gStage = nullptr;
Scene::Renderer *gStageRenderer = nullptr;
std::unique_ptr<OneWindow> gWindow;
std::unique_ptr<DockedWindow> gDocked;
std::string gStageError;

// The window can't open: says why, and leaves nothing half open
void noWindow(std::optional<Scene::Display> &stage, std::string why) {
  std::fprintf(stderr, "No window: %s\n", why.c_str());
  gStageError = std::move(why);
  stage.reset();
}

} // namespace

void keepRemembered(const Window &placed, const RememberedWindow &kept) {
  const std::string path = rememberedPath(placed);
  if (path.empty())
    return;
  const std::string text = toText(kept);
  std::string error;
  if (!Storage::saveFile(path, {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()},
                         error))
    std::fprintf(stderr, "The window's layout wasn't kept: %s\n", error.c_str());
}

void writeFrame(const std::string &folder, int frame, int width, int height,
                const std::vector<unsigned char> &rgb) {
  char name[32];
  std::snprintf(name, sizeof(name), "/frame%05d.png", frame);
  stbi_write_png((folder + name).c_str(), width, height, 3, rgb.data(), width * 3);
}

std::vector<unsigned char> framePoints(const Scene::Renderer &renderer, int width, int height,
                                       Scene::Desktop::FramePixels &frame) {
  Scene::Desktop::readFrame(renderer, frame);
  if (width <= 0 || height <= 0 || frame.width < width || frame.height < height)
    return {};
  const int per = frame.width / width;
  std::vector<unsigned char> rgb(static_cast<std::size_t>(width) * height * 3);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const Scene::Colour &c = frame.pixels[static_cast<std::size_t>(y * per) * frame.width +
                                            static_cast<std::size_t>(x * per)];
      unsigned char *at = &rgb[(static_cast<std::size_t>(y) * width + x) * 3];
      at[0] = c.r;
      at[1] = c.g;
      at[2] = c.b;
    }
  return rgb;
}

void placeWindow(Window window) { gPlaced = std::move(window); }

Window remembered(Window window) {
  const std::string path = rememberedPath(window);
  const std::optional<Storage::Bytes> bytes = path.empty() ? std::nullopt : Storage::loadFile(path);
  if (!bytes)
    return window;
  RememberedWindow before{
      .layout = window.layout, .uiSize = window.uiSize, .screens = window.screens};
  if (window.width > 0 && window.height > 0)
    before.size = Size{window.width, window.height};
  const RememberedWindow kept = fromText(
      std::string_view(reinterpret_cast<const char *>(bytes->data()), bytes->size()), before);
  window.layout = kept.layout;
  window.uiSize = kept.uiSize;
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
  gStageError.clear();
  if (gPlaced.layout == WindowLayout::Desktop) {
    // (the stage is the window itself, the panels docked over it; hidden
    // while recording, its frames read back)
    const Size size = DockedWindow::newSize(gPlaced);
    stage.emplace(size.width, size.height, gPlaced.title, gPlaced.record.empty());
    if (!stage->isOpen())
      return noWindow(stage, stage->error());
    gStage = &*stage;
    gDocked = std::make_unique<DockedWindow>(gPlaced, *stage);
    stage->afterEachFrame([] {
      if (gDocked)
        gDocked->frameEnded();
    });
    return;
  }
  stage.emplace(width, height, gPlaced.title, false); // (hidden: read back)
  if (!stage->isOpen())
    return noWindow(stage, stage->error());
  std::unique_ptr<Scene::Display> window = OneWindow::open(gPlaced, {width, height});
  if (!window->isOpen())
    return noWindow(stage, window->error());
  gStage = &*stage;
  gWindow = std::make_unique<OneWindow>(gPlaced, Size{width, height}, std::move(window));
  // (each of its frames shown in the window as soon as it's drawn: the
  // startup splash's too, which draws frames without asking keepRunning)
  stage->afterEachFrame([] {
    if (gWindow && gStageRenderer)
      gWindow->showStage(*gStageRenderer);
  });
}

const std::string &stageError() { return gStageError; }

void watchStage(Scene::Renderer &renderer) {
  gStageRenderer = &renderer;
  if (gDocked)
    gDocked->attach(renderer);
}

StageArea stageArea(int width, int height) {
  if (gDocked)
    return gDocked->area();
  return {.width = width, .height = height};
}

void endStageFrame(Scene::Renderer &renderer) {
  if (gDocked)
    gDocked->drawDock(renderer);
  renderer.endFrame();
}

bool docksPanels() { return gDocked != nullptr; }

void presentPanel(int panel, int width, int height, const Scene::Colour *pixels) {
  if (gDocked && panel >= 1)
    gDocked->panelPicture(panel, width, height, pixels);
}

void hidePanel(int panel) {
  if (gDocked)
    gDocked->panelHidden(panel);
}

void touchOverStage(bool over) {
  if (gDocked)
    gDocked->touchOverBoard(over);
}

std::optional<Input::Keyboard> keyboard() {
  if (gDocked)
    return gDocked->keyboard();
  if (!gWindow)
    return std::nullopt;
  return gWindow->keyboard();
}

std::optional<Pointer> pointer() {
  if (gDocked)
    return gDocked->pointer();
  if (!gWindow)
    return std::nullopt;
  return gWindow->pointer();
}

bool keepRunning() {
  if (gStage)
    gStage->pollEvents();
  if (gDocked) {
    gDocked->follow();
    return gStage->isOpen();
  }
  if (!gWindow)
    return gStage && gStage->isOpen();
  gWindow->follow();
  return gWindow->isOpen();
}

BottomScreen::~BottomScreen() {
  gWindow.reset();
  gDocked.reset();
}

void BottomScreen::present(int width, int height, const Scene::Colour *pixels, int fromRow,
                           int toRow) {
  toRow = toRow < 0 || toRow > height ? height : toRow;
  fromRow = std::clamp(fromRow, 0, toRow);
  if (gWindow)
    gWindow->touchPicture(width, height, pixels, fromRow, toRow);
  if (gDocked)
    gDocked->touchPicture(width, height, pixels, fromRow, toRow);
}

Input::Touch BottomScreen::touched(Input::Touch pads) const {
  const std::optional<Point> at = gDocked   ? gDocked->touched()
                                  : gWindow ? gWindow->touched()
                                            : std::nullopt;
  if (!at)
    return pads;
  return {
      .down = true, .x = static_cast<std::int16_t>(at->x), .y = static_cast<std::int16_t>(at->y)};
}

} // namespace ScratchPadd::ConsoleScreens
