// DesktopKeys.hpp - a desktop's keyboard as the game's commands (the
// owner's keys), each pressing the game's own button where it is, as a touch
// there would, so the rules' checks and the "no" feedback are the same:
//
//   Space        Roll
//   Enter        End turn; on a choosing screen or while placing, Confirm
//   B T C L      Build, Trade, Cards, Log (pressed again: closed, as Back)
//   Tab          the other players, then the next one
//   Esc          pause, and on again; off the game, Back
//   Home, H      the board's view back as the game has it (the app's own:
//                ViewControl, no button pressed)
//   right click  Back (the app's: ConsoleScreens::pointer)
//
// Off the board (the menus, paused) Space and Enter are Confirm. The rest of
// the keyboard is the pad's (keyMap): the arrows the D-pad, K Confirm and
// Backspace Back (a keyboard's pad: Input::buttonFor), J and I the other
// face buttons (I held zooms the map), WASD the stick, Q O E U the shoulders.
// Desktops only: a console's program never calls these (kOnADesktop), and
// as they're inline nothing of them is in it.
//
//   if (const auto command = DesktopKeys::commandFor(key))
//     apply(DesktopKeys::effectOf(*command, inAGame ? &screen : nullptr, paused));
#pragma once

#include <CosmicHex/Handheld/BoardButtons.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace CosmicHex::Handheld::DesktopKeys {

enum class Command { Roll, EndTurn, Build, Trade, Cards, Log, NextPlayer, Pause, Back, HomeView };

// Each command's key (Back's is the mouse's right button)
inline constexpr std::array<std::pair<ScratchPadd::Input::Key, Command>, 10> kKeys{{
    {ScratchPadd::Input::Key::Space, Command::Roll},
    {ScratchPadd::Input::Key::Enter, Command::EndTurn},
    {ScratchPadd::Input::Key::B, Command::Build},
    {ScratchPadd::Input::Key::T, Command::Trade},
    {ScratchPadd::Input::Key::C, Command::Cards},
    {ScratchPadd::Input::Key::L, Command::Log},
    {ScratchPadd::Input::Key::Tab, Command::NextPlayer},
    {ScratchPadd::Input::Key::Escape, Command::Pause},
    {ScratchPadd::Input::Key::Home, Command::HomeView},
    {ScratchPadd::Input::Key::H, Command::HomeView},
}};

inline std::optional<Command> commandFor(ScratchPadd::Input::Key key) {
  const auto *at = std::find_if(kKeys.begin(), kKeys.end(),
                                [key](const auto &bound) { return bound.first == key; });
  return at == kKeys.end() ? std::nullopt : std::optional<Command>(at->second);
}

// The pad's keys on a desktop: the standard map (KeyMap::standard) without
// the commands' keys, the arrows the D-pad in place of T F G H, and
// Backspace the face button L was (a keyboard's Back)
inline ScratchPadd::Input::KeyMap keyMap() {
  using ScratchPadd::Input::Button;
  using ScratchPadd::Input::Key;
  ScratchPadd::Input::KeyMap map = ScratchPadd::Input::KeyMap::standard();
  std::erase_if(map.buttons, [](const auto &bound) {
    const auto [key, button] = bound;
    return commandFor(key) || button == Button::Up || button == Button::Down ||
           button == Button::Left || button == Button::Right || button == Button::FaceRight ||
           button == Button::Start || button == Button::Select;
  });
  for (const auto &bound :
       {std::pair{Key::Up, Button::Up}, std::pair{Key::Down, Button::Down},
        std::pair{Key::Left, Button::Left}, std::pair{Key::Right, Button::Right},
        std::pair{Key::Backspace, Button::FaceRight}})
    map.buttons.push_back(bound);
  return map;
}

// What a command does: a tap where one of the board's buttons is (its
// middle, on the touch panel), or a button of the pad pressed
enum class PadPress { Confirm, Back, Start, Right };
struct Effect {
  std::optional<std::array<int, 2>> tap;
  std::optional<PadPress> press;
  bool operator==(const Effect &) const = default;
};

namespace Detail {

// The touch panel's screen each command opens (none: Roll, End turn...)
inline std::optional<BottomScreen::Mode> screenOf(Command command) {
  switch (command) {
  case Command::Build:
    return BottomScreen::Mode::Build;
  case Command::Trade:
    return BottomScreen::Mode::Trade;
  case Command::Cards:
    return BottomScreen::Mode::Cards;
  case Command::Log:
    return BottomScreen::Mode::Log;
  case Command::NextPlayer:
    return BottomScreen::Mode::Others;
  default:
    return std::nullopt;
  }
}

inline std::optional<BoardButtons::Button> buttonOf(Command command) {
  switch (command) {
  case Command::Roll:
    return BoardButtons::Button::Roll;
  case Command::EndTurn:
    return BoardButtons::Button::EndTurn;
  case Command::Build:
    return BoardButtons::Button::Build;
  case Command::Trade:
    return BoardButtons::Button::Trade;
  case Command::Cards:
    return BoardButtons::Button::Cards;
  case Command::Log:
    return BoardButtons::Button::Log;
  case Command::NextPlayer:
    return BoardButtons::Button::OtherPlayers;
  default:
    return std::nullopt;
  }
}

} // namespace Detail

// What `command` does now: in a game, with its touch panel `screen`; out of
// one (`screen` null: the menus, the results, paused), as a menu's keys
inline Effect effectOf(Command command, const BottomScreen *screen, bool paused = false) {
  if (command == Command::HomeView)
    return {}; // (the app's own: its view of the board)
  if (command == Command::Back)
    return {.press = PadPress::Back};
  if (command == Command::Pause)
    return {.press = screen || paused ? PadPress::Start : PadPress::Back};
  if (!screen)
    return command == Command::Roll || command == Command::EndTurn
               ? Effect{.press = PadPress::Confirm}
               : Effect{};
  const BottomScreen::Mode mode = screen->mode();
  // (the screen a command opens, open: next player's tab, or closed)
  if (const std::optional<BottomScreen::Mode> opens = Detail::screenOf(command);
      opens && mode == *opens)
    return {.press = command == Command::NextPlayer ? PadPress::Right : PadPress::Back};
  // (Enter on a choosing screen, or with a place chosen: Confirm)
  if (command == Command::EndTurn &&
      (screen->coversBoard() || (mode == BottomScreen::Mode::Placing && screen->chosenPlacement())))
    return {.press = PadPress::Confirm};
  if (const std::optional<BoardButtons::Button> button = Detail::buttonOf(command))
    if (const std::optional<std::array<int, 2>> at = screen->buttonAt(*button))
      return {.tap = at};
  return {};
}

} // namespace CosmicHex::Handheld::DesktopKeys
