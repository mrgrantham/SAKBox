// What the desktop's window keeps between runs, as lines of words: kept and
// read back the same, a person's own edits understood, and what isn't
// understood left as it was
#include <ScratchPadd/ConsoleScreens/RememberedWindow.hpp>

#include <gtest/gtest.h>

using namespace ScratchPadd::ConsoleScreens;

TEST(RememberedWindowTest, AsItWasFirst) {
  EXPECT_EQ(toText({}), "layout two-screens\n"
                        "big top\n"
                        "arrangement big-and-small\n"
                        "small shown\n"
                        "small-scale half\n");
}

TEST(RememberedWindowTest, KeptAndReadBackTheSame) {
  const RememberedWindow window{
      .layout = WindowLayout::Desktop,
      .uiSize = 2,
      .screens = {.arrangement = Arrangement::SideBySide,
                  .main = Screen::Touch,
                  .smallHidden = true,
                  .small = {.rule = SmallSize::Rule::Points, .points = 2}},
      .size = Size{1300, 760},
      .at = Point{-200, 45}};
  EXPECT_EQ(toText(window), "layout desktop\n"
                            "ui-size 2\n"
                            "big touch\n"
                            "arrangement side-by-side\n"
                            "small hidden\n"
                            "small-scale 2\n"
                            "size 1300,760\n"
                            "at -200,45\n");
  EXPECT_EQ(fromText(toText(window)), window);
}

// A UI size never chosen isn't kept (the window picks it by its screen,
// each run); one chosen is
TEST(RememberedWindowTest, AUiSizeIsKeptOnceChosen) {
  EXPECT_EQ(fromText(toText({})).uiSize, std::nullopt);
  EXPECT_EQ(fromText("ui-size 1\n").uiSize, 1);
  EXPECT_EQ(fromText(toText({.uiSize = 2})).uiSize, 2);
}

// Nothing kept: what it's told otherwise (the app's own first choices)
TEST(RememberedWindowTest, NothingKeptIsWhatItsToldOtherwise) {
  const RememberedWindow otherwise{.screens = {.main = Screen::Touch}, .size = Size{900, 600}};
  EXPECT_EQ(fromText("", otherwise), otherwise);
}

// Edited by hand: in any order, Windows' line ends, a line's setting
// changed alone
TEST(RememberedWindowTest, APersonsOwnLinesAreUnderstood) {
  const RememberedWindow window =
      fromText("size 800,600\r\nsmall-scale same\r\nbig touch\r\nlayout desktop");
  EXPECT_EQ(window.layout, WindowLayout::Desktop);
  EXPECT_EQ(window.screens.main, Screen::Touch);
  EXPECT_EQ(window.screens.small.rule, SmallSize::Rule::SameAsTheBig);
  EXPECT_EQ(window.screens.arrangement, Arrangement::BigAndSmall);
  EXPECT_EQ(window.size, (Size{800, 600}));
  EXPECT_EQ(window.at, std::nullopt);
}

// What isn't understood is left out, each setting as it was: a file from
// another version, or mistyped, never stops the window opening
TEST(RememberedWindowTest, WhatIsntUnderstoodIsLeftAsItWas) {
  const RememberedWindow otherwise{.size = Size{900, 600}, .at = Point{10, 20}};
  const RememberedWindow window = fromText("big sideways\n"
                                           "arrangement\n"
                                           "small-scale 99\n"
                                           "size 0,600\n"
                                           "size 12x40\n"
                                           "at 5,\n"
                                           "zoom 3\n"
                                           "layout sideways\n"
                                           "ui-size 3\n"
                                           "garbage",
                                           otherwise);
  EXPECT_EQ(window, otherwise);
}
