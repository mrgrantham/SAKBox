// WebSnapshot.hpp - the browser's input, as the page reports it. The page's
// keydown / keyup and pointer handlers (tools/web/launcher.html) call the
// web's exports (web/PlatformWeb.cpp), which write into the page's snapshot;
// the web's pad, Display and ImGui read it back. The handlers run on the
// browser's own thread and, in the build with threads (--config=proxy), the
// app on workers, so a lock keeps a read from meeting a write. Only the web
// uses it, but it builds anywhere, so its logic is tested on a desktop.
#pragma once

#include <ScratchPadd/Input/Gamepad.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace ScratchPadd::Input {

class WebSnapshot {
public:
  // At most this many key presses wait to be taken; more are dropped (no
  // Display is reading them)
  static constexpr std::size_t kMaxPresses = 64;

  // Button `button` (a Button's number) down or up. Numbers that aren't a
  // Button are ignored, as they are by the other setters.
  void setButton(int button, bool down);
  // Stick `which` (0 left, 1 right) at x, y (-32767..32767, y up)
  void setStick(int which, std::int16_t x, std::int16_t y);
  void setTouch(bool down, std::int16_t x, std::int16_t y);
  void setGamepad(bool connected);
  // Key `key` (a Key's number) down or up. A key going down is also queued
  // as a press; the browser's repeats of a held key are not.
  void setKey(int key, bool down);
  // The cursor at x, y (points from the canvas's top-left) and mouse button
  // `button` (0 left, 1 right, 2 middle; -1 for a move) down or up
  void setMouse(int x, int y, int button, bool down);

  // The pad, or Kind::None until a button or a pad has been reported
  Gamepad pad() const;
  // The keys down and the cursor (always open: the page has a keyboard)
  Keyboard keyboard() const;
  bool mouseButtonDown(int button) const;
  // The keys that went down since the last call, oldest first
  std::vector<Key> takePresses();

private:
  mutable std::mutex lock_;
  std::uint32_t held_ = 0; // bitOf(Button) for each button down
  Stick left_, right_;
  Touch touch_;
  bool gamepad_ = false;
  Keyboard keyboard_;
  std::vector<Key> presses_;
  std::array<bool, 3> mouseDown_{};
};

// The page's snapshot, the one its handlers write
WebSnapshot &webSnapshot();

} // namespace ScratchPadd::Input
