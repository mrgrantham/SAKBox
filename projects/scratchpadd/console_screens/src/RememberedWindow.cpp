// RememberedWindow.cpp - what a desktop's one window keeps between runs, as
// lines of words (RememberedWindow.hpp)
#include <ScratchPadd/ConsoleScreens/RememberedWindow.hpp>

#include <charconv>

namespace ScratchPadd::ConsoleScreens {

namespace {

// Two whole numbers as "A,B" (none: not that)
std::optional<Point> pairFrom(std::string_view words) {
  const std::size_t comma = words.find(',');
  if (comma == std::string_view::npos)
    return std::nullopt;
  const auto number = [](std::string_view digits) -> std::optional<int> {
    int value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    if (digits.empty() || error != std::errc{} || end != digits.data() + digits.size())
      return std::nullopt;
    return value;
  };
  const std::optional<int> a = number(words.substr(0, comma)), b = number(words.substr(comma + 1));
  if (!a || !b)
    return std::nullopt;
  return Point{*a, *b};
}

// One line's setting kept in `window`, if it's one understood
void take(std::string_view name, std::string_view value, RememberedWindow &window) {
  ScreenChoice &screens = window.screens;
  if (name == "layout" && (value == "desktop" || value == "two-screens")) {
    window.layout = value == "desktop" ? WindowLayout::Desktop : WindowLayout::TwoScreens;
  } else if (name == "ui-size") {
    if (const std::optional<int> size = uiSizeNamed(value))
      window.uiSize = size;
  } else if (name == "big" && (value == "top" || value == "touch")) {
    screens.main = value == "top" ? Screen::Top : Screen::Touch;
  } else if (name == "arrangement" && (value == "big-and-small" || value == "side-by-side")) {
    screens.arrangement =
        value == "big-and-small" ? Arrangement::BigAndSmall : Arrangement::SideBySide;
  } else if (name == "small" && (value == "shown" || value == "hidden")) {
    screens.smallHidden = value == "hidden";
  } else if (name == "small-scale") {
    screens.small = smallSizeNamed(value).value_or(screens.small);
  } else if (name == "size") {
    // (a window has some size: nothing, or less, isn't one)
    if (const std::optional<Point> size = pairFrom(value); size && size->x > 0 && size->y > 0)
      window.size = Size{size->x, size->y};
  } else if (name == "at") {
    if (const std::optional<Point> at = pairFrom(value))
      window.at = at;
  }
}

} // namespace

std::string toText(const RememberedWindow &window) {
  const ScreenChoice &screens = window.screens;
  std::string text;
  text += std::string("layout ") +
          (window.layout == WindowLayout::Desktop ? "desktop" : "two-screens") + "\n";
  if (window.uiSize)
    text += "ui-size " + std::to_string(*window.uiSize) + "\n";
  text += std::string("big ") + (screens.main == Screen::Top ? "top" : "touch") + "\n";
  text += std::string("arrangement ") +
          (screens.arrangement == Arrangement::BigAndSmall ? "big-and-small" : "side-by-side") +
          "\n";
  text += std::string("small ") + (screens.smallHidden ? "hidden" : "shown") + "\n";
  text += "small-scale " + nameOf(screens.small) + "\n";
  if (window.size)
    text += "size " + std::to_string(window.size->width) + "," +
            std::to_string(window.size->height) + "\n";
  if (window.at)
    text += "at " + std::to_string(window.at->x) + "," + std::to_string(window.at->y) + "\n";
  return text;
}

RememberedWindow fromText(std::string_view text, const RememberedWindow &otherwise) {
  RememberedWindow window = otherwise;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    std::string_view line = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    if (!line.empty() && line.back() == '\r')
      line.remove_suffix(1);
    const std::size_t space = line.find(' ');
    if (space != std::string_view::npos)
      take(line.substr(0, space), line.substr(space + 1), window);
  }
  return window;
}

} // namespace ScratchPadd::ConsoleScreens
