// The one window's arithmetic: the whole-number scale chosen for a window,
// where each arrangement puts the screens and the swap button, the small
// screen's size and its names, the mouse's
// pixel on a scaled screen, and what a press does (swap or touch). Sizes
// are the defaults: a 400 x 240 top screen, a 320 x 240 touch screen, 8
// pixels' margin, a 64 x 24 button
#include <ScratchPadd/ConsoleScreens/ScreenLayout.hpp>

#include <gtest/gtest.h>

#include <optional>

using namespace ScratchPadd::ConsoleScreens;

namespace {

const LayoutSizes kSizes;

ScreenChoice swapped() {
  ScreenChoice choice;
  choice.swap();
  return choice;
}

ScreenChoice sideBySide(Screen first = Screen::Top) {
  return {.arrangement = Arrangement::SideBySide, .main = first};
}

} // namespace

TEST(ScreenLayoutTest, TheSmallScreenIsHalfTheBigOnesScaleRoundedDown) {
  EXPECT_EQ(smallScaleFor(1), 1);
  EXPECT_EQ(smallScaleFor(2), 1);
  EXPECT_EQ(smallScaleFor(3), 1);
  EXPECT_EQ(smallScaleFor(4), 2);
  EXPECT_EQ(smallScaleFor(5), 2);
  EXPECT_EQ(smallScaleFor(6), 3);
}

TEST(ScreenLayoutTest, TheSmallScreenCanBeTheBigOnesScaleOrAFewPoints) {
  const SmallSize same{.rule = SmallSize::Rule::SameAsTheBig};
  EXPECT_EQ(smallScaleFor(1, same), 1);
  EXPECT_EQ(smallScaleFor(5, same), 5);
  // In points: twice as many of a Retina screen's pixels
  const SmallSize two{.rule = SmallSize::Rule::Points, .points = 2};
  EXPECT_EQ(smallScaleFor(6, two), 2);
  EXPECT_EQ(smallScaleFor(6, two, 2), 4);
  // ...but never bigger than the big one
  EXPECT_EQ(smallScaleFor(3, two, 2), 3);
  EXPECT_EQ(smallScaleFor(1, two), 1);
}

TEST(ScreenLayoutTest, TheSmallSizesNames) {
  EXPECT_EQ(smallSizeNamed("half"), SmallSize{});
  EXPECT_EQ(smallSizeNamed("same"), SmallSize{.rule = SmallSize::Rule::SameAsTheBig});
  EXPECT_EQ(smallSizeNamed("3"), (SmallSize{.rule = SmallSize::Rule::Points, .points = 3}));
  for (const char *wrong : {"", "0", "9", "-1", "2x", "half ", "big"}) {
    EXPECT_EQ(smallSizeNamed(wrong), std::nullopt) << wrong;
  }
  for (const SmallSize small : {SmallSize{}, SmallSize{.rule = SmallSize::Rule::SameAsTheBig},
                                SmallSize{.rule = SmallSize::Rule::Points, .points = 4}}) {
    EXPECT_EQ(smallSizeNamed(nameOf(small)), small);
  }
}

// A new window's size for the top screen at twice its size: the small touch
// screen to its right, the button under it, a margin all round
TEST(ScreenLayoutTest, AWindowIsMadeToFitTheMainScreensScale) {
  EXPECT_EQ(windowFor(2, kSizes, {}), (Size{8 + 800 + 8 + 320 + 8, 8 + 480 + 8}));
  // (the touch screen big: 640 wide, the top screen small beside it)
  EXPECT_EQ(windowFor(2, kSizes, swapped()), (Size{8 + 640 + 8 + 400 + 8, 8 + 480 + 8}));
  EXPECT_EQ(windowFor(1, kSizes, sideBySide()), (Size{8 + 400 + 8 + 320 + 8, 8 + 240 + 8}));
}

