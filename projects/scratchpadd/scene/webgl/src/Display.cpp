// The window and its input, on the web (Emscripten): the same Display the
// desktop's backends share (scene/desktop/src/Display.cpp), but with a WebGL 2
// context on the page's canvas instead of a GLFW window. The web has no GLFW
// and no desktop input yet: the keyboard and mouse are stubbed (a later item
// feeds them from the DOM), and a frame is committed to the canvas by the
// backend's window hook (src/Window.cpp, WindowBackend.hpp) through present()
#include <emscripten.h>

#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Desktop/WindowBackend.hpp>

#include <utility>

namespace ScratchPadd::Scene {

// The web's window state, behind Display's Pimpl: a WebGL 2 context, made and
// kept by the backend's attach (src/Window.cpp), and the size of the canvas the
// window draws to. The desktop's is a GLFW window (its own Display.cpp); this is
// its web counterpart -- the same members, in the same Display
struct Display::Impl {
  int width_ = 0, height_ = 0;
  bool open_ = false;          // set once the backend's attach made its context
  std::shared_ptr<void> surface_;  // null on the web: a frame isn't read back
};

Display::Display(int width, int height, const std::string &title, bool visible)
    : impl_(std::make_unique<Impl>()) {
  impl_->width_ = width;
  impl_->height_ = height;
  visible_ = visible;
  // No GLFW on the web: the backend's beforeGlfwStarts and hint do nothing, and
  // it makes the WebGL 2 context itself, in attach
  WindowBackend::beforeGlfwStarts();
  WindowBackend::hint();
  if (std::string why = WindowBackend::attach(*this); !why.empty()) {
    error_ = std::move(why);
    impl_->surface_.reset();
    return;
  }
  impl_->open_ = true;
}

Display::~Display() {
  impl_->surface_.reset();
}

// The web has no GLFW window; the backend keeps its context (src/Window.cpp)
GLFWwindow *Display::glfw() const { return nullptr; }

void *Display::surface() const { return impl_->surface_.get(); }

void Display::setSurface(std::shared_ptr<void> surface) {
  impl_->surface_ = std::move(surface);
}

bool Display::isOpen() const { return impl_->open_; }

void Display::close() { impl_->open_ = false; }

void Display::pollEvents() {
  // The web's keyboard arrives through the DOM (a later item); until then only
  // the press queue drains
  pressed_ = std::exchange(pressing_, {});
  if (!keyboardForApp())
    pressed_.clear();
}

// No keys or mouse on the web yet (a later item feeds them from the DOM)
bool Display::keyDown(Key) const { return false; }
bool Display::mouseDown(MouseButton) const { return false; }
float Display::cursorX() const { return 0; }
float Display::cursorY() const { return 0; }

double Display::seconds() const { return emscripten_get_now() / 1000.0; }

int Display::width() const { return impl_->width_; }
int Display::height() const { return impl_->height_; }
int Display::pixelWidth() const { return impl_->width_; }
int Display::pixelHeight() const { return impl_->height_; }

void Display::present() {
  if (!impl_->open_)
    return;
  for (const auto &[id, draw] : drawLast_)
    draw();
  WindowBackend::show(*this);
}

Input::Keyboard Display::keyboard() const {
  Input::Keyboard keys;
  if (!impl_->open_)
    return keys;
  keys.open = true;
  keys.cursorX = 0;
  keys.cursorY = 0;
  return keys;
}

} // namespace ScratchPadd::Scene
