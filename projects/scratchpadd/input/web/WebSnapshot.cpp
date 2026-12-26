#include <ScratchPadd/Input/WebSnapshot.hpp>

namespace ScratchPadd::Input {

void WebSnapshot::setButton(int button, bool down) {
  if (button < 0 || button >= static_cast<int>(kButtons))
    return;
  const std::uint32_t bit = bitOf(static_cast<Button>(button));
  const std::lock_guard lock(lock_);
  held_ = down ? held_ | bit : held_ & ~bit;
}

void WebSnapshot::setStick(int which, std::int16_t x, std::int16_t y) {
  const std::lock_guard lock(lock_);
  if (which == 0)
    left_ = Stick{x, y};
  else if (which == 1)
    right_ = Stick{x, y};
}

void WebSnapshot::setTouch(bool down, std::int16_t x, std::int16_t y) {
  const std::lock_guard lock(lock_);
  touch_ = Touch{down, x, y};
}

void WebSnapshot::setGamepad(bool connected) {
  const std::lock_guard lock(lock_);
  gamepad_ = connected;
}

void WebSnapshot::setKey(int key, bool down) {
  if (key < 0 || key >= static_cast<int>(kKeys))
    return;
  const Key which = static_cast<Key>(key);
  const std::lock_guard lock(lock_);
  if (down && !keyboard_.isDown(which) && presses_.size() < kMaxPresses)
    presses_.push_back(which);
  keyboard_.set(which, down);
}

void WebSnapshot::setMouse(int x, int y, int button, bool down) {
  const std::lock_guard lock(lock_);
  keyboard_.cursorX = static_cast<float>(x);
  keyboard_.cursorY = static_cast<float>(y);
  if (button >= 0 && button < static_cast<int>(mouseDown_.size()))
    mouseDown_[static_cast<std::size_t>(button)] = down;
}

Gamepad WebSnapshot::pad() const {
  Gamepad pad;
  const std::lock_guard lock(lock_);
  if (!gamepad_ && held_ == 0)
    return pad; // (the keyboard, if any, is the Reader's to add)
  // A browser's pad of no kind it names: Kind::Other, whose buttons have an
  // Xbox pad's labels, as the browser's standard mapping lays them out
  pad.kind = Kind::Other;
  pad.features = static_cast<std::uint32_t>(Feature::RightStick) |
                 static_cast<std::uint32_t>(Feature::ZButtons) |
                 static_cast<std::uint32_t>(Feature::StickClicks) |
                 static_cast<std::uint32_t>(Feature::Touch);
  pad.held = held_;
  pad.left = left_;
  pad.right = right_;
  pad.touch = touch_;
  return pad;
}

Keyboard WebSnapshot::keyboard() const {
  const std::lock_guard lock(lock_);
  Keyboard keyboard = keyboard_;
  keyboard.open = true;
  return keyboard;
}

bool WebSnapshot::mouseButtonDown(int button) const {
  const std::lock_guard lock(lock_);
  return button >= 0 && button < static_cast<int>(mouseDown_.size()) &&
         mouseDown_[static_cast<std::size_t>(button)];
}

std::vector<Key> WebSnapshot::takePresses() {
  std::vector<Key> presses;
  const std::lock_guard lock(lock_);
  presses.swap(presses_);
  return presses;
}

WebSnapshot &webSnapshot() {
  static WebSnapshot snapshot;
  return snapshot;
}

} // namespace ScratchPadd::Input
