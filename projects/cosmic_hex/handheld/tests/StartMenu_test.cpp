// The start menu: the rows by buttons and by touch, three players
// with their own boards, how many people play (or none: watch); and its picture (written out to
// look at, as the board's is)
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/MenuPicture.hpp>
#include <CosmicHex/Handheld/StartMenu.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <ScratchPadd/Scene/Font.hpp>

#include <optional>
#include <string>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using TestPictures::writeOut;
using Key = StartMenu::Key;
using Outcome = StartMenu::Outcome;
using Row = StartMenu::Row;

namespace {
// The middle of the first button for this row and step (or Play/Watch)
std::pair<int, int> middleOf(const StartMenu &menu, Row row, int step, Outcome starts, int w,
                             int h) {
  for (const auto &b : menu.buttons(w, h))
    if (b.row == row && b.step == step && b.starts == starts)
      return {static_cast<int>(b.x + b.width / 2), static_cast<int>(b.y + b.height / 2)};
  ADD_FAILURE() << "no such button";
  return {0, 0};
}
} // namespace

TEST(StartMenuTest, StartsOnTheDefaults) {
  const StartMenu menu;
  EXPECT_EQ(menu.players(), 4);
  EXPECT_EQ(menu.boardName(), "R3");
  EXPECT_TRUE(menu.finishRound());
  EXPECT_EQ(menu.focus(), Row::Players);
}

TEST(StartMenuTest, ButtonsMoveAndChange) {
  StartMenu menu;
  EXPECT_EQ(menu.press(Key::Right), Outcome::None); // (players: 3)
  EXPECT_EQ(menu.players(), 3);
  EXPECT_EQ(menu.boardName(), "T4"); // (three players' default)
  menu.press(Key::Down);             // (the people: you, at first)
  EXPECT_EQ(menu.focus(), Row::People);
  EXPECT_EQ(menu.people(), 1);
  menu.press(Key::Down);
  menu.press(Key::Right);
  EXPECT_EQ(menu.boardName(), "T5");
  menu.press(Key::Right);
  EXPECT_EQ(menu.boardName(), "T4"); // (round again)
  menu.press(Key::Down);
  menu.press(Key::Left);
  EXPECT_FALSE(menu.finishRound());
  menu.press(Key::Down); // (the seat bonus: T4 has none)
  EXPECT_EQ(menu.focus(), Row::SeatBonus);
  menu.press(Key::Right);
  EXPECT_EQ(menu.seatBonus(), (std::array<int, kMaxPlayers>{}));
  EXPECT_EQ(menu.value(Row::SeatBonus), "not on this board");
  menu.press(Key::Down); // (the last row: Back at the left, Start at the right)
  EXPECT_EQ(menu.focus(), Row::Start);
  menu.press(Key::Left);
  EXPECT_TRUE(menu.backChosen());
  menu.press(Key::Left); // (still Back: left is Back's way, not a toggle)
  EXPECT_TRUE(menu.backChosen());
  menu.press(Key::Right);
  EXPECT_FALSE(menu.backChosen());
  menu.press(Key::Left);
  EXPECT_EQ(menu.press(Key::Confirm), Outcome::Back);
  menu.press(Key::Down); // (round to the top)
  EXPECT_EQ(menu.focus(), Row::Players);
  EXPECT_EQ(menu.press(Key::Confirm), Outcome::Start); // (A starts from any other row)
  EXPECT_EQ(menu.press(Key::Back), Outcome::Back);     // (B goes back)
  // Back to four players: R3 again
  menu.press(Key::Left);
  EXPECT_EQ(menu.players(), 4);
  EXPECT_EQ(menu.boardName(), "R3");
}

// People: from you and the bots, one more at each press to every seat a
// person's, then none (the bots watched), and round again; no more than
// the seats when the players are fewer
TEST(StartMenuTest, PeopleFromYouToEverySeatThenNone) {
  StartMenu menu;
  menu.press(Key::Down);
  ASSERT_EQ(menu.focus(), Row::People);
  EXPECT_EQ(menu.label(Row::People), "People");
  EXPECT_EQ(menu.value(Row::People), "you + 3 bots");
  menu.press(Key::Right);
  EXPECT_EQ(menu.people(), 2);
  EXPECT_EQ(menu.value(Row::People), "2 people + 2 bots");
  menu.press(Key::Right);
  EXPECT_EQ(menu.value(Row::People), "3 people + 1 bot");
  menu.press(Key::Right);
  EXPECT_EQ(menu.value(Row::People), "4 people");
  menu.press(Key::Right);
  EXPECT_TRUE(menu.watching());
  EXPECT_EQ(menu.value(Row::People), "none: watch bots");
  menu.press(Key::Right);
  EXPECT_EQ(menu.people(), 1);
  menu.press(Key::Left);
  EXPECT_TRUE(menu.watching()); // (and back the other way)
  menu.setPeople(4);
  menu.press(Key::Up);
  menu.press(Key::Right); // (three players: three people at most)
  EXPECT_EQ(menu.players(), 3);
  EXPECT_EQ(menu.people(), 3);
  EXPECT_EQ(menu.value(Row::Players), "3 players");
}