// The small screen and its button (240 + 8 + 24 = 272 high) centred
// beside the big one (480 high: 104 above and below them), the button
// centred under the small screen
TEST(ScreenLayoutTest, TheTopScreenBigTheTouchScreenSmallBesideItWithTheButtonUnder) {
  const Layout layout = layOut({1144, 496}, kSizes, {});
  EXPECT_EQ(layout.top, (Rect{8, 8, 800, 480}));
  EXPECT_EQ(layout.topScale, 2);
  EXPECT_EQ(layout.touch, (Rect{816, 112, 320, 240}));
  EXPECT_EQ(layout.touchScale, 1);
  EXPECT_EQ(layout.swapButton, (Rect{944, 360, 64, 24}));
}

TEST(ScreenLayoutTest, SwappedTheTouchScreenIsBigAndTheWholeIsCentred) {
  const Layout layout = layOut({1144, 496}, kSizes, swapped());
  // (640 + 8 + 400 = 1048 wide: 48 either side)
  EXPECT_EQ(layout.touch, (Rect{48, 8, 640, 480}));
  EXPECT_EQ(layout.touchScale, 2);
  EXPECT_EQ(layout.top, (Rect{696, 112, 400, 240}));
  EXPECT_EQ(layout.topScale, 1);
  EXPECT_EQ(layout.swapButton, (Rect{864, 360, 64, 24}));
}

// Resizing picks the largest whole scale that fits, and never a fraction
TEST(ScreenLayoutTest, AResizedWindowTakesTheLargestWholeScaleThatFits) {
  EXPECT_EQ(layOut({1300, 800}, kSizes, {}).topScale, 2); // (3 needs 1544 x 736)
  const Layout bigger = layOut({1600, 900}, kSizes, {});
  EXPECT_EQ(bigger.topScale, 3);
  EXPECT_EQ(bigger.top, (Rect{36, 90, 1200, 720}));
  EXPECT_EQ(bigger.touchScale, 1);
  EXPECT_EQ(layOut({3000, 1900}, kSizes, {}).topScale, 5); // (6 needs 3384 wide)
  EXPECT_EQ(layOut({3000, 1900}, kSizes, {}).touchScale, 2);
  EXPECT_EQ(layOut({3400, 1900}, kSizes, {}).topScale, 6);
  EXPECT_EQ(layOut({3400, 1900}, kSizes, {}).touchScale, 3);
  // Each screen's rectangle its pixels times its scale
  for (const Size window : {Size{1000, 700}, Size{2560, 1600}, Size{777, 1333}}) {
    const Layout layout = layOut(window, kSizes, {});
    EXPECT_EQ(layout.top.width, 400 * layout.topScale);
    EXPECT_EQ(layout.top.height, 240 * layout.topScale);
    EXPECT_EQ(layout.touch.width, 320 * layout.touchScale);
    EXPECT_EQ(layout.touch.height, 240 * layout.touchScale);
  }
}

// A tall window puts the small screen under the big one, the button to its
// right, when that lets the big one be bigger: the two (320 + 8 + 64 = 392
// wide) centred under it, the button level with the small screen's middle
TEST(ScreenLayoutTest, ATallWindowPutsTheSmallScreenUnderTheBigOne) {
  const Layout layout = layOut({900, 1100}, kSizes, {});
  EXPECT_EQ(layout.top, (Rect{50, 186, 800, 480}));
  EXPECT_EQ(layout.touch, (Rect{254, 674, 320, 240}));
  EXPECT_EQ(layout.swapButton, (Rect{582, 782, 64, 24}));
}

// The small screen as big as the big one: side by side, but with the button
TEST(ScreenLayoutTest, TheSmallScreenAtTheBigOnesScale) {
  ScreenChoice choice;
  choice.small = {.rule = SmallSize::Rule::SameAsTheBig};
  const Layout layout = layOut({1500, 600}, kSizes, choice);
  EXPECT_EQ(layout.topScale, 2);
  EXPECT_EQ(layout.touchScale, 2);
  EXPECT_EQ(layout.top, (Rect{26, 60, 800, 480}));
  // (the touch screen and its button, 512 high, over the big one's 480)
  EXPECT_EQ(layout.touch, (Rect{834, 44, 640, 480}));
  EXPECT_EQ(layout.swapButton, (Rect{1122, 532, 64, 24}));
}

