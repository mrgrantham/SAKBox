// The window and its input, the same for every desktop backend; the
// backend sets the window up to draw in (WindowBackend.hpp)
#include <GLFW/glfw3.h>

#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Desktop/WindowBackend.hpp>

#include <utility>

namespace ScratchPadd::Scene {

namespace {
// GLFW's code for `key`: letters, digits and space are already GLFW's
int glfwKey(Key key) {
  switch (key) {
  case Key::Escape:
    return GLFW_KEY_ESCAPE;
  case Key::Enter:
    return GLFW_KEY_ENTER;
  case Key::Tab:
    return GLFW_KEY_TAB;
  case Key::Left:
    return GLFW_KEY_LEFT;
  case Key::Right:
    return GLFW_KEY_RIGHT;
  case Key::Up:
    return GLFW_KEY_UP;
  case Key::Down:
    return GLFW_KEY_DOWN;
  default:
    return static_cast<int>(key);
  }
}

// Windows open, so GLFW is initialised while any is (it's terminated with
// the last)
int openWindows = 0;
// Input::Key's GLFW key, in Input::Key's order
constexpr int kGlfwKeys[Input::kKeys] = {GLFW_KEY_A,
                                         GLFW_KEY_B,
                                         GLFW_KEY_C,
                                         GLFW_KEY_D,
                                         GLFW_KEY_E,
                                         GLFW_KEY_F,
                                         GLFW_KEY_G,
                                         GLFW_KEY_H,
                                         GLFW_KEY_I,
                                         GLFW_KEY_J,
                                         GLFW_KEY_K,
                                         GLFW_KEY_L,
                                         GLFW_KEY_M,
                                         GLFW_KEY_N,
                                         GLFW_KEY_O,
                                         GLFW_KEY_P,
                                         GLFW_KEY_Q,
                                         GLFW_KEY_R,
                                         GLFW_KEY_S,
                                         GLFW_KEY_T,
                                         GLFW_KEY_U,
                                         GLFW_KEY_V,
                                         GLFW_KEY_W,
                                         GLFW_KEY_X,
                                         GLFW_KEY_Y,
                                         GLFW_KEY_Z,
                                         GLFW_KEY_0,
                                         GLFW_KEY_1,
                                         GLFW_KEY_2,
                                         GLFW_KEY_3,
                                         GLFW_KEY_4,
                                         GLFW_KEY_5,
                                         GLFW_KEY_6,
                                         GLFW_KEY_7,
                                         GLFW_KEY_8,
                                         GLFW_KEY_9,
                                         GLFW_KEY_SPACE,
                                         GLFW_KEY_ENTER,
                                         GLFW_KEY_TAB,
                                         GLFW_KEY_ESCAPE,
                                         GLFW_KEY_BACKSPACE,
                                         GLFW_KEY_LEFT,
                                         GLFW_KEY_RIGHT,
                                         GLFW_KEY_UP,
                                         GLFW_KEY_DOWN,
                                         GLFW_KEY_LEFT_SHIFT,
                                         GLFW_KEY_RIGHT_SHIFT,
                                         GLFW_KEY_LEFT_ALT,
                                         GLFW_KEY_RIGHT_ALT,
                                         GLFW_KEY_LEFT_CONTROL,
                                         GLFW_KEY_RIGHT_CONTROL,
                                         GLFW_KEY_HOME};

} // namespace

// The desktop's window state, behind Display's Pimpl: a GLFW window and, with
// it, the backend's surface (WindowSurface, for reading a hidden frame back)
struct Display::Impl {
  GLFWwindow *window_ = nullptr;
  bool glfwStarted_ = false; // this window counts towards GLFW staying started
  std::shared_ptr<void> surface_;
};

Display::Display(int width, int height, const std::string &title, bool visible)
    : impl_(std::make_unique<Impl>()) {
  if (openWindows == 0)
    WindowBackend::beforeGlfwStarts();
  if (openWindows == 0 && !glfwInit()) {
    error_ = "GLFW couldn't start (no display?)";
    return;
  }
  ++openWindows;
  impl_->glfwStarted_ = true;
  visible_ = visible;
  glfwDefaultWindowHints();
  WindowBackend::hint();
  glfwWindowHint(GLFW_VISIBLE, visible ? GLFW_TRUE : GLFW_FALSE);
  impl_->window_ = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
  if (!impl_->window_) {
    error_ = "no window: " + WindowBackend::kName + " isn't available";
    return;
  }
  if (std::string why = WindowBackend::attach(*this); !why.empty()) {
    error_ = std::move(why);
    impl_->surface_.reset();
    glfwDestroyWindow(impl_->window_);
    impl_->window_ = nullptr;
    return;
  }
  glfwSetWindowUserPointer(impl_->window_, this);
  glfwSetKeyCallback(impl_->window_, keyCallback);
  glfwSetMouseButtonCallback(impl_->window_, mouseButtonCallback);
  glfwSetScrollCallback(impl_->window_, scrollCallback);
}

Display::~Display() {
  impl_->surface_.reset(); // the backend's, before its window
  if (impl_->window_)
    glfwDestroyWindow(impl_->window_);
  if (impl_->glfwStarted_ && --openWindows == 0)
    glfwTerminate();
}

GLFWwindow *Display::glfw() const { return impl_->window_; }

void *Display::surface() const { return impl_->surface_.get(); }

void Display::setSurface(std::shared_ptr<void> surface) { impl_->surface_ = std::move(surface); }

void Display::keyCallback(GLFWwindow *window, int key, int, int action, int) {
  if (action == GLFW_PRESS)
    static_cast<Display *>(glfwGetWindowUserPointer(window))->pressing_.insert(key);
}

void Display::mouseButtonCallback(GLFWwindow *window, int button, int action, int) {
  if (action == GLFW_PRESS)
    static_cast<Display *>(glfwGetWindowUserPointer(window))->mousePressing_.insert(button);
}

void Display::scrollCallback(GLFWwindow *window, double, double y) {
  static_cast<Display *>(glfwGetWindowUserPointer(window))->scrolling_ += static_cast<float>(y);
}

bool Display::isOpen() const { return impl_->window_ && !glfwWindowShouldClose(impl_->window_); }

void Display::close() {
  if (impl_->window_)
    glfwSetWindowShouldClose(impl_->window_, GLFW_TRUE);
}

void Display::pollEvents() {
  glfwPollEvents();
  pressed_ = std::exchange(pressing_, {});
  if (!keyboardForApp())
    pressed_.clear();
  mousePressed_ = std::exchange(mousePressing_, {});
  scrolled_ = std::exchange(scrolling_, 0.0f);
  if (!mouseForApp()) {
    mousePressed_.clear();
    scrolled_ = 0;
  }
}

bool Display::keyPressed(Key key) const { return pressed_.contains(glfwKey(key)); }

bool Display::keyDown(Key key) const {
  return impl_->window_ && keyboardForApp() &&
         glfwGetKey(impl_->window_, glfwKey(key)) == GLFW_PRESS;
}

namespace {
int glfwButton(MouseButton button) {
  return button == MouseButton::Left    ? GLFW_MOUSE_BUTTON_LEFT
         : button == MouseButton::Right ? GLFW_MOUSE_BUTTON_RIGHT
                                        : GLFW_MOUSE_BUTTON_MIDDLE;
}
} // namespace

bool Display::mouseDown(MouseButton button) const {
  return impl_->window_ && mouseForApp() &&
         glfwGetMouseButton(impl_->window_, glfwButton(button)) == GLFW_PRESS;
}

bool Display::mousePressed(MouseButton button) const {
  return mousePressed_.contains(glfwButton(button));
}

float Display::cursorX() const {
  double x = 0, y = 0;
  if (impl_->window_)
    glfwGetCursorPos(impl_->window_, &x, &y);
  return static_cast<float>(x);
}

float Display::cursorY() const {
  double x = 0, y = 0;
  if (impl_->window_)
    glfwGetCursorPos(impl_->window_, &x, &y);
  return static_cast<float>(y);
}

double Display::seconds() const { return glfwGetTime(); }

int Display::width() const {
  int w = 0, h = 0;
  if (impl_->window_)
    glfwGetWindowSize(impl_->window_, &w, &h);
  return w;
}

int Display::height() const {
  int w = 0, h = 0;
  if (impl_->window_)
    glfwGetWindowSize(impl_->window_, &w, &h);
  return h;
}

int Display::pixelWidth() const {
  int w = 0, h = 0;
  if (impl_->window_)
    glfwGetFramebufferSize(impl_->window_, &w, &h);
  return w;
}

int Display::pixelHeight() const {
  int w = 0, h = 0;
  if (impl_->window_)
    glfwGetFramebufferSize(impl_->window_, &w, &h);
  return h;
}

void Display::present() {
  if (!impl_->window_)
    return;
  for (const auto &[id, draw] : drawLast_)
    draw();
  WindowBackend::show(*this);
}

Input::Keyboard Display::keyboard() const {
  Input::Keyboard keys;
  if (!impl_->window_)
    return keys;
  keys.open = true;
  keys.cursorX = cursorX();
  keys.cursorY = cursorY();
  if (keyboardForApp())
    for (std::size_t k = 0; k < Input::kKeys; ++k)
      keys.set(static_cast<Input::Key>(k), glfwGetKey(impl_->window_, kGlfwKeys[k]) == GLFW_PRESS);
  return keys;
}

} // namespace ScratchPadd::Scene
