// DockedWindow.cpp - a console app's own layout in a desktop window
// (DockedWindow.hpp)
#include "DockedWindow.hpp"

namespace ScratchPadd::ConsoleScreens {

namespace {

// The folded dock's tab: its words, and the room round them (points)
constexpr const char *kTabLabel = "Panels";
constexpr float kTabPadding = 8;
// The least window (points): the board and a panel beside it, folded
constexpr Size kLeast{640, 400};

} // namespace

Size DockedWindow::newSize(const Window &placed) {
  if (placed.width > 0 && placed.height > 0)
    return {placed.width, placed.height};
  return newWindowSize(1);
}

DockedWindow::DockedWindow(const Window &placed, Scene::Display &stage)
    : placed_(placed), uiSize_(placed.uiSize.value_or(1)), stage_(stage) {
  if (GLFWwindow *window = stage_.glfw()) {
    if (onADesktopScreen(placed.left, placed.top))
      glfwSetWindowPos(window, placed.left, placed.top);
    glfwSetWindowSizeLimits(window, kLeast.width, kLeast.height, GLFW_DONT_CARE, GLFW_DONT_CARE);
    // No UI size chosen: by the screen it opens on (not a recording's, the
    // same every time), a new window made that size's
    if (!placed.uiSize && placed.record.empty())
      if (const std::optional<Size> screen = workAreaAt(placed.left, placed.top))
        uiSize_ = uiSizeFor(*screen);
    if (uiSize_ != 1 && (placed.width <= 0 || placed.height <= 0)) {
      const Size size = newWindowSize(uiSize_);
      glfwSetWindowSize(window, size.width, size.height);
    }
  }
  layOutAgain();
}

DockedWindow::~DockedWindow() {
  remember();
  if (pointing_)
    glfwDestroyCursor(pointing_);
}

DockPlan DockedWindow::plan() const {
  std::vector<Size> panels{touch_.size.width > 0 ? touch_.size : LayoutSizes{}.touch};
  for (const ScreenPicture &panel : more_)
    panels.push_back(panel.hidden ? Size{} : panel.size);
  return {.panels = panels,
          .uiSize = uiSize_,
          .margin = static_cast<int>(kMargin),
          .tab = {static_cast<int>(Scene::Overlay::textWidth(kTabLabel) + 2 * kTabPadding),
                  static_cast<int>(Scene::Overlay::lineHeight() + kTabPadding)},
          // (the board folded: the whole window, the tab over its corner)
          .cornerKept =
              cornerKeptOn(placed_.cornerKept, placed_.cornerGrowsPast, stage_.width() / uiSize_) *
              uiSize_,
          .touchOverBoard = overBoard_};
}

void DockedWindow::layOutAgain() {
  layout_ = dockIn({stage_.width(), stage_.height()}, plan(), open_);
}

void DockedWindow::attach(Scene::Renderer &renderer) {
  renderer_ = &renderer;
  touch_.make(renderer, LayoutSizes{}.touch); // (until its first picture)
  // (far behind the panels, and wide enough to fill any dock)
  backdrop_ = renderer.load(quadFilling(100, 2 * kDistance).data());
  layOutAgain();
}

void DockedWindow::follow() {
  layOutAgain();
  const auto x = static_cast<int>(stage_.cursorX()), y = static_cast<int>(stage_.cursorY());
  // (a press since the last frame counts as down for this one: a trackpad's
  // tap can go down and up between two)
  const bool down =
      stage_.mouseDown(Scene::MouseButton::Left) || stage_.mousePressed(Scene::MouseButton::Left);
  const std::optional<int> panel = panelAt(layout_, x, y);
  if (!down) {
    held_ = Held::Nothing;
  } else if (held_ == Held::Nothing) {
    if (layout_.tab.contains(x, y)) {
      open_ = !open_;
      held_ = Held::Other;
      layOutAgain();
    } else if (panel == 0) {
      held_ = Held::Touching;
    } else {
      held_ = layout_.board.contains(x, y) ? Held::Board : Held::Other;
    }
  }
  touched_.reset();
  const Rect &touchRect = layout_.panels.empty() ? Rect{} : layout_.panels[0];
  if (held_ == Held::Touching)
    touched_ = pixelOn(touchRect, uiSize_, x, y);
  // The board's pointer, in the UI size's units from its top left (none
  // while recording: the window's hidden, the mouse elsewhere)
  const int ui = uiSize_;
  pointer_ = {.onStage = layout_.board.contains(x, y) && !panel && stage_.visible(),
              .x = static_cast<float>(x - layout_.board.x) / static_cast<float>(ui),
              .y = static_cast<float>(y - layout_.board.y) / static_cast<float>(ui),
              .left = down && held_ == Held::Board,
              .right = stage_.mouseDown(Scene::MouseButton::Right) ||
                       stage_.mousePressed(Scene::MouseButton::Right),
              .wheel = stage_.scrolled()};
  // (a pointing hand over the tab)
  const bool pointing = layout_.tab.contains(x, y);
  if (pointing != pointingShown_ && stage_.glfw()) {
    if (!pointing_)
      pointing_ = glfwCreateStandardCursor(GLFW_POINTING_HAND_CURSOR);
    glfwSetCursor(stage_.glfw(), pointing ? pointing_ : nullptr);
    pointingShown_ = pointing;
  }
}

StageArea DockedWindow::area() const {
  const int ui = uiSize_;
  return {.width = layout_.board.width / ui,
          .height = layout_.board.height / ui,
          .scale = ui,
          .view = viewOf(layout_.board, {stage_.width(), stage_.height()})};
}

void DockedWindow::touchPicture(int width, int height, const Scene::Colour *pixels, int fromRow,
                                int toRow) {
  if (!renderer_)
    return;
  if (touch_.size != Size{width, height}) {
    touch_.make(*renderer_, {width, height});
    fromRow = 0, toRow = height;
  }
  const auto row = static_cast<std::size_t>(width);
  std::copy(pixels + static_cast<std::size_t>(fromRow) * row,
            pixels + static_cast<std::size_t>(toRow) * row,
            touch_.pixels.begin() + static_cast<std::ptrdiff_t>(fromRow) * width);
  // (sent now, between the stage's frames: a texture replaced while a
  // frame's drawn waits for that frame, which waits for it)
  touch_.changed = true;
  touch_.sendIfChanged(*renderer_);
}

void DockedWindow::panelPicture(int panel, int width, int height, const Scene::Colour *pixels) {
  if (!renderer_ || panel < 1)
    return;
  if (more_.size() < static_cast<std::size_t>(panel))
    more_.resize(static_cast<std::size_t>(panel));
  ScreenPicture &picture = more_[static_cast<std::size_t>(panel - 1)];
  if (picture.size != Size{width, height})
    picture.make(*renderer_, {width, height});
  std::copy(pixels, pixels + static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
            picture.pixels.begin());
  picture.changed = true;
  picture.hidden = false;
  picture.sendIfChanged(*renderer_);
}

void DockedWindow::panelHidden(int panel) {
  if (panel >= 1 && static_cast<std::size_t>(panel) <= more_.size())
    more_[static_cast<std::size_t>(panel - 1)].hidden = true;
}

void DockedWindow::drawDock(Scene::Renderer &renderer) {
  layOutAgain();
  const Size window{stage_.width(), stage_.height()};
  // (its near plane just short of the panels' quads: a view drawn over
  // another shares its depth, so a panel over the board would be hidden
  // where the board's 3D is nearer its own camera; this near, it never is)
  const Scene::Camera camera{
      .eye = {0, 0, kDistance}, .fieldOfView = kFieldOfView, .nearPlane = 0.99f * kDistance};
  // The dock's ground, right of the board (none while folded away)
  const Rect dock{layout_.board.width, 0, window.width - layout_.board.width, window.height};
  if (!dock.empty()) {
    renderer.beginView(camera, viewOf(dock, window));
    renderer.draw(backdrop_, Scene::Transform::identity(),
                  {.shading = Scene::Material::Shading::Unlit, .colour = kBorder});
  }
  Scene::Overlay &overlay = renderer.overlay();
  // Each panel's picture where the layout puts it, the touch screen's first
  for (std::size_t i = 0; i < layout_.panels.size(); ++i) {
    const Rect &panel = layout_.panels[i];
    ScreenPicture &picture = i == 0 ? touch_ : more_[i - 1];
    if (panel.empty() || !picture.texture)
      continue;
    renderer.beginView(camera, viewOf(panel, window));
    renderer.draw(picture.topRows(renderer, panel.height / uiSize_), Scene::Transform::identity(),
                  {.shading = Scene::Material::Shading::Unlit, .texture = picture.texture});
    edgeRound(overlay, static_cast<float>(panel.x), static_cast<float>(panel.y),
              static_cast<float>(panel.width), static_cast<float>(panel.height), kScreenEdge);
  }
  if (!layout_.tab.empty()) {
    const Rect &tab = layout_.tab;
    const bool under =
        tab.contains(static_cast<int>(stage_.cursorX()), static_cast<int>(stage_.cursorY()));
    const auto x = static_cast<float>(tab.x), y = static_cast<float>(tab.y);
    const auto w = static_cast<float>(tab.width), h = static_cast<float>(tab.height);
    overlay.rectangle(x, y, w, h, open_ ? kButtonHeld : under ? kButtonUnderMouse : kButton);
    overlay.textCentred(x + w / 2, y + h / 2, kTabLabel, kButtonWords);
  }
}

void DockedWindow::frameEnded() {
  if (placed_.record.empty() || !renderer_ || Clock::now() < nextFrame_)
    return;
  nextFrame_ = Clock::now() + kFrameEvery;
  const int width = stage_.width(), height = stage_.height();
  const std::vector<unsigned char> rgb = framePoints(*renderer_, width, height, frame_);
  if (!rgb.empty())
    writeFrame(placed_.record, frames_++, width, height, rgb);
}

void DockedWindow::remember() const {
  if (!placed_.record.empty() || !stage_.glfw())
    return;
  Point at;
  glfwGetWindowPos(stage_.glfw(), &at.x, &at.y);
  keepRemembered(placed_, {.layout = WindowLayout::Desktop,
                           .uiSize = placed_.uiSize,
                           .screens = placed_.screens,
                           .size = Size{stage_.width(), stage_.height()},
                           .at = at});
}

} // namespace ScratchPadd::ConsoleScreens
