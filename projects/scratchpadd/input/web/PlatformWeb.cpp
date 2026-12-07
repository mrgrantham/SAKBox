// The browser's input. The DOM can't be reached from C (emsdk doesn't ship
// its experimental WebIDL headers), so the page's handlers call these
// exports instead, and they write into the page's snapshot (WebSnapshot.hpp).
#include <ScratchPadd/Input/Devices.hpp>
#include <ScratchPadd/Input/WebSnapshot.hpp>

#include <emscripten.h>

// C names (Module._webSetButton...), so the page can call them, kept from
// being stripped by EMSCRIPTEN_KEEPALIVE
extern "C" {
EMSCRIPTEN_KEEPALIVE void webSetButton(int button, int down) {
  ScratchPadd::Input::webSnapshot().setButton(button, down != 0);
}
EMSCRIPTEN_KEEPALIVE void webSetStick(int which, int x, int y) {
  ScratchPadd::Input::webSnapshot().setStick(which, static_cast<std::int16_t>(x),
                                             static_cast<std::int16_t>(y));
}
EMSCRIPTEN_KEEPALIVE void webSetTouch(int down, int x, int y) {
  ScratchPadd::Input::webSnapshot().setTouch(down != 0, static_cast<std::int16_t>(x),
                                             static_cast<std::int16_t>(y));
}
EMSCRIPTEN_KEEPALIVE void webSetGamepad(int connected) {
  ScratchPadd::Input::webSnapshot().setGamepad(connected != 0);
}
EMSCRIPTEN_KEEPALIVE void webSetKey(int key, int down) {
  ScratchPadd::Input::webSnapshot().setKey(key, down != 0);
}
EMSCRIPTEN_KEEPALIVE void webSetMouse(int x, int y, int button, int down) {
  ScratchPadd::Input::webSnapshot().setMouse(x, y, button, down != 0);
}
} // extern "C"

namespace ScratchPadd::Input {

Gamepad readPlatformPad() { return webSnapshot().pad(); }

} // namespace ScratchPadd::Input
