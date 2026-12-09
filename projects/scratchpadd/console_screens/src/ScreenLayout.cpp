// ScreenLayout.cpp - where a console's two screens go in one desktop window
// (ScreenLayout.hpp)
#include <ScratchPadd/ConsoleScreens/ScreenLayout.hpp>

#include <algorithm>
#include <charconv>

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
// button under it) or under it (the button to its right), the small screen
// and its button together centred along the big one's side, so no corner
// of the window is left empty. Hidden, the small screen takes no room; the
// button stays, centred alone
Group bigAndSmall(int scale, const LayoutSizes &sizes, const ScreenChoice &choice, Beside beside) {
  const Screen small = otherThan(choice.main);
  const int smallScale =
      choice.smallHidden ? 0 : smallScaleFor(scale, choice.small, sizes.pixelsPerPoint);
  const Size big = scaled(sizeOf(sizes, choice.main), scale);
  const Size little = scaled(sizeOf(sizes, small), smallScale);
  const Size button = sizes.button;
  const int gap = sizes.margin;
  // (the gap between the small screen and its button, when it's shown)
  const int between = choice.smallHidden ? 0 : gap;
  Group group;
  Rect bigRect, littleRect, buttonRect;
  if (beside == Beside::Right) {
    // The small screen over its button, a column right of the big one
    const Size column{std::max(little.width, button.width),
                      little.height + between + button.height};
    const int left = big.width + gap;
    group.size = {left + column.width, std::max(big.height, column.height)};
    const int columnTop = (group.size.height - column.height) / 2;
    bigRect = {0, (group.size.height - big.height) / 2, big.width, big.height};
    littleRect = {left + (column.width - little.width) / 2, columnTop, little.width, little.height};
    buttonRect = {left + (column.width - button.width) / 2, columnTop + little.height + between,
                  button.width, button.height};
  } else {
    // The small screen then its button, a row under the big one
    const Size row{little.width + between + button.width, std::max(little.height, button.height)};
    const int top = big.height + gap;
    group.size = {std::max(big.width, row.width), top + row.height};
    const int rowLeft = (group.size.width - row.width) / 2;
    bigRect = {(group.size.width - big.width) / 2, 0, big.width, big.height};
    littleRect = {rowLeft, top + (row.height - little.height) / 2, little.width, little.height};
    buttonRect = {rowLeft + little.width + between, top + (row.height - button.height) / 2,
                  button.width, button.height};
  }
  place(group.layout, choice.main, bigRect, scale);
  place(group.layout, small, littleRect, smallScale);
  group.layout.swapButton = buttonRect;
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

int smallScaleFor(int bigScale, const SmallSize &small, int pixelsPerPoint) {
  const int wanted = [&] {
    switch (small.rule) {
    case SmallSize::Rule::SameAsTheBig:
      return bigScale;
    case SmallSize::Rule::Points:
      return small.points * pixelsPerPoint;
    case SmallSize::Rule::HalfTheBig:
      break;
    }
    return bigScale / 2;
  }();
  return std::max(1, std::min(wanted, bigScale));
}

std::optional<SmallSize> smallSizeNamed(std::string_view name) {
  if (name == "half")
    return SmallSize{};
  if (name == "same")
    return SmallSize{.rule = SmallSize::Rule::SameAsTheBig};
  int points = 0;
  const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), points);
  if (error != std::errc{} || end != name.data() + name.size() || points < 1 || points > 8)
    return std::nullopt;
  return SmallSize{.rule = SmallSize::Rule::Points, .points = points};
}

std::string nameOf(const SmallSize &small) {
  switch (small.rule) {
  case SmallSize::Rule::SameAsTheBig:
    return "same";
  case SmallSize::Rule::Points:
    return std::to_string(small.points);
  case SmallSize::Rule::HalfTheBig:
    break;
  }
  return "half";
}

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
