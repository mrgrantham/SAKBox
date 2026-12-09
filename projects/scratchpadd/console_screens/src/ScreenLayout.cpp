// ScreenLayout.cpp - where a console's two screens go in one desktop window
// (ScreenLayout.hpp)
#include <ScratchPadd/ConsoleScreens/ScreenLayout.hpp>

#include <algorithm>

namespace ScratchPadd::ConsoleScreens {

namespace {

Screen otherThan(Screen screen) { return screen == Screen::Top ? Screen::Touch : Screen::Top; }

Size sizeOf(const LayoutSizes &sizes, Screen screen) {
  return screen == Screen::Top ? sizes.top : sizes.touch;
}

Size scaled(Size size, int scale) { return {size.width * scale, size.height * scale}; }

// A screen's place and scale in a layout
void place(Layout &layout, Screen screen, Rect rect, int scale) {
  (screen == Screen::Top ? layout.top : layout.touch) = rect;
  (screen == Screen::Top ? layout.topScale : layout.touchScale) = scale;
}

// A layout measured from its own top left, before it's centred in the
// window, and how much room it takes
struct Group {
  Layout layout;
  Size size;
};

// Where the small screen goes beside the big one
enum class Beside { Right, Under };

// The main screen big at `scale`, the other small to its right (the swap
// button under it) or under it (the button to its right). Hidden, the small
// screen takes no room; the button stays where it would be
Group bigAndSmall(int scale, const LayoutSizes &sizes, const ScreenChoice &choice, Beside beside) {
  const Screen small = otherThan(choice.main);
  const int smallScale = choice.smallHidden ? 0 : smallScaleFor(scale);
  const Size big = scaled(sizeOf(sizes, choice.main), scale);
  const Size little = scaled(sizeOf(sizes, small), smallScale);
  const int gap = sizes.margin;
  Group group;
  Rect littleRect, button;
  if (beside == Beside::Right) {
    const int left = big.width + gap;
    littleRect = {left, 0, little.width, little.height};
    const int buttonTop = littleRect.empty() ? 0 : little.height + gap;
    button = {left, buttonTop, sizes.button.width, sizes.button.height};
    group.size = {left + std::max(little.width, button.width),
                  std::max(big.height, button.y + button.height)};
  } else {
    const int top = big.height + gap;
    littleRect = {0, top, little.width, little.height};
    const int buttonLeft = littleRect.empty() ? 0 : little.width + gap;
    button = {buttonLeft, top, sizes.button.width, sizes.button.height};
    group.size = {std::max(big.width, button.x + button.width),
                  top + std::max(little.height, button.height)};
  }
  place(group.layout, choice.main, {0, 0, big.width, big.height}, scale);
  place(group.layout, small, littleRect, smallScale);
  group.layout.swapButton = button;
  return group;
}

// Both screens at `scale`, the main one first: side by side (their middles
// level) or one over the other (their middles in line). No button
Group sideBySide(int scale, const LayoutSizes &sizes, const ScreenChoice &choice, Beside beside) {
  const Screen first = choice.main, second = otherThan(choice.main);
  const Size a = scaled(sizeOf(sizes, first), scale);
  const Size b = scaled(sizeOf(sizes, second), scale);
  const int gap = sizes.margin;
  Group group;
  if (beside == Beside::Right) {
    group.size = {a.width + gap + b.width, std::max(a.height, b.height)};
    place(group.layout, first, {0, (group.size.height - a.height) / 2, a.width, a.height}, scale);
    place(group.layout, second,
          {a.width + gap, (group.size.height - b.height) / 2, b.width, b.height}, scale);
  } else {
    group.size = {std::max(a.width, b.width), a.height + gap + b.height};
    place(group.layout, first, {(group.size.width - a.width) / 2, 0, a.width, a.height}, scale);
    place(group.layout, second,
          {(group.size.width - b.width) / 2, a.height + gap, b.width, b.height}, scale);
  }
  return group;
}

Group arranged(int scale, const LayoutSizes &sizes, const ScreenChoice &choice, Beside beside) {
  return choice.arrangement == Arrangement::BigAndSmall ? bigAndSmall(scale, sizes, choice, beside)
                                                        : sideBySide(scale, sizes, choice, beside);
}

bool fits(const Group &group, Size window, int margin) {
  return group.size.width + 2 * margin <= window.width &&
         group.size.height + 2 * margin <= window.height;
}

void moveBy(Rect &rect, int dx, int dy) {
  rect.x += dx;
  rect.y += dy;
}

} // namespace

int smallScaleFor(int bigScale) { return std::max(1, bigScale / 2); }

Layout layOut(Size window, const LayoutSizes &sizes, const ScreenChoice &choice) {
  // The largest scale that fits, trying the small screen (or the second)
  // to the right before under: a Mac's windows are mostly wide. Nothing
  // fits a tiny window: scale 1, to the right, cut off
  const int smallest = std::max(1, std::min(sizes.top.height, sizes.touch.height));
  Group best = arranged(1, sizes, choice, Beside::Right);
  for (int scale = std::max(window.width, window.height) / smallest; scale >= 1; --scale) {
    const Group right = arranged(scale, sizes, choice, Beside::Right);
    const Group under = arranged(scale, sizes, choice, Beside::Under);
    if (fits(right, window, sizes.margin) || fits(under, window, sizes.margin)) {
      best = fits(right, window, sizes.margin) ? right : under;
      break;
    }
  }
  // Centred, the rest of the window a border (or, cut off, from the top
  // left's margin, so that much still shows)
  const int dx = std::max(sizes.margin, (window.width - best.size.width) / 2);
  const int dy = std::max(sizes.margin, (window.height - best.size.height) / 2);
  Layout layout = best.layout;
  for (Rect *rect : {&layout.top, &layout.touch, &layout.swapButton})
    if (!rect->empty())
      moveBy(*rect, dx, dy);
  return layout;
}

Size windowFor(int mainScale, const LayoutSizes &sizes, const ScreenChoice &choice) {
  const Group group = arranged(std::max(1, mainScale), sizes, choice, Beside::Right);
  return {group.size.width + 2 * sizes.margin, group.size.height + 2 * sizes.margin};
}

std::optional<Point> pixelOn(const Rect &rect, int scale, int x, int y) {
  if (!rect.contains(x, y) || scale < 1)
    return std::nullopt;
  return Point{(x - rect.x) / scale, (y - rect.y) / scale};
}

Press whatAPressDoes(const Layout &layout, const ScreenChoice &choice, int x, int y) {
  if (layout.swapButton.contains(x, y))
    return Press::Swap;
  if (layout.touch.contains(x, y))
    return choice.arrangement == Arrangement::BigAndSmall && choice.main != Screen::Touch
               ? Press::Swap
               : Press::Touch;
  return Press::Nothing;
}

std::optional<Point> MouseAsStylus::follow(bool down, int x, int y, const Layout &layout,
                                           ScreenChoice &choice) {
  if (!down) {
    held_ = Held::Nothing;
    return std::nullopt;
  }
  if (held_ == Held::Nothing) {
    switch (whatAPressDoes(layout, choice, x, y)) {
    case Press::Swap:
      choice.swap();
      held_ = Held::Other;
      break;
    case Press::Touch:
      held_ = Held::Touching;
      break;
    case Press::Nothing:
      held_ = Held::Other;
      break;
    }
  }
  if (held_ != Held::Touching)
    return std::nullopt;
  return pixelOn(layout.touch, layout.touchScale, x, y);
}

} // namespace ScratchPadd::ConsoleScreens
