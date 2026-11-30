// StartMenu.hpp - the game's settings: on the touch screen as buttons,
// worked by touch or by the console's buttons. Rows, top to bottom:
//
//   Players     < 4 players >         or 3
//   People      < you + 3 bots >      how many play on this console, passing
//                                     it round (up to every seat), the rest
//                                     bots; or none: watch the bots play
//   Board       < Ring (R3) >         boardChoices(players), the default first,
//                                     each by its name and code (boardTitleOf)
//   End         < finish the round >  or the first to the target wins
//   Seat bonus  < off >               the board's, if it has one (R3); its
//                                     arrows dimmed when it hasn't
//   [ Back ]               [ Start ]   (where every screen has them: FootButtons)
//
// Up and down move between rows; left and right change a row's value (or,
// on the last row, choose Back or Start); A starts the game from any row
// (or, on the last row, does what's chosen); B goes back. A touch on a
// row's arrows changes it, on Start or Back does it. With two people or
// more, Start goes on to who's playing (PeopleScreen) before the game.
//
//   StartMenu menu;
//   if (menu.press(StartMenu::Key::Confirm) == StartMenu::Outcome::Play) ...
//   for (const auto &button : menu.buttons(320, 240)) ...  // where to draw
#pragma once

#include <CosmicHex/Rules.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {

// A board as players see it: its name and its code, "Ring (R3)" (a code
// without a name: the code alone)
std::string_view boardTitleOf(std::string_view code);

class StartMenu {
public:
  enum class Row : std::uint8_t { Players, People, Board, End, SeatBonus, Start };
  // (PreviousBoard and NextBoard: the shoulder buttons, the board changed
  // whichever row is in focus)
  enum class Key : std::uint8_t { Up, Down, Left, Right, Confirm, Back, PreviousBoard, NextBoard };
  enum class Outcome : std::uint8_t { None, Start, Back };

  StartMenu();

  // What's chosen
  int players() const { return players_; }
  std::size_t board() const { return board_; } // (in boardChoices(players()))
  const std::string &boardName() const { return boards_[board_].name; }     // (its code: "R3")
  std::string_view boardTitle() const { return boardTitleOf(boardName()); } // ("Ring (R3)")
  const Board &boardItself() const { return boards_[board_].board; }
  // What to know about the board, shown beside it ("" for nothing)
  const std::string &boardNote() const { return boards_[board_].note; }
  bool finishRound() const { return finishRound_; }
  // The board's seat bonus, if it has one and it's chosen; else all 0
  std::array<int, kMaxPlayers> seatBonus() const;
  Row focus() const { return focus_; }
  bool backChosen() const { return back_; } // (on the last row: Back, not Start)
  // How many people play on this console (0: none, the bots watched)
  int people() const { return people_; }
  bool watching() const { return people_ == 0; }
  void setPeople(int people);

  // A row's words: its label and its value as shown ("4: you and three bots")
  std::string label(Row row) const;
  std::string value(Row row) const;

  // Whether a row's value can be changed now (the seat bonus: only on a
  // board with one); its arrows dimmed when not
  bool changeable(Row row) const;

  // A button pressed
  Outcome press(Key key);

  // The touch screen's buttons on a screen this size: each row's arrows
  // (step -1 and +1) and the Start and Back buttons (step 0)
  struct Button {
    Row row;
    int step; // -1: the left arrow, +1: the right, 0: Play or Watch
    Outcome starts;
    float x, y, width, height;
  };
  std::vector<Button> buttons(int width, int height) const;
  // Where a row's value sits (between its arrows), for drawing
  struct Area {
    float x, y, width, height;
  };
  Area valueArea(Row row, int width, int height) const;
  // Each arrow's width, as a part of the screen's
  static constexpr float kArrowWidth = 0.11f;
  // A touch at (x, y): changes a row or starts a game
  Outcome touch(int x, int y, int width, int height);

private:
  void change(Row row, int step);

  int players_ = 4;
  std::vector<NamedBoard> boards_;
  std::size_t board_ = 0;
  bool finishRound_ = true;
  bool seatBonus_ = false; // (off unless chosen)
  Row focus_ = Row::Players;
  bool back_ = false; // (the last row's choice)
  int people_ = 1;    // (you, at first)
};

} // namespace CosmicHex::Handheld