// The shoulder buttons change the board whichever row is in focus (the
// user's: L and R did nothing)
TEST(StartMenuTest, TheShouldersChangeTheBoardFromAnyRow) {
  StartMenu menu;
  ASSERT_EQ(menu.focus(), Row::Players);
  const std::string first = menu.boardName();
  menu.press(Key::NextBoard);
  EXPECT_NE(menu.boardName(), first);
  EXPECT_EQ(menu.focus(), Row::Players);
  EXPECT_EQ(menu.players(), 4);
  menu.press(Key::PreviousBoard);
  EXPECT_EQ(menu.boardName(), first);
}

TEST(StartMenuTest, TouchesChangeRowsAndStart) {
  for (const auto &[w, h] : {std::pair{320, 240}, std::pair{256, 192}}) {
    StartMenu menu;
    auto [x, y] = middleOf(menu, Row::Board, +1, Outcome::None, w, h);
    EXPECT_EQ(menu.touch(x, y, w, h), Outcome::None);
    EXPECT_EQ(menu.boardName(), "S5");
    EXPECT_EQ(menu.focus(), Row::Board);
    std::tie(x, y) = middleOf(menu, Row::Start, 0, Outcome::Back, w, h);
    EXPECT_EQ(menu.touch(x, y, w, h), Outcome::Back);
    std::tie(x, y) = middleOf(menu, Row::Start, 0, Outcome::Start, w, h);
    EXPECT_EQ(menu.touch(x, y, w, h), Outcome::Start);
    EXPECT_EQ(menu.touch(0, 0, w, h), Outcome::None); // (a margin: nothing)
    // Every button on the screen, none overlapping another
    const auto buttons = menu.buttons(w, h);
    for (std::size_t i = 0; i < buttons.size(); ++i) {
      const auto &a = buttons[i];
      EXPECT_GE(a.x, 0);
      EXPECT_LE(a.x + a.width, static_cast<float>(w));
      EXPECT_LE(a.y + a.height, static_cast<float>(h));
      for (std::size_t j = i + 1; j < buttons.size(); ++j) {
        const auto &b = buttons[j];
        const bool apart = a.x + a.width <= b.x || b.x + b.width <= a.x || a.y + a.height <= b.y ||
                           b.y + b.height <= a.y;
        EXPECT_TRUE(apart) << i << " and " << j;
      }
    }
  }
}

// Back and Start where every screen has them (the user's: the setup had
// Start at the left, the other way round from the choosing screens): Back
// at the foot's left, Start at its right, in FootButtons' places
TEST(StartMenuTest, BackAndStartAreWhereEveryScreenHasThem) {
  for (const auto &[w, h] : {std::pair{320, 240}, std::pair{256, 192}}) {
    const StartMenu menu;
    std::optional<StartMenu::Button> back, start;
    for (const auto &b : menu.buttons(w, h)) {
      if (b.starts == Outcome::Back)
        back = b;
      if (b.starts == Outcome::Start)
        start = b;
    }
    ASSERT_TRUE(back && start);
    const auto same = [](const StartMenu::Button &b, const FootButtons::Area &a) {
      return b.x == a.x && b.y == a.y && b.width == a.width && b.height == a.height;
    };
    EXPECT_TRUE(same(*back, FootButtons::backArea(w))) << w;
    EXPECT_TRUE(same(*start, FootButtons::goArea(w))) << w;
    EXPECT_LT(back->x, start->x);
  }
}

TEST(StartMenuTest, ThePictureDraws) {
  StartMenu menu;
  MenuPicture big(320, 240);
  big.draw(menu);
  {
    const TestPictures::AsConsole asDs(256);
    MenuPicture small(256, 192);
    small.draw(menu);
    writeOut(small, "menu_ds.ppm");
  }
  writeOut(big, "menu_3ds.ppm");
  menu.press(Key::Right);
  for (int i = 0; i < 5; ++i)
    menu.press(Key::Down);
  big.draw(menu);
  writeOut(big, "menu_3ds_three_players.ppm");
  // (two people passing the console round, and a bot: the setup that goes
  // on to who's playing)
  StartMenu shared;
  shared.setPeople(2);
  shared.press(Key::Down);
  {
    const TestPictures::AsConsole asDs(256);
    MenuPicture small(256, 192);
    small.draw(shared);
    writeOut(small, "menu_ds_two_people.ppm");
  }
  big.draw(shared);
  writeOut(big, "menu_3ds_two_people.ppm");
  // Something's drawn in the chosen colour (the focused row's words)
  bool amber = false;
  for (const auto &c : big.pixels())
    amber = amber || (c.r == 255 && c.g == 214 && c.b == 90);
  EXPECT_TRUE(amber);
}

