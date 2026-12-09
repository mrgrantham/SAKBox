// A desktop's keys as the game's commands (DesktopKeys): each key's
// command, the pad's keys left without them, and what each does in a game
// (a tap where the board's button is, so the rules check it as a touch;
// pressed again, the screen it opened closed) and out of one
#include <CosmicHex/Handheld/DesktopKeys.hpp>

#include "TestTables.hpp"

#include <gtest/gtest.h>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using namespace CosmicHex::Handheld::DesktopKeys;
using ScratchPadd::Input::Button;
using ScratchPadd::Input::Key;

namespace {

constexpr int kWidth = 320, kHeight = 240;

// The touch panel on your move at the first main part of a turn
BottomScreen onYourMove() {
  const State state = TestTables::atFirstMain();
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  return screen;
}

std::optional<Button> buttonOfKey(const ScratchPadd::Input::KeyMap &map, Key key) {
  for (const auto &[bound, button] : map.buttons)
    if (bound == key)
      return button;
  return std::nullopt;
}

} // namespace

TEST(DesktopKeysTest, EachKeysCommand) {
  EXPECT_EQ(commandFor(Key::Space), Command::Roll);
  EXPECT_EQ(commandFor(Key::Enter), Command::EndTurn);
  EXPECT_EQ(commandFor(Key::B), Command::Build);
  EXPECT_EQ(commandFor(Key::T), Command::Trade);
  EXPECT_EQ(commandFor(Key::C), Command::Cards);
  EXPECT_EQ(commandFor(Key::L), Command::Log);
  EXPECT_EQ(commandFor(Key::Tab), Command::NextPlayer);
  EXPECT_EQ(commandFor(Key::Escape), Command::Pause);
  EXPECT_EQ(commandFor(Key::Home), Command::HomeView);
  EXPECT_EQ(commandFor(Key::H), Command::HomeView);
  EXPECT_EQ(commandFor(Key::K), std::nullopt);
  EXPECT_EQ(commandFor(Key::W), std::nullopt);
}

// The pad keeps none of the commands' keys; the arrows are its D-pad, K
// and Backspace a keyboard's Confirm and Back
TEST(DesktopKeysTest, ThePadsKeysLeaveTheCommandsAlone) {
  const ScratchPadd::Input::KeyMap map = keyMap();
  for (const auto &[key, command] : kKeys) {
    EXPECT_EQ(buttonOfKey(map, key), std::nullopt) << ScratchPadd::Input::nameOf(key);
  }
  EXPECT_EQ(buttonOfKey(map, Key::Up), Button::Up);
  EXPECT_EQ(buttonOfKey(map, Key::Down), Button::Down);
  EXPECT_EQ(buttonOfKey(map, Key::Left), Button::Left);
  EXPECT_EQ(buttonOfKey(map, Key::Right), Button::Right);
  EXPECT_EQ(buttonOfKey(map, Key::K), Button::FaceBottom);
  EXPECT_EQ(buttonOfKey(map, Key::Backspace), Button::FaceRight);
  EXPECT_EQ(buttonOfKey(map, Key::I), Button::FaceTop);
  EXPECT_EQ(buttonOfKey(map, Key::F), std::nullopt); // (the old D-pad's)
  EXPECT_EQ(ScratchPadd::Input::buttonFor(ScratchPadd::Input::Role::Confirm,
                                          ScratchPadd::Input::Kind::Keyboard),
            Button::FaceBottom);
}

// On the board, each presses its button where it is
TEST(DesktopKeysTest, InAGameTheKeysTapTheBoardsButtons) {
  const BottomScreen screen = onYourMove();
  for (const auto &[command, button] :
       {std::pair{Command::Build, BoardButtons::Button::Build},
        std::pair{Command::NextPlayer, BoardButtons::Button::OtherPlayers},
        std::pair{Command::EndTurn, BoardButtons::Button::EndTurn}}) {
    const std::optional<std::array<int, 2>> at = screen.buttonAt(button);
    ASSERT_TRUE(at.has_value()) << static_cast<int>(button);
    EXPECT_EQ(effectOf(command, &screen), Effect{.tap = at});
  }
}

