// The browser's input: the page's keydown/keyup, pointer and gamepad
// handlers write the held state into a C-side snapshot, and readPlatformPad()
// reads it back as a Gamepad each frame.
//
// The desktop readers read the hardware directly (GameController, XInput,
// evdev). The browser's hardware is the DOM, but emsdk 7.0.1 doesn't ship its
// experimental WebIDL headers (emscripten/web/KeyboardEvent.h and kin), so the
// DOM can't be reached from C. The bridge is the other way: the page's event
// handlers (wired in item 8, from the HTML launcher) call the EMSCRIPTEN_
// KEEPALIVE setters below, and this file only holds and reads the snapshot.
#if defined(__EMSCRIPTEN__)
#include <ScratchPadd/Input/Devices.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>

#include <emscripten.h>

namespace ScratchPadd::Input {
namespace {

// What the DOM has reported so far, written by the page's handlers and read
// by readPlatformPad(). One pad: the most recent, of any.
struct Snapshot {
  std::uint32_t held = 0;          // bitOf(Button) for each button down
  std::int16_t leftX = 0, leftY = 0;    // -32767..32767, y up
  std::int16_t rightX = 0, rightY = 0;
  std::uint16_t leftTrigger = 0, rightTrigger = 0; // 0..65535
  Touch touch{};
  bool gamepad = false; // a pad (not just the keyboard) is connected

  // The web's own keyboard and cursor (item 8a): the page's keydown /
  // pointer handlers write these (webSetKey / webSetMouse), and
  // readPlatformKeyboard / readPlatformMouseButtonDown give the web's
  // Display them back. The keys are one bool per Key (a-z 0..25, 0-9
  // 26..35, then the rest, as Key numbers); the cursor two ints; the
  // buttons a 3-bit set (left, right, middle).
  std::array<bool, kKeys> keyDown{};
  int cursorX = 0;
  int cursorY = 0;
  std::array<bool, 3> mouseDown{};
};

Snapshot &snapshot() {
  static Snapshot s;
  return s;
}

} // namespace

// The page's handlers reach these from JS. They're extern "C": C linkage gives a
// clean export name (Module._webSetButton) -- a C++ name would be mangled as
// __Z11webSetButtonj... and the page couldn't call it. EMSCRIPTEN_KEEPALIVE keeps
// them from being dead-stripped, so the launcher's DOM listeners (item 8) call
// them by name. On the wasm ABI every int-sized arg is an i32, so a JS number
// maps straight onto the bool / uint16 / int16 parameters.
extern "C" {
EMSCRIPTEN_KEEPALIVE void webSetButton(std::uint16_t button, bool down) {
  Snapshot &s = snapshot();
  const std::uint32_t bit = 1u << button;
  s.held = (s.held & ~bit) | (down ? bit : 0);
}
EMSCRIPTEN_KEEPALIVE void webSetStick(std::uint8_t which, std::int16_t x, std::int16_t y) {
  Snapshot &s = snapshot();
  if (which == 0) {
    s.leftX = x;
    s.leftY = y;
  } else {
    s.rightX = x;
    s.rightY = y;
  }
}
EMSCRIPTEN_KEEPALIVE void webSetTouch(bool down, std::int16_t x, std::int16_t y) {
  Snapshot &s = snapshot();
  s.touch = Touch{down, x, y};
}
EMSCRIPTEN_KEEPALIVE void webSetGamepad(bool connected) {
  snapshot().gamepad = connected;
}

// The page's keydown / keyup write one key's held state by its Key index
// (0..kKeys-1): a-z are 0..25, 0-9 are 26..35, then the named keys.
EMSCRIPTEN_KEEPALIVE void webSetKey(int key, int down) {
  Snapshot &s = snapshot();
  if (key >= 0 && key < int(s.keyDown.size()))
    s.keyDown[key] = down != 0;
}

// The page's pointer handlers write the cursor and, on a down / up, the
// button held (0 left, 1 right, 2 middle; button = -1 a move, no button).
// Same snapshot as the touch, so one read gives the cursor and the keys
EMSCRIPTEN_KEEPALIVE void webSetMouse(int x, int y, int button, int down) {
  Snapshot &s = snapshot();
  s.cursorX = x;
  s.cursorY = y;
  if (button >= 0 && button < int(s.mouseDown.size()))
    s.mouseDown[button] = down != 0;
}
} // extern "C"

Gamepad readPlatformPad() {
  const Snapshot &s = snapshot();
  Gamepad pad;
  // Nothing reported yet, and no gamepad: no pad (the keyboard, if any, is
  // the Reader's to add).
  if (!s.gamepad && s.held == 0)
    return pad;
  pad.kind = Kind::Other; // a web pad: named as an Xbox pad's
  pad.features =
      static_cast<std::uint32_t>(Feature::RightStick) |
      static_cast<std::uint32_t>(Feature::ZButtons) |
      static_cast<std::uint32_t>(Feature::AnalogTriggers) |
      static_cast<std::uint32_t>(Feature::StickClicks) |
      static_cast<std::uint32_t>(Feature::Touch);
  pad.held = s.held;
  pad.left = Stick{s.leftX, s.leftY};
  pad.right = Stick{s.rightX, s.rightY};
  pad.leftTrigger = s.leftTrigger;
  pad.rightTrigger = s.rightTrigger;
  pad.touch = s.touch;
  return pad;
}

// The web's keyboard and cursor now, as a Keyboard: the held keys in down
// (one bit per Key, the page's keydown / keyup), the cursor in cursorX /
// cursorY (the page's pointermove). Open, as the web always has a
// keyboard.
Keyboard readPlatformKeyboard() {
  const Snapshot &s = snapshot();
  Keyboard keyboard;
  for (std::size_t i = 0; i < s.keyDown.size(); i++)
    keyboard.set(static_cast<Key>(i), s.keyDown[i]);
  keyboard.cursorX = static_cast<float>(s.cursorX);
  keyboard.cursorY = static_cast<float>(s.cursorY);
  keyboard.open = true;
  return keyboard;
}

// The web's mouse button `button` (0 left, 1 right, 2 middle) held now,
// read from the same snapshot the cursor comes from.
bool readPlatformMouseButtonDown(int button) {
  const Snapshot &s = snapshot();
  return button >= 0 && button < int(s.mouseDown.size()) && s.mouseDown[button];
}

} // namespace ScratchPadd::Input
#endif