// R3's seat bonus, a choice, off unless chosen; a board without
// one has none to choose
TEST(StartMenuTest, R3sSeatBonusIsAChoice) {
  StartMenu menu;
  EXPECT_EQ(menu.boardName(), "R3");
  EXPECT_EQ(menu.seatBonus(), (std::array<int, kMaxPlayers>{})); // (off at first)
  for (int i = 0; i < 4; ++i)
    menu.press(Key::Down);
  ASSERT_EQ(menu.focus(), Row::SeatBonus);
  EXPECT_EQ(menu.value(Row::SeatBonus), "off");
  menu.press(Key::Right);
  EXPECT_EQ(menu.seatBonus(), (std::array<int, kMaxPlayers>{0, 0, 1, 1}));
  // Another board: none, whatever was chosen
  menu.press(Key::Up);
  menu.press(Key::Up);
  menu.press(Key::Right); // (S5)
  EXPECT_EQ(menu.boardName(), "S5");
  EXPECT_EQ(menu.seatBonus(), (std::array<int, kMaxPlayers>{}));
  EXPECT_EQ(menu.value(Row::SeatBonus), "not on this board");
}

// Three players are offered only three-home boards and four only four-home
// ones (homesFor), whichever way the boards and the count are changed
TEST(StartMenuTest, EveryBoardOfferedHasTheHomesItsPlayersNeed) {
  StartMenu menu;
  for (int count = 0; count < 2; ++count) {
    const std::size_t boards = boardChoices(menu.players()).size();
    for (std::size_t i = 0; i < boards; ++i) {
      EXPECT_EQ(static_cast<int>(menu.boardItself().homes.size()), homesFor(menu.players()))
          << menu.boardName();
      menu.press(Key::NextBoard);
    }
    menu.press(Key::NextBoard); // (a board chosen other than the default, then the count changed)
    ASSERT_EQ(menu.focus(), Row::Players);
    menu.press(Key::Right);
  }
  EXPECT_EQ(menu.players(), 4);
}

// Boards by name as well as code (the polish review's: "R3 (default)" said
// nothing to a player), every board offered named; the seat bonus says
// what it is, its arrows usable only on a board with one
TEST(StartMenuTest, BoardsAreNamedAndTheSeatBonusSaysWhatItIs) {
  for (const int players : {4, 3})
    for (const NamedBoard &board : boardChoices(players)) {
      const std::string title(boardTitleOf(board.name));
      EXPECT_NE(title, board.name) << "no name for " << board.name;
      EXPECT_TRUE(title.ends_with(" (" + board.name + ")")) << title;
    }
  StartMenu menu;
  EXPECT_EQ(menu.value(Row::Board), "Ring (R3), default");
  EXPECT_EQ(menu.label(Row::SeatBonus), "Seat bonus");
  EXPECT_TRUE(menu.changeable(Row::SeatBonus)); // (R3 has one)
  menu.press(Key::NextBoard);
  EXPECT_EQ(menu.value(Row::Board), "Square (S5)");
  EXPECT_FALSE(menu.changeable(Row::SeatBonus));
  EXPECT_TRUE(menu.changeable(Row::Board));
  menu.press(Key::Right); // (players: 3)
  EXPECT_EQ(menu.value(Row::Board), "Trio (T4), default");
}

// Every row's label ends before its left arrow and every value fits
// between its arrows whole, on a DS in Silkscreen (as MenuPicture draws
// them: a value too long would be drawn smaller, unreadable in pixels)
TEST(StartMenuTest, EveryWordFitsOnADS) {
  namespace Scene = ScratchPadd::Scene;
  const auto width = [](const std::string &text) {
    return Scene::Font::silkscreen().ink(text).width;
  };
  for (const int players : {4, 3}) {
    StartMenu menu;
    if (players == 3)
      menu.press(Key::Right);
    for (std::size_t b = 0; b < boardChoices(players).size(); ++b, menu.press(Key::NextBoard))
      for (int r = 0; r < static_cast<int>(Row::Start); ++r)
        for (int people = 0; people <= players; ++people) {
          menu.setPeople(people);
          const auto row = static_cast<Row>(r);
          const StartMenu::Area value = menu.valueArea(row, 256, 192);
          // (the left arrow just before the value)
          const float arrow = value.x - StartMenu::kArrowWidth * 256;
          EXPECT_LE(256 * 0.05f + width(menu.label(row)), arrow - 2) << menu.label(row);
          EXPECT_LE(width(menu.value(row)), value.width - 14) << menu.value(row);
        }
  }
}
