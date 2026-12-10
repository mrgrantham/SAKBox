// DockLayout.cpp - a console app's own layout on a desktop: the board, the
// panels docked down the right edge, folding in a small window
// (DockLayout.hpp)
#include <ScratchPadd/ConsoleScreens/DockLayout.hpp>

#include <algorithm>

namespace ScratchPadd::ConsoleScreens {

namespace {

// The panels stacked down from `top`, right-aligned `margin` in from the
// window's right edge `right`, each at `uiSize` points a pixel
std::vector<Rect> stacked(const DockPlan &plan, int right, int top) {
  std::vector<Rect> panels;
  for (const Size &panel : plan.panels) {
    const Size points{panel.width * plan.uiSize, panel.height * plan.uiSize};
    panels.push_back({right - plan.margin - points.width, top, points.width, points.height});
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

} // namespace

DockLayout dockIn(Size window, const DockPlan &plan, bool open) {
  DockLayout layout;
  const int dock = dockWidth(plan);
  layout.folded = window.width < plan.foldBelow.width || window.height < plan.foldBelow.height;
  if (!layout.folded) {
    layout.board = {0, 0, std::max(0, window.width - dock), window.height};
    layout.panels = stacked(plan, window.width, plan.margin);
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
  layout.panels = stacked(plan, window.width, layout.tab.y + layout.tab.height + plan.margin);
  layout.board = {0, 0, std::max(0, window.width - dock), window.height};
  return layout;
}

std::optional<int> panelAt(const DockLayout &layout, int x, int y) {
  for (std::size_t i = 0; i < layout.panels.size(); ++i)
    if (layout.panels[i].contains(x, y))
      return static_cast<int>(i);
  return std::nullopt;
}

std::optional<int> uiSizeNamed(std::string_view name) {
  if (name == "1")
    return 1;
  if (name == "2")
    return 2;
  return std::nullopt;
}

} // namespace ScratchPadd::ConsoleScreens
