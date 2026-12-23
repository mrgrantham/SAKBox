// DockLayout.hpp - a console app's own layout on a desktop (the Desktop
// layout, beside the two screens' one window: ScreenLayout.hpp): the stage
// drawn at the window's own size, and the app's panels (its touch screen's
// pictures) docked down the window's right edge, the stage's board beside
// them. Which panels there are, their order and the dock's side are
// described here alone (DockPlan), so they can be rearranged without
// touching the drawing or the mouse.
//
// Everything here is in the window's points; a panel's pixels are `uiSize`
// points each (the UI size, 1 or 2), so on any screen they're a whole
// number of its pixels. A panel after the first that would run past the
// window's foot is cut short there, its top part shown, or left out where
// less than `leastShown` of its pixels would show. Below `foldBelow` the
// dock folds: the board takes the whole window, and a tab at its top
// right (under what the app keeps in that corner: cornerKept) opens the
// panels over the board's edge (the board giving them room while they're
// open) and closes them again. While
// the app wants its touch screen read (touchOverBoard: Cosmic Hex's
// results) it goes over the board's middle instead, at the UI size.
//
//   const DockLayout layout = dockIn(window, plan, open);
//   if (const auto panel = panelAt(layout, x, y)) ...   // a press on panel *panel
#pragma once

#include <ScratchPadd/ConsoleScreens/ScreenLayout.hpp>

#include <optional>
#include <vector>

namespace ScratchPadd::ConsoleScreens {

// How a desktop window shows a console app: its own layout (the board at
// the window's size, the panels docked), or the console's two screens
enum class WindowLayout { Desktop, TwoScreens };

// What the dock holds and how: each panel's picture size (in its own
// pixels), top to bottom (one with no size left out, taking no room: hidden
// by the app for now); the UI size; the gap round and between them;
// the window below which it folds; the size of the tab that opens it
// folded; and how far down the board's top right corner the app draws its
// own (its HUD's), which the tab goes under
struct DockPlan {
  std::vector<Size> panels{{320, 240}};
  int uiSize = 1;
  int margin = 8;
  Size foldBelow{1100, 700};
  int leastShown = 40; // (a panel's pixels: about three lines of words)
  Size tab{64, 24};
  int cornerKept = 0;
  // The touch screen (the first panel) over the board's middle rather than
  // in the dock, where it fits there (else where it was; folded away, over
  // the window's middle): what the app wants read now, the board behind it
  bool touchOverBoard = false;
};

// Where everything is: the board (the stage's 3D and what the app lays out
// over it, never under a panel), each panel (empty: folded away or left
// out; shorter than its picture: cut short at the window's foot), the
// folding tab (empty: not folded), whether it's folded
struct DockLayout {
  Rect board;
  std::vector<Rect> panels;
  Rect tab;
  bool folded = false;
};

// The layout in a window `window` points big; `open`: a folded dock's
// panels shown
DockLayout dockIn(Size window, const DockPlan &plan, bool open = false);

// The panel at (x, y), if any (its place in the plan)
std::optional<int> panelAt(const DockLayout &layout, int x, int y);

// How far down a board `boardWidth` units wide the app draws its own top
// right corner (DockPlan::cornerKept, units): `kept`, or on a board wider
// than `growsPast` (0: never) as many times deeper as it's wider, in
// whole units
int cornerKeptOn(int kept, int growsPast, int boardWidth);

// The UI size by its name, "1" or "2" (none: neither)
std::optional<int> uiSizeNamed(std::string_view name);

// The UI size a window opens at when none's been chosen, on a screen whose
// work area (the screen less its menu bar and Dock) is `screen` points: 2
// on one of at least kRoomForUiSizeTwo, a 27-inch display's 2560 x 1440 less
// the menu bar and a Dock along its foot; 1 on smaller ones, every MacBook's
// own screen among them (a 16-inch's most is 2056 x 1329)
inline constexpr Size kRoomForUiSizeTwo{2400, 1300};
int uiSizeFor(Size screen);

// A new window's size in points at UI size `uiSize`: at 1 a MacBook's
// screen's worth; at 2 most of a screen of kRoomForUiSizeTwo, its board
// still twice a 3DS's screen across at that size
Size newWindowSize(int uiSize);

} // namespace ScratchPadd::ConsoleScreens