// What can't be pressed now does nothing (no roll waits for you, no cards
// held)
TEST(DesktopKeysTest, WhatCantBePressedDoesNothing) {
  const BottomScreen screen = onYourMove();
  EXPECT_EQ(screen.buttonAt(BoardButtons::Button::Roll), std::nullopt);
  EXPECT_EQ(effectOf(Command::Roll, &screen), Effect{});
  EXPECT_EQ(screen.buttonAt(BoardButtons::Button::Cards), std::nullopt);
  EXPECT_EQ(effectOf(Command::Cards, &screen), Effect{});
}

// Space presses Roll when your roll waits
TEST(DesktopKeysTest, SpaceRollsWhenYourRollWaits) {
  const State state = TestTables::atFirstMain();
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), false, true);
  const std::optional<std::array<int, 2>> roll = screen.buttonAt(BoardButtons::Button::Roll);
  ASSERT_TRUE(roll.has_value());
  EXPECT_EQ(effectOf(Command::Roll, &screen), Effect{.tap = roll});
}

// The screen a key opened: the key again closes it (Back), Enter confirms
// on it, and the other screens' keys wait for it to close
TEST(DesktopKeysTest, PressedAgainItsScreenCloses) {
  BottomScreen screen = onYourMove();
  const std::optional<std::array<int, 2>> build = screen.buttonAt(BoardButtons::Button::Build);
  ASSERT_TRUE(build.has_value());
  screen.tap((*build)[0], (*build)[1], std::nullopt);
  ASSERT_EQ(screen.mode(), BottomScreen::Mode::Build);
  EXPECT_EQ(effectOf(Command::Build, &screen), Effect{.press = PadPress::Back});
  EXPECT_EQ(effectOf(Command::EndTurn, &screen), Effect{.press = PadPress::Confirm});
  EXPECT_EQ(effectOf(Command::Trade, &screen), Effect{});
}

// Tab on the other players' tabs: the next player's
TEST(DesktopKeysTest, TabStepsThroughThePlayers) {
  BottomScreen screen = onYourMove();
  const std::optional<std::array<int, 2>> others =
      screen.buttonAt(BoardButtons::Button::OtherPlayers);
  ASSERT_TRUE(others.has_value());
  screen.tap((*others)[0], (*others)[1], std::nullopt);
  ASSERT_EQ(screen.mode(), BottomScreen::Mode::Others);
  EXPECT_EQ(effectOf(Command::NextPlayer, &screen), Effect{.press = PadPress::Right});
}

TEST(DesktopKeysTest, EscPausesAndRightClickGoesBack) {
  const BottomScreen screen = onYourMove();
  EXPECT_EQ(effectOf(Command::Pause, &screen), Effect{.press = PadPress::Start});
  EXPECT_EQ(effectOf(Command::Back, &screen), Effect{.press = PadPress::Back});
  EXPECT_EQ(effectOf(Command::HomeView, &screen), Effect{}); // (the app's own)
}

// Out of a game: Space and Enter confirm, Esc goes back (paused: on again),
// the game's keys do nothing
TEST(DesktopKeysTest, OffTheGameTheyreAMenusKeys) {
  EXPECT_EQ(effectOf(Command::Roll, nullptr), Effect{.press = PadPress::Confirm});
  EXPECT_EQ(effectOf(Command::EndTurn, nullptr), Effect{.press = PadPress::Confirm});
  EXPECT_EQ(effectOf(Command::Pause, nullptr), Effect{.press = PadPress::Back});
  EXPECT_EQ(effectOf(Command::Pause, nullptr, true), Effect{.press = PadPress::Start});
  EXPECT_EQ(effectOf(Command::Build, nullptr), Effect{});
  EXPECT_EQ(effectOf(Command::Back, nullptr), Effect{.press = PadPress::Back});
}
