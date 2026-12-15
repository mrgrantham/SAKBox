// RememberedWindow.hpp - what a desktop's one window keeps between runs:
// its layout (the app's own, or the two screens) and UI size (once one's
// been chosen: until then the window picks it by its screen), how the two
// screens were shown (which big, side by side, the small one hidden, its
// size) and where the window was and how big. Kept as a few lines of plain
// words, one setting a line, that a person can read and change:
//
//   layout desktop
//   ui-size 1
//   big top
//   arrangement big-and-small
//   small shown
//   small-scale half
//   size 1144,496
//   at 80,60
//
// A line that isn't understood is left out (its setting as it was), so a
// file from an older or newer app, or one edited by hand, never stops the
// app opening. Plain text arithmetic, tested without a window; the desktop's
// window (DesktopScreens.hpp) reads and writes the file.
#pragma once

#include <ScratchPadd/ConsoleScreens/DockLayout.hpp>
#include <ScratchPadd/ConsoleScreens/ScreenLayout.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace ScratchPadd::ConsoleScreens {

struct RememberedWindow {
  WindowLayout layout = WindowLayout::TwoScreens;
  std::optional<int> uiSize; // (the Desktop layout's, DockPlan::uiSize; none: not chosen)
  ScreenChoice screens;
  std::optional<Size> size; // in points
  std::optional<Point> at;  // its top left on the desktop, in points
  bool operator==(const RememberedWindow &) const = default;
};

// The lines that keep `window`
std::string toText(const RememberedWindow &window);

// What `text` keeps, each setting it doesn't give (or gives wrongly) taken
// from `otherwise`
RememberedWindow fromText(std::string_view text, const RememberedWindow &otherwise = {});

} // namespace ScratchPadd::ConsoleScreens
