// DockLayout.cpp - a console app's own layout on a desktop: the board, the
// panels docked down the right edge, folding in a small window
// (DockLayout.hpp)
#include <ScratchPadd/ConsoleScreens/DockLayout.hpp>

#include <algorithm>
#include <cmath>

namespace ScratchPadd::ConsoleScreens {

namespace {

// The panels stacked down from `top`, right-aligned `margin` in from the
// window's right edge, each at `uiSize` points a pixel; after the first,
// each cut short at the window's foot (whole pixels), or left out (and
// one with no size, the app's hidden, left out taking no room)
std::vector<Rect> stacked(const DockPlan &plan, Size window, int top) {
  std::vector<Rect> panels;
  for (const Size &panel : plan.panels) {
    if (!panels.empty() && (panel.width <= 0 || panel.height <= 0)) {
      panels.emplace_back(); // (nothing to show now: no room taken)
      continue;
    }
    Size points{panel.width * plan.uiSize, panel.height * plan.uiSize};
    if (!panels.empty()) {
      const int room = std::max(0, window.height - plan.margin - top) / plan.uiSize;
      if (room < std::min(panel.height, plan.leastShown)) {
        panels.emplace_back();
        continue;
      }
      points.height = std::min(panel.height, room) * plan.uiSize;
    }
    panels.push_back({window.width - plan.margin - points.width, top, points.width, points.height});
    top += points.height + plan.margin;
  }
  return panels;
}

// The dock's width: the widest panel with a margin either side
int dockWidth(const DockPlan &plan) {
  int widest = 0;
  for (const Size &panel : plan.panels)
    widest = std::max(widest, panel.width * plan.uiSize);
  return widest + 2 * plan.margin;
}

// The touch screen over the board's middle, where it fits there; else
// where it was, or (folded away) over the window's middle
Rect overTheBoard(const DockLayout &layout, Size window, const DockPlan &plan) {
  const Size points{plan.panels.front().width * plan.uiSize,
                    plan.panels.front().height * plan.uiSize};
  const Rect &board = layout.board;
  if (points.width <= board.width && points.height <= board.height)
    return {board.x + (board.width - points.width) / 2,
            board.y + (board.height - points.height) / 2, points.width, points.height};
  if (const Rect &docked = layout.panels.front(); !docked.empty())
    return docked;
  return {std::max(0, (window.width - points.width) / 2),
          std::max(0, (window.height - points.height) / 2), points.width, points.height};
}

// The board and the panels as the dock has them
DockLayout docked(Size window, const DockPlan &plan, bool open) {
  DockLayout layout;
  const int dock = dockWidth(plan);
  layout.folded = window.width < plan.foldBelow.width || window.height < plan.foldBelow.height;
  if (!layout.folded) {
    layout.board = {0, 0, std::max(0, window.width - dock), window.height};
    layout.panels = stacked(plan, window, plan.margin);
    return layout;
  }
  // Folded: the tab at the top right, under the app's own corner; open, the
  // panels under it and the board left of them
  layout.tab = {window.width - plan.margin - plan.tab.width, plan.cornerKept + plan.margin,
                plan.tab.width, plan.tab.height};
  if (!open) {
    layout.board = {0, 0, window.width, window.height};
    layout.panels.assign(plan.panels.size(), Rect{});
    return layout;
  }
  layout.panels = stacked(plan, window, layout.tab.y + layout.tab.height + plan.margin);
  layout.board = {0, 0, std::max(0, window.width - dock), window.height};
  return layout;
}

} // namespace

DockLayout dockIn(Size window, const DockPlan &plan, bool open) {
  DockLayout layout = docked(window, plan, open);
  if (plan.touchOverBoard && !plan.panels.empty())
    layout.panels.front() = overTheBoard(layout, window, plan);
  return layout;
}

std::optional<int> panelAt(const DockLayout &layout, int x, int y) {
  for (std::size_t i = 0; i < layout.panels.size(); ++i)
    if (layout.panels[i].contains(x, y))
      return static_cast<int>(i);
  return std::nullopt;
}

int cornerKeptOn(int kept, int growsPast, int boardWidth) {
  if (growsPast <= 0 || boardWidth <= growsPast)
    return kept;
  return static_cast<int>(std::ceil(static_cast<float>(kept) * static_cast<float>(boardWidth) /
                                    static_cast<float>(growsPast)));
}

std::optional<int> uiSizeNamed(std::string_view name) {
  if (name == "1")
    return 1;
  if (name == "2")
    return 2;
  return std::nullopt;
}

int uiSizeFor(Size screen) {
  return screen.width >= kRoomForUiSizeTwo.width && screen.height >= kRoomForUiSizeTwo.height ? 2
                                                                                              : 1;
}

Size newWindowSize(int uiSize) { return uiSize >= 2 ? Size{2304, 1240} : Size{1280, 800}; }

} // namespace ScratchPadd::ConsoleScreens
