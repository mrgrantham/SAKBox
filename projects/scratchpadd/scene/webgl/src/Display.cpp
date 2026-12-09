// The window and its input, on the web: the Display the desktop's backends
// share (scene/desktop/src/Display.cpp), with a WebGL 2 context on the page's
// canvas instead of a GLFW window. The keyboard and mouse come from the DOM,
// through the page's snapshot (input's WebSnapshot.hpp). A frame is committed
// to the canvas by the backend's window hook (src/Window.cpp) through present().
#include <emscripten.h>

#include <ScratchPadd/Input/WebSnapshot.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Desktop/WindowBackend.hpp>

#include <optional>
#include <utility>

namespace ScratchPadd::Scene {

// The web's window state, behind Display's Pimpl: a WebGL 2 context, made and
// kept by the backend's attach (src/Window.cpp), and the size of the canvas the
// window draws to. The desktop's is a GLFW window (its own Display.cpp); this is
// its web counterpart -- the same members, in the same Display
struct Display::Impl {
  int width_ = 0, height_ = 0;
  bool open_ = false;             // set once the backend's attach made its context
  std::shared_ptr<void> surface_; // null on the web: a frame isn't read back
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

Display::~Display() { impl_->surface_.reset(); }

// The web has no GLFW window; the backend keeps its context (src/Window.cpp)
GLFWwindow *Display::glfw() const { return nullptr; }

void *Display::surface() const { return impl_->surface_.get(); }

void Display::setSurface(std::shared_ptr<void> surface) { impl_->surface_ = std::move(surface); }

bool Display::isOpen() const { return impl_->open_; }

void Display::close() { impl_->open_ = false; }

// The input's Key for a Scene key: its letters and digits are their
// characters, its named keys numbers of their own
static Input::Key inputKey(Key key) {
  switch (key) {
  case Key::Escape:
    return Input::Key::Escape;
  case Key::Enter:
    return Input::Key::Enter;
  case Key::Tab:
    return Input::Key::Tab;
  case Key::Left:
    return Input::Key::Left;
  case Key::Right:
    return Input::Key::Right;
  case Key::Up:
    return Input::Key::Up;
  case Key::Down:
    return Input::Key::Down;
  default:
    const int c = static_cast<int>(key);
    if (c >= 'A' && c <= 'Z')
      return static_cast<Input::Key>(c - 'A');
    if (c >= '0' && c <= '9')
      return static_cast<Input::Key>(static_cast<int>(Input::Key::Digit0) + (c - '0'));
    return Input::Key::Space;
  }
}

// The Scene key for an input's Key, if Scene has one
static std::optional<Key> sceneKey(Input::Key key) {
  const int k = static_cast<int>(key);
  if (key <= Input::Key::Z)
    return static_cast<Key>('A' + k);
  if (key <= Input::Key::Digit9)
    return static_cast<Key>('0' + (k - static_cast<int>(Input::Key::Digit0)));
  switch (key) {
  case Input::Key::Space:
    return Key::Space;
  case Input::Key::Escape:
    return Key::Escape;
  case Input::Key::Enter:
    return Key::Enter;
  case Input::Key::Tab:
    return Key::Tab;
  case Input::Key::Left:
    return Key::Left;
  case Input::Key::Right:
    return Key::Right;
  case Input::Key::Up:
    return Key::Up;
  case Input::Key::Down:
    return Key::Down;
  default:
    return std::nullopt;
  }
}

// The keys the page saw go down since the last poll become this frame's
// presses (the desktop's come from GLFW's key callback)
void Display::pollEvents() {
  pressed_.clear();
  for (const Input::Key key : Input::webSnapshot().takePresses())
    if (const std::optional<Key> pressed = sceneKey(key))
      pressed_.insert(static_cast<int>(*pressed));
  if (!keyboardForApp())
    pressed_.clear();
}

bool Display::keyPressed(Key key) const { return pressed_.contains(static_cast<int>(key)); }

// (the page's presses and wheel aren't kept apart yet: a press is seen held,
// mouseDown, and nothing scrolls)
bool Display::mousePressed(MouseButton) const { return false; }

bool Display::keyDown(Key key) const {
  return impl_->open_ && keyboardForApp() && keyboard().isDown(inputKey(key));
}

bool Display::mouseDown(MouseButton button) const {
  const int b = button == MouseButton::Left ? 0 : button == MouseButton::Right ? 1 : 2;
  return impl_->open_ && mouseForApp() && Input::webSnapshot().mouseButtonDown(b);
}

float Display::cursorX() const {
  if (!impl_->open_ || !mouseForApp())
    return 0;
  return Input::webSnapshot().keyboard().cursorX;
}

float Display::cursorY() const {
  if (!impl_->open_ || !mouseForApp())
    return 0;
  return Input::webSnapshot().keyboard().cursorY;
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
  Input::Keyboard platform = Input::webSnapshot().keyboard();
  keys.open = true;
  keys.cursorX = platform.cursorX;
  keys.cursorY = platform.cursorY;
  if (keyboardForApp())
    keys.down = platform.down;
  return keys;
}

} // namespace ScratchPadd::Scene