// Hidden, the small screen takes no room (its rectangle empty) and the big
// one grows into it; the button stays by the big one, level with its middle
TEST(ScreenLayoutTest, HidingTheSmallScreenGivesTheBigOneItsRoom) {
  ScreenChoice hidden;
  hidden.toggleSmallHidden();
  EXPECT_EQ(layOut({1400, 760}, kSizes, {}).topScale, 2);
  const Layout layout = layOut({1400, 760}, kSizes, hidden);
  EXPECT_EQ(layout.topScale, 3);
  EXPECT_EQ(layout.top, (Rect{64, 20, 1200, 720}));
  EXPECT_TRUE(layout.touch.empty());
  EXPECT_EQ(layout.touchScale, 0);
  EXPECT_EQ(layout.swapButton, (Rect{1272, 368, 64, 24}));
}

// Side by side: both at the same scale, the main one first, no button
TEST(ScreenLayoutTest, SideBySideBothScreensShareAScale) {
  const Layout layout = layOut({1500, 600}, kSizes, sideBySide());
  EXPECT_EQ(layout.top, (Rect{26, 60, 800, 480}));
  EXPECT_EQ(layout.touch, (Rect{834, 60, 640, 480}));
  EXPECT_EQ(layout.topScale, 2);
  EXPECT_EQ(layout.touchScale, 2);
  EXPECT_TRUE(layout.swapButton.empty());
  // (swapped, the touch screen first)
  const Layout touchFirst = layOut({1500, 600}, kSizes, sideBySide(Screen::Touch));
  EXPECT_LT(touchFirst.touch.x, touchFirst.top.x);
}

TEST(ScreenLayoutTest, SideBySideInATallWindowStacksThemCentred) {
  const Layout layout = layOut({900, 1100}, kSizes, sideBySide());
  EXPECT_EQ(layout.top, (Rect{50, 66, 800, 480}));
  EXPECT_EQ(layout.touch, (Rect{130, 554, 640, 480}));
}

// Too small for anything: scale 1, from the margin, cut off
TEST(ScreenLayoutTest, ATinyWindowStillShowsScaleOne) {
  const Layout layout = layOut({100, 100}, kSizes, {});
  // (16 down: centred beside the small screen and its button, 272 high)
  EXPECT_EQ(layout.top, (Rect{8, 24, 400, 240}));
  EXPECT_EQ(layout.topScale, 1);
}

TEST(ScreenLayoutTest, TheMousesPixelIsTheConsolesThroughTheScale) {
  const Rect touch{48, 8, 640, 480};
  EXPECT_EQ(pixelOn(touch, 2, 48, 8), (Point{0, 0}));
  EXPECT_EQ(pixelOn(touch, 2, 49, 9), (Point{0, 0}));
  EXPECT_EQ(pixelOn(touch, 2, 50, 10), (Point{1, 1}));
  EXPECT_EQ(pixelOn(touch, 2, 687, 487), (Point{319, 239}));
  EXPECT_EQ(pixelOn(touch, 2, 688, 8), std::nullopt);
  EXPECT_EQ(pixelOn(touch, 2, 47, 8), std::nullopt);
  EXPECT_EQ(pixelOn(touch, 2, 100, 488), std::nullopt);
}

TEST(ScreenLayoutTest, APressOnTheSmallTouchScreenOrTheButtonSwaps) {
  const ScreenChoice choice;
  const Layout layout = layOut({1144, 496}, kSizes, choice);
  EXPECT_EQ(whatAPressDoes(layout, choice, 900, 200), Press::Swap);   // the small touch screen
  EXPECT_EQ(whatAPressDoes(layout, choice, 950, 365), Press::Swap);   // the button
  EXPECT_EQ(whatAPressDoes(layout, choice, 900, 50), Press::Nothing); // (above them)
  EXPECT_EQ(whatAPressDoes(layout, choice, 20, 20), Press::Nothing);  // the big top screen
  EXPECT_EQ(whatAPressDoes(layout, choice, 2, 2), Press::Nothing);    // the border
}

