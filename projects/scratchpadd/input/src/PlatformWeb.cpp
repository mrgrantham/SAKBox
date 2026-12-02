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

} // namespace ScratchPadd::Input
#endif
