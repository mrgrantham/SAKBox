// Presses.hpp - what's pressed, however a press comes in: a button of the pad,
// a touch, a desktop's key or mouse button. Read once a frame, before anything
// acts on any of it, so that a press can be used as it goes down (on from a
// roll's number: GameShows::goOnFromRoll) and then do nothing else, whichever way
// it came: it isn't heard till it's let go. Not its key's command, nor the
// button of the pad that key is laid onto a frame later (the pad's padd has the
// keys heard here); not the tap or the click made as it's let go, nor the drag
// before that. (A button's hold still counts: X held zooms with the L or R
// pressed next, whose press that is)
//
//   presses.read({.pad = pad, .touch = touch.down, .keys = keys, .right = mouse.right});
//   if (presses.wentDown() && !presses.toPause() && shows.goOnFromRoll())
//     presses.use();
//   publishState(presses.keys());
//   if (presses.wentDown(Input::Key::Home)) ...
//   handleButtons(presses.buttons());
#pragma once

#include <ScratchPadd/Input/Gamepad.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>

#include <cstddef>

namespace CosmicHex::Handheld {

class Presses {
public:
  // What's down now, each way a press comes in
  struct Down {
    ScratchPadd::Input::Gamepad pad;
    bool touch = false;
    ScratchPadd::Input::Keyboard keys;
    bool left = false, right = false; // (the mouse's buttons)
  };

  void read(const Down &now) {
    before_ = heard_;
    heard_ = now;
    // (used till it's let go)
    used_.touch = used_.touch && now.touch;
    used_.left = used_.left && now.left;
    used_.right = used_.right && now.right;
    for (std::size_t i = 0; i < now.keys.down.size(); ++i)
      used_.keys.down[i] &= now.keys.down[i];
    leaveOutUsed();
  }

  // Whether anything went down this frame; a key; and what pauses the game
  // (START, or a desktop's Esc)
  bool wentDown() const {
    bool key = false;
    for (std::size_t i = 0; i < heard_.keys.down.size(); ++i)
      key = key || (heard_.keys.down[i] & ~before_.keys.down[i]) != 0;
    return key || buttons().pressedBits() != 0 || (heard_.touch && !before_.touch) ||
           (heard_.left && !before_.left) || (heard_.right && !before_.right);
  }
  bool wentDown(ScratchPadd::Input::Key key) const {
    return heard_.keys.isDown(key) && !before_.keys.isDown(key);
  }
  bool toPause() const {
    return buttons().pressed(ScratchPadd::Input::Button::Start) ||
           wentDown(ScratchPadd::Input::Key::Escape);
  }

  // What went down this frame has done its work: it isn't heard, now or till
  // it's let go
  void use() {
    before_.pad = heard_.pad;
    used_.touch = used_.touch || (heard_.touch && !before_.touch);
    used_.left = used_.left || (heard_.left && !before_.left);
    used_.right = used_.right || (heard_.right && !before_.right);
    for (std::size_t i = 0; i < heard_.keys.down.size(); ++i)
      used_.keys.down[i] |= heard_.keys.down[i] & ~before_.keys.down[i];
    leaveOutUsed();
  }

  // What's heard: the pad and its buttons pressed this frame, and what's down
  // of the rest
  const ScratchPadd::Input::Gamepad &pad() const { return heard_.pad; }
  ScratchPadd::Input::Edges buttons() const { return {before_.pad, heard_.pad}; }
  bool touch() const { return heard_.touch; }
  const ScratchPadd::Input::Keyboard &keys() const { return heard_.keys; }
  bool left() const { return heard_.left; }
  bool right() const { return heard_.right; }

  // A button pressed and let go by a command, or the touch panel tapped by one:
  // heard this frame (what's read next has it too)
  void press(ScratchPadd::Input::Button button) {
    ++heard_.pad.presses[static_cast<std::size_t>(button)];
    ++heard_.pad.releases[static_cast<std::size_t>(button)];
  }
  void tap() { heard_.touch = true; }

private:
  void leaveOutUsed() {
    heard_.touch = heard_.touch && !used_.touch;
    heard_.left = heard_.left && !used_.left;
    heard_.right = heard_.right && !used_.right;
    for (std::size_t i = 0; i < heard_.keys.down.size(); ++i)
      heard_.keys.down[i] &= ~used_.keys.down[i];
  }

  Down before_, heard_; // (last frame's and this one's, what's used left out)
  Down used_;           // (what's used and still down; the pad's, none: its edges are left out)
};

} // namespace CosmicHex::Handheld
