// OnScreenKeyboard.hpp - typing a short text on a touch screen, or with a pad: a
// field above a QWERTY keyboard, drawn on a Canvas with the Buttons
// library (so a touch finds its key, the D-pad moves between keys, and a
// press glows). For a name, a save's title, a high score's initials.
//
//   OnScreenKeyboard keyboard("James", 10);           // its text so far, its most
//   keyboard.touch(x, y, now) / keyboard.press(OnScreenKeyboard::Key::Confirm, now)
//   keyboard.draw(canvas, style, now);
//   if (keyboard.outcome() == OnScreenKeyboard::Outcome::Done) use keyboard.text()
//
// The keys: the letters, Shift (the next letter in capitals; the first
// letter is a capital by itself), Space, Del and Done; with digits (a
// code, an address), a row of digits above them and a dot beside Space. On
// a pad: the D-pad moves, Confirm types the focused key, Back deletes, Done
// (Start) finishes.
#pragma once

#include <ScratchPadd/Buttons/Buttons.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>

#include <cstddef>
#include <string>

namespace ScratchPadd {

class OnScreenKeyboard {
public:
  enum class Keys { Letters, WithDigits };
  explicit OnScreenKeyboard(std::string text = {}, std::size_t most = 10,
                            Keys keys = Keys::Letters);

  // Where it goes: `width` x `height` pixels (sized for a DS's 256 x 192,
  // scaled to others)
  void layOut(int width, int height);

  enum class Key { Up, Down, Left, Right, Confirm, Back, Done };
  void press(Key key, double now);
  void touch(int x, int y, double now);

  enum class Outcome { Typing, Done };
  Outcome outcome() const { return outcome_; }
  const std::string &text() const { return text_; }
  bool shifted() const { return shift_; }

  struct Style {
    Canvas::Colour background{18, 24, 38, 255};
    Canvas::Colour field{64, 220, 200, 255}; // (its outline)
    Canvas::Colour words{226, 232, 244, 255};
    Buttons::Style keys;
  };
  void draw(Canvas &canvas, const Style &style, double now);
  // Whether a key's press is still glowing (draw again meanwhile)
  bool pressing(double now) const { return panel_.pressing(now); }
  // The keys, where they are (a letter's id its capital, a digit's its
  // character): for a script to type on it
  const std::vector<Buttons::Button> &keys() const { return panel_.buttons(); }
  // The keys' ids: a letter is its character; the others below
  enum Special : int { KeyShift = 1, KeySpace, KeyDelete, KeyDone };

private:
  void type(int id);
  void setKeys();

  std::string text_;
  std::size_t most_;
  Keys keys_;
  bool shift_ = false;
  Outcome outcome_ = Outcome::Typing;
  int width_ = 256, height_ = 192;
  Buttons::Panel panel_;
};

} // namespace ScratchPadd
