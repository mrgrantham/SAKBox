// Who's playing (PeopleScreen): each person's name, yours as it is, the
// others typed on the keyboard, never two the same; Start and Back by
// touch and buttons; and the curtain while the console is passed
// (PassScreen). Their pictures, a DS's in its font, written out to look at
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PassScreen.hpp>
#include <CosmicHex/Handheld/PeopleScreen.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/Scene/Font.hpp>

#include <string>
#include <vector>

using namespace CosmicHex::Handheld;
using Key = PeopleScreen::Key;
using Outcome = PeopleScreen::Outcome;

namespace {
const std::vector<std::string> kThree{"James", "Blue", "White"};
std::vector<std::string> namesOf(const PeopleScreen &screen) {
  return {screen.names().begin(), screen.names().end()};
}

// The middle of a button (by its label)
std::pair<int, int> middleOf(const PeopleScreen &screen, const std::string &label) {
  for (const auto &button : screen.buttons())
    if (button.label == label)
      return {static_cast<int>(button.area.x + button.area.width / 2),
              static_cast<int>(button.area.y + button.area.height / 2)};
  ADD_FAILURE() << "no " << label;
  return {0, 0};
}

// A name typed on the keyboard, opened from `label`'s button: what was
// there deleted, then Q (the key in focus as it opens: a capital, first)
void typeQ(PeopleScreen &screen, const std::string &label) {
  const auto [x, y] = middleOf(screen, label);
  screen.touch(x, y, 0);
  ASSERT_TRUE(screen.typing());
  for (int i = 0; i < 12; ++i)
    screen.press(Key::Back, 0);
  screen.press(Key::Confirm, 0);
  screen.press(Key::Done, 0);
  EXPECT_FALSE(screen.typing());
}
} // namespace

TEST(PeopleScreenTest, StartAndBack) {
  PeopleScreen screen(256, 192);
  screen.open("James", 3);
  EXPECT_EQ(namesOf(screen), kThree);
  EXPECT_EQ(screen.press(Key::Confirm, 0), Outcome::Start); // (Start in focus at first)
  EXPECT_EQ(screen.press(Key::Back, 0), Outcome::Back);
  EXPECT_EQ(screen.press(Key::Done, 0), Outcome::Start); // (START: on to the game)
  const auto [x, y] = middleOf(screen, "Back");
  EXPECT_EQ(screen.touch(x, y, 0), Outcome::Back);
  // (yours isn't a button: the settings' to change; the others' are)
  for (const auto &button : screen.buttons())
    EXPECT_NE(button.label, "James");
}

// Another's name typed: touched, the keyboard over the screen, Done; a name
// already taken (whatever its letters' case), or none, keeps the one it had
TEST(PeopleScreenTest, AnothersNameTyped) {
  PeopleScreen screen(256, 192);
  screen.open("James", 3);
  typeQ(screen, "Blue");
  EXPECT_EQ(screen.names()[1], "Q");
  typeQ(screen, "White"); // (Q's taken)
  EXPECT_EQ(screen.names()[2], "White");
  const auto [x, y] = middleOf(screen, "White");
  screen.touch(x, y, 0);
  for (int i = 0; i < 12; ++i)
    screen.press(Key::Back, 0);
  screen.press(Key::Done, 0); // (nothing typed)
  EXPECT_EQ(screen.names()[2], "White");
  EXPECT_EQ(screen.names()[0], "James");
  // (the names kept when it's opened again, for fewer or more people)
  screen.open("James", 2);
  EXPECT_EQ(namesOf(screen), (std::vector<std::string>{"James", "Q"}));
  screen.open("James", 4);
  EXPECT_EQ(screen.names()[3], "Yellow");
}

TEST(PeopleScreenTest, ThePicturesDraw) {
  for (const auto &[w, h] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const TestPictures::AsConsole asConsole(w);
    PeopleScreen screen(w, h);
    screen.open("James", 4);
    ScratchPadd::Canvas canvas(w, h);
    screen.draw(canvas, 0);
    TestPictures::writeOut(canvas, "people_" + std::to_string(w) + ".ppm");
    // (each seat's label in its colour)
    bool blue = false;
    for (const auto &c : canvas.pixels())
      blue = blue || (c.r == Palette::player(1).r && c.g == Palette::player(1).g &&
                      c.b == Palette::player(1).b);
    EXPECT_TRUE(blue) << w;
    ScratchPadd::Canvas curtain(w, h);
    drawPassScreen(curtain, "Yellow", Palette::player(3));
    TestPictures::writeOut(curtain, "pass_to_" + std::to_string(w) + ".ppm");
    drawPassScreen(curtain, "Bartholome", Palette::player(1)); // (the longest a name is)
    TestPictures::writeOut(curtain, "pass_to_long_name_" + std::to_string(w) + ".ppm");
  }
}

// Every word on the curtain fits a DS's screen in its font, the longest
// name too
TEST(PeopleScreenTest, TheCurtainsWordsFitADS) {
  namespace Scene = ScratchPadd::Scene;
  const auto width = [](const std::string &text, float scale = 1) {
    return Scene::Font::silkscreen().ink(text).width * scale;
  };
  EXPECT_LE(width("Bartholome: touch the screen or press A"), 252);
  EXPECT_LE(width("Bartholome", 3), 252);
  EXPECT_LE(width("PASS THE CONSOLE TO", 1.5f), 252);
}