TEST(ScreenLayoutTest, APressOnTheBigTouchScreenTouchesIt) {
  const ScreenChoice choice = swapped();
  const Layout layout = layOut({1144, 496}, kSizes, choice);
  EXPECT_EQ(whatAPressDoes(layout, choice, 100, 100), Press::Touch);
  // (the small top screen does nothing: only the button swaps back)
  EXPECT_EQ(whatAPressDoes(layout, choice, 800, 200), Press::Nothing);
  EXPECT_EQ(whatAPressDoes(layout, choice, 870, 365), Press::Swap);
}

TEST(ScreenLayoutTest, SideBySideThePressTouchesWhicheverIsFirst) {
  const ScreenChoice choice = sideBySide();
  const Layout layout = layOut({1500, 600}, kSizes, choice);
  EXPECT_EQ(whatAPressDoes(layout, choice, 900, 100), Press::Touch);
}

TEST(ScreenLayoutTest, OnlyTheButtonAndTheKeysChangeTheChoice) {
  ScreenChoice choice;
  choice.swap();
  EXPECT_EQ(choice.main, Screen::Touch);
  choice.swap();
  EXPECT_EQ(choice.main, Screen::Top);
  choice.toggleSideBySide();
  EXPECT_EQ(choice.arrangement, Arrangement::SideBySide);
  choice.toggleSideBySide();
  EXPECT_EQ(choice.arrangement, Arrangement::BigAndSmall);
  choice.toggleSmallHidden();
  EXPECT_TRUE(choice.smallHidden);
}

// A click on the small touch screen swaps it big; the press that did it
// touches nothing, even held over the big touch screen it made, until it's
// let go; the next press touches
TEST(ScreenLayoutTest, ThePressThatSwappedTouchesNothingUntilLetGo) {
  ScreenChoice choice;
  MouseAsStylus mouse;
  const Layout before = layOut({1144, 496}, kSizes, choice);
  EXPECT_EQ(mouse.follow(true, 900, 200, before, choice), std::nullopt);
  EXPECT_EQ(choice.main, Screen::Touch);
  const Layout after = layOut({1144, 496}, kSizes, choice);
  EXPECT_EQ(mouse.follow(true, 100, 100, after, choice), std::nullopt); // (still held)
  EXPECT_EQ(mouse.follow(false, 100, 100, after, choice), std::nullopt);
  EXPECT_EQ(mouse.follow(true, 100, 100, after, choice), (Point{26, 46}));
  EXPECT_EQ(choice.main, Screen::Touch); // (touching doesn't swap)
}

// Held, a touch follows the mouse over the touch screen, none off it, and
// again back on it; a press begun elsewhere never touches
TEST(ScreenLayoutTest, AHeldTouchFollowsTheMouseOverTheTouchScreen) {
  ScreenChoice choice = swapped();
  MouseAsStylus mouse;
  const Layout layout = layOut({1144, 496}, kSizes, choice);
  EXPECT_EQ(mouse.follow(true, 48, 8, layout, choice), (Point{0, 0}));
  EXPECT_EQ(mouse.follow(true, 248, 208, layout, choice), (Point{100, 100}));
  EXPECT_EQ(mouse.follow(true, 1000, 100, layout, choice), std::nullopt);
  EXPECT_EQ(mouse.follow(true, 248, 208, layout, choice), (Point{100, 100}));
  mouse.follow(false, 0, 0, layout, choice);
  // (begun on the small top screen, then dragged over the touch screen)
  EXPECT_EQ(mouse.follow(true, 800, 200, layout, choice), std::nullopt);
  EXPECT_EQ(mouse.follow(true, 248, 208, layout, choice), std::nullopt);
}

// Held on the button, the screens swap once, not every frame
TEST(ScreenLayoutTest, HoldingTheButtonSwapsOnce) {
  ScreenChoice choice;
  MouseAsStylus mouse;
  const Layout layout = layOut({1144, 496}, kSizes, choice);
  for (int frame = 0; frame < 5; ++frame)
    mouse.follow(true, 950, 365, layout, choice);
  EXPECT_EQ(choice.main, Screen::Touch);
}
