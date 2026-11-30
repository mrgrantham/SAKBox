// PeopleScreen.hpp - who's playing, when several people share one console
// (pass-and-play), between the setup and the game: each person's name in
// their seat's colour, the first yours (as the settings have it: changed
// there), each other's a button that opens the keyboard to type it
// (ScratchPadd::OnScreenKeyboard, as the settings' own); Start, or Back to
// the setup. A name not typed is the seat's colour ("Blue"), the colour
// every screen shows them in. The bots fill the other seats, named from
// the stars as ever.
//
//   PeopleScreen people(256, 192);
//   people.open("James", 3);    // (yours, and how many people)
//   if (people.touch(x, y, now) == PeopleScreen::Outcome::Start) start(people.names());
//   people.draw(canvas, now);
#pragma once

#include <CosmicHex/Rules.hpp>

#include <ScratchPadd/Buttons/Buttons.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

class PeopleScreen {
public:
  PeopleScreen(int width, int height);

  // Shown, for `people` people, the first `yours` (the others' names as
  // they were last typed, while the app runs)
  void open(const std::string &yours, int people);
  // The people's names by seat
  std::span<const std::string> names() const { return {names_.data(), people_}; }
  bool typing() const { return keyboard_.has_value(); }

  using Key = ScratchPadd::OnScreenKeyboard::Key;
  enum class Outcome : std::uint8_t { None, Back, Start };
  Outcome press(Key key, double now);
  Outcome touch(int x, int y, double now);

  void draw(ScratchPadd::Canvas &canvas, double now);
  const std::vector<ScratchPadd::Buttons::Button> &buttons() const { return buttons_.buttons(); }
  // Whether something on it is still moving (a button's press glow)
  bool pressing(double now) const;

private:
  // The buttons' ids: a person's name is their seat (from 1: yours isn't
  // one), then Back and Start
  enum Id : int { IdBack = 100, IdStart };
  void setButtons();
  // The top of each person's row, a DS's pixels down
  float rowTop(std::size_t seat) const;
  void typed(); // (after a key on the keyboard: a name done?)

  int width_, height_;
  std::array<std::string, kMaxPlayers> names_; // (the others' their seats' colours at first)
  std::size_t people_ = 0;
  std::size_t naming_ = 0; // (whose name the keyboard types)
  ScratchPadd::Buttons::Panel buttons_;
  std::optional<ScratchPadd::OnScreenKeyboard> keyboard_;
};

} // namespace CosmicHex::Handheld
