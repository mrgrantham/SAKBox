// The window and its input, on the web (Emscripten): the same Display the
// desktop's backends share (scene/desktop/src/Display.cpp), but with a WebGL 2
// context on the page's canvas instead of a GLFW window. The web has no GLFW
// and no desktop input hardware, so the keyboard and mouse arrive through the
// DOM: the page's keydown / keyup and pointer handlers (tools/web/launcher.html)
// write the held state into the input's snapshot (input/src/PlatformWeb.cpp),
// and this Display reads it back through readPlatformKeyboard /
// readPlatformMouseButtonDown -- the un-stub, item 8a. A frame is committed to
// the canvas by the backend's window hook (src/Window.cpp, WindowBackend.hpp)
// through present()
#include <emscripten.h>

#include <ScratchPadd/Input/Devices.hpp>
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
  // The web's keyboard arrives through the DOM (the page's keydown / keyup,
  // item 8a), into the input's snapshot; here the press queue drains
  pressed_ = std::exchange(pressing_, {});
  if (!keyboardForApp())
    pressed_.clear();
}

// The web's keyboard and mouse, the page's DOM handlers feeding them (item 8a)
// through the input's snapshot, which this Display reads back. No GLFW: the
// DOM is the source. The page writes the held state by the input's Key index
// (webSetKey), so a Scene key -- its letters and digits by character, its named
// keys by number -- maps to that index; the desktop maps the same key to a GLFW
// code (its glfwKey), here to an input's Key (the snapshot the web fills).
static Input::Key inputKey(Key key) {
  switch (key) {
  case Key::Escape: return Input::Key::Escape;
  case Key::Enter:  return Input::Key::Enter;
  case Key::Tab:    return Input::Key::Tab;
  case Key::Left:   return Input::Key::Left;
  case Key::Right:  return Input::Key::Right;
  case Key::Up:     return Input::Key::Up;
  case Key::Down:   return Input::Key::Down;
  default:
    // A letter or a digit, by its character (Scene keeps them as the char)
    const int c = static_cast<int>(key);
    if (c >= 'A' && c <= 'Z')
      return static_cast<Input::Key>(c - 'A');  // A..Z -> 0..25
    if (c >= '0' && c <= '9')
      return static_cast<Input::Key>(static_cast<int>(Input::Key::Digit0) + (c - '0'));
    return Input::Key::Space;  // c == ' '
  }
}

bool Display::keyDown(Key key) const {
  return impl_->open_ && keyboardForApp() && keyboard().isDown(inputKey(key));
}

bool Display::mouseDown(MouseButton button) const {
  // The web's button, by its Scene number (0 left, 1 right, 2 middle), held in
  // the input's snapshot the page's pointer handlers write
  const int b = button == MouseButton::Left  ? 0
                  : button == MouseButton::Right ? 1
                                                 : 2;
  return impl_->open_ && mouseForApp() && Input::readPlatformMouseButtonDown(b);
}

float Display::cursorX() const {
  if (!impl_->open_ || !mouseForApp())
    return 0;
  return Input::readPlatformKeyboard().cursorX;
}

float Display::cursorY() const {
  if (!impl_->open_ || !mouseForApp())
    return 0;
  return Input::readPlatformKeyboard().cursorY;
}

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
  // The web's keyboard and cursor, the page's DOM handlers writing them into
  // the input's snapshot (item 8a), read back here -- the web's only source
  Input::Keyboard platform = Input::readPlatformKeyboard();
  keys.open = true;
  keys.cursorX = platform.cursorX;
  keys.cursorY = platform.cursorY;
  if (keyboardForApp())
    keys.down = platform.down;
  return keys;
}

} // namespace ScratchPadd::Scene
