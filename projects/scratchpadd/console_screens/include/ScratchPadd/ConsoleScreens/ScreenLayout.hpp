// ScreenLayout.hpp - where a console's two screens go in one desktop
// window, and what the mouse does there: the plain arithmetic behind the
// desktop's one window (DesktopScreens.cpp), kept apart so it can be tested
// without a window.
//
// Two arrangements:
//   BigAndSmall  one screen big (the main one), the other small beside or
//                under it, like a minimap, with the swap button by it, the
//                two centred along the big one's side; the small one can be
//                hidden (the swap button stays)
//   SideBySide   both at the same scale, next to each other or one over the
//                other, whichever lets them be bigger
// Pixels are scaled by whole numbers only (each console pixel a square of
// the window's pixels, nearest-neighbour), the rest of the window a border
// around them. Everything here is in the window's pixels (a Retina
// screen's, not its points), so the scales are whole on the screen itself.
//
//   ScreenChoice choice;                       // the top screen big
//   const Layout layout = layOut(window, sizes, choice);
//   MouseAsStylus mouse;                       // each frame:
//   const std::optional<Point> touch = mouse.follow(down, x, y, layout, choice);
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace ScratchPadd::ConsoleScreens {

struct Size {
  int width = 0, height = 0;
  bool operator==(const Size &) const = default;
};

struct Point {
  int x = 0, y = 0;
  bool operator==(const Point &) const = default;
};

// A rectangle from its top left; an empty one isn't shown
struct Rect {
  int x = 0, y = 0, width = 0, height = 0;
  bool empty() const { return width <= 0 || height <= 0; }
  bool contains(int px, int py) const {
    return !empty() && px >= x && py >= y && px < x + width && py < y + height;
  }
  bool operator==(const Rect &) const = default;
};

enum class Screen { Top, Touch };
enum class Arrangement { BigAndSmall, SideBySide };

// How big the small screen is beside the big one, a setting
struct SmallSize {
  enum class Rule {
    HalfTheBig, // half the big one's scale, rounded down (at least 1)
    SameAsTheBig,
    Points, // `points` points to a console pixel, however big the big one is
  };
  Rule rule = Rule::HalfTheBig;
  int points = 1;
  bool operator==(const SmallSize &) const = default;
};

// A small size by its name, as a command line or a settings file gives it:
// "half", "same" or a whole number of points (1 to 8) (none: not one of
// them); and the name of one
std::optional<SmallSize> smallSizeNamed(std::string_view name);
std::string nameOf(const SmallSize &small);

// How the person wants the screens shown. Only they change it (the swap
// button, a click on the small touch screen, the keys): nothing follows the
// game's action by itself
struct ScreenChoice {
  Arrangement arrangement = Arrangement::BigAndSmall;
  // The screen shown big (side by side: the first, left or above)
  Screen main = Screen::Top;
  // BigAndSmall only: the small screen hidden, the big one given its room
  bool smallHidden = false;
  // BigAndSmall only: how big the small screen is
  SmallSize small;

  void swap() { main = main == Screen::Top ? Screen::Touch : Screen::Top; }
  void toggleSideBySide() {
    arrangement = arrangement == Arrangement::BigAndSmall ? Arrangement::SideBySide
                                                          : Arrangement::BigAndSmall;
  }
  void toggleSmallHidden() { smallHidden = !smallHidden; }
  bool operator==(const ScreenChoice &) const = default;
};

// What the layout is made of, in the window's pixels: the two screens'
// sizes (a console's own pixels), the gap around and between things, the
// swap button, and the window's pixels to a point (2 on a Retina screen:
// a small screen's size in points)
struct LayoutSizes {
  Size top{400, 240};
  Size touch{320, 240}; // (a 3DS's, until the first picture says)
  int margin = 8;
  Size button{64, 24};
  int pixelsPerPoint = 1;
  bool operator==(const LayoutSizes &) const = default;
};

// Where everything is in a window: each screen's rectangle (empty: hidden)
// and its whole-number scale, and the swap button's (empty: none)
struct Layout {
  Rect top, touch;
  int topScale = 0, touchScale = 0;
  Rect swapButton;
  bool operator==(const Layout &) const = default;

  const Rect &rectOf(Screen screen) const { return screen == Screen::Top ? top : touch; }
  int scaleOf(Screen screen) const { return screen == Screen::Top ? topScale : touchScale; }
};

// The small screen's scale beside a big one at `bigScale` (in the window's
// pixels, `pixelsPerPoint` to a point): as `small` says, at least 1 (a
// console's own size) and never more than the big one's
int smallScaleFor(int bigScale, const SmallSize &small = {}, int pixelsPerPoint = 1);

// Where things go in a window `window` big: the largest whole-number scale
// that fits (at least 1, even when nothing fits), the whole centred
Layout layOut(Size window, const LayoutSizes &sizes, const ScreenChoice &choice);

// The window that holds the layout with the main screen at `mainScale`
// (a new window's size)
Size windowFor(int mainScale, const LayoutSizes &sizes, const ScreenChoice &choice);

// The console pixel under (x, y) on a screen at `rect` scaled `scale`
// times (none: off it)
std::optional<Point> pixelOn(const Rect &rect, int scale, int x, int y);

// What pressing the mouse at (x, y) does
enum class Press {
  Nothing,
  Swap,  // the swap button, or the touch screen while it's the small one
  Touch, // the touch screen, shown where it can be touched
};
Press whatAPressDoes(const Layout &layout, const ScreenChoice &choice, int x, int y);

// The mouse as the stylus, followed a frame at a time: a press on the touch
// screen touches it (in its own pixels) for as long as it's held over it; a
// press that swapped the screens, or began elsewhere, touches nothing until
// it's let go (the swap leaves the touch screen under the cursor, and that
// press wasn't meant as a touch)
class MouseAsStylus {
public:
  // `down`: the button's held now, at (x, y). Swaps `choice` when a press
  // asks to; returns where the touch screen's touched, if it is
  std::optional<Point> follow(bool down, int x, int y, const Layout &layout, ScreenChoice &choice);

private:
  enum class Held { Nothing, Touching, Other };
  Held held_ = Held::Nothing;
};

} // namespace ScratchPadd::ConsoleScreens
