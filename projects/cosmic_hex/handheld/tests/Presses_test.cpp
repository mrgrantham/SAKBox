// What's pressed, however it comes in (Presses): each press heard once as it
// goes down, and one that's done its work (on from a roll's number) heard no
// more till it's let go, whether it's a button, a touch, a key, a key's button
// of the pad a frame later, or a mouse button; another press meanwhile heard as
// ever; and START told from the rest, Esc being a desktop's
#include <CosmicHex/Handheld/DesktopKeys.hpp>
#include <CosmicHex/Handheld/Presses.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

using namespace CosmicHex::Handheld;
namespace Input = ScratchPadd::Input;
using Input::Button;
using Input::Key;

namespace {

// A person at the controls, and the app reading them a frame at a time: its
// keyboard laid onto the pad by another padd, which has the keys the app
// publishes to it only by the next frame (GamePadd)
class Controls {
public:
  Presses presses;

  void button(Button button, bool down) {
    const std::uint32_t bit = Input::bitOf(button);
    if (((held_ & bit) != 0) == down)
      return;
    held_ ^= bit;
  }
  void key(Key key, bool down) { now_.keys.set(key, down); }
  void left(bool down) { now_.left = down; }
  void right(bool down) { now_.right = down; }
  void touch(bool down) { now_.touch = down; }

  // A frame: what goes down in it used, if `used`
  void frame(bool used = false) {
    Input::Gamepad pad;
    pad.held = held_;
    Input::addKeyboard(pad, published_, DesktopKeys::keyMap(), 0, 0);
    for (std::size_t b = 0; b < Input::kButtons; ++b) {
      if (((pad.held & ~lastHeld_) >> b & 1) != 0)
        ++presses_[b];
      if (((lastHeld_ & ~pad.held) >> b & 1) != 0)
        ++releases_[b];
    }
    lastHeld_ = pad.held;
    pad.presses = presses_;
    pad.releases = releases_;
    now_.pad = pad;
    presses.read(now_);
    if (used)
      presses.use();
    published_ = presses.keys();
  }

private:
  Presses::Down now_;
  Input::Keyboard published_;
  std::uint32_t held_ = 0, lastHeld_ = 0;
  std::array<std::uint16_t, Input::kButtons> presses_{}, releases_{};
};

} // namespace

TEST(PressesTest, EachPressIsHeardOnceAsItGoesDown) {
  Controls controls;
  controls.frame();
  EXPECT_FALSE(controls.presses.wentDown());
  controls.button(Button::FaceRight, true);
  controls.frame();
  EXPECT_TRUE(controls.presses.wentDown());
  EXPECT_TRUE(controls.presses.buttons().pressed(Button::FaceRight));
  controls.frame();
  EXPECT_FALSE(controls.presses.wentDown());
  controls.key(Key::Home, true);
  controls.frame();
  EXPECT_TRUE(controls.presses.wentDown());
  EXPECT_TRUE(controls.presses.wentDown(Key::Home));
  controls.frame();
  EXPECT_FALSE(controls.presses.wentDown());
  for (const auto &way : {&Controls::left, &Controls::right, &Controls::touch}) {
    (controls.*way)(true);
    controls.frame();
    EXPECT_TRUE(controls.presses.wentDown());
    controls.frame();
    EXPECT_FALSE(controls.presses.wentDown());
    (controls.*way)(false);
    controls.frame();
    EXPECT_FALSE(controls.presses.wentDown());
  }
}

// A key is a button of the pad's a frame after it's a key: K went on from the
// number, and then paused the game being watched, or closed the tip showing
TEST(PressesTest, AUsedKeyIsNeverAButtonOfThePadsToo) {
  for (const bool used : {false, true}) {
    Controls controls;
    controls.frame();
    controls.key(Key::K, true);
    controls.frame(used);
    bool confirmed = controls.presses.buttons().pressed(Button::FaceBottom);
    for (int i = 0; i < 5; ++i) {
      controls.frame();
      confirmed = confirmed || controls.presses.buttons().pressed(Button::FaceBottom);
    }
    EXPECT_EQ(confirmed, !used);
    // (let go and pressed again, it's another press)
    controls.key(Key::K, false);
    controls.frame();
    controls.key(Key::K, true);
    controls.frame();
    EXPECT_TRUE(controls.presses.wentDown(Key::K));
    controls.frame();
    EXPECT_TRUE(controls.presses.buttons().pressed(Button::FaceBottom));
  }
}

// ...nor a command (Home and H, which put the board's view back)
TEST(PressesTest, AUsedKeyIsNoCommand) {
  Controls controls;
  controls.frame();
  controls.key(Key::H, true);
  controls.frame(true);
  EXPECT_FALSE(controls.presses.wentDown(Key::H));
  EXPECT_FALSE(controls.presses.wentDown());
  controls.frame();
  EXPECT_FALSE(controls.presses.wentDown(Key::H));
}

// ...nor a button one: L with X held went on from the number, and zoomed too
TEST(PressesTest, AUsedButtonIsntHeard) {
  Controls controls;
  controls.button(Button::FaceTop, true);
  controls.frame();
  controls.button(Button::L, true);
  controls.frame(true);
  EXPECT_EQ(controls.presses.buttons().pressedBits(), 0u);
  controls.frame();
  EXPECT_EQ(controls.presses.buttons().pressedBits(), 0u);
  controls.button(Button::L, false);
  controls.frame();
  controls.button(Button::L, true);
  controls.frame();
  EXPECT_TRUE(controls.presses.buttons().pressed(Button::L));
}

// ...nor a mouse button's drag or click, or a tap, which do theirs as they're
// let go: the right one turned the board's view with the first of its moves
TEST(PressesTest, AUsedMouseButtonOrTouchIsUpTillItsLetGo) {
  struct Way {
    void (Controls::*set)(bool);
    bool (Presses::*down)() const;
  };
  for (const Way &way :
       {Way{&Controls::left, &Presses::left}, Way{&Controls::right, &Presses::right},
        Way{&Controls::touch, &Presses::touch}}) {
    Controls controls;
    controls.frame();
    (controls.*way.set)(true);
    controls.frame(true);
    EXPECT_FALSE((controls.presses.*way.down)());
    for (int i = 0; i < 5; ++i) {
      controls.frame();
      EXPECT_FALSE((controls.presses.*way.down)());
      EXPECT_FALSE(controls.presses.wentDown());
    }
    (controls.*way.set)(false);
    controls.frame();
    EXPECT_FALSE((controls.presses.*way.down)());
    (controls.*way.set)(true);
    controls.frame();
    EXPECT_TRUE((controls.presses.*way.down)());
    EXPECT_TRUE(controls.presses.wentDown());
  }
}

// Only what went down in that frame is used: what was down already goes on (the
// board being turned by a right drag), and so does what's pressed next
TEST(PressesTest, OtherPressesAreHeardAsEver) {
  Controls controls;
  controls.right(true);
  controls.key(Key::Left, true);
  controls.frame();
  controls.key(Key::K, true);
  controls.frame(true);
  EXPECT_TRUE(controls.presses.right());
  EXPECT_TRUE(controls.presses.keys().isDown(Key::Left));
  EXPECT_FALSE(controls.presses.keys().isDown(Key::K));
  controls.key(Key::Space, true);
  controls.frame();
  EXPECT_TRUE(controls.presses.wentDown());
  EXPECT_TRUE(controls.presses.wentDown(Key::Space));
}

// START pauses whatever shows, and so does a desktop's Esc
TEST(PressesTest, StartAndEscAreToldFromTheRest) {
  Controls controls;
  controls.frame();
  controls.button(Button::FaceRight, true);
  controls.key(Key::Space, true);
  controls.frame();
  EXPECT_FALSE(controls.presses.toPause());
  controls.button(Button::Start, true);
  controls.frame();
  EXPECT_TRUE(controls.presses.toPause());
  controls.frame();
  EXPECT_FALSE(controls.presses.toPause());
  controls.key(Key::Escape, true);
  controls.frame();
  EXPECT_TRUE(controls.presses.toPause());
}

// A command's press of a button, or its tap (the app's: DesktopKeys), is heard in
// the frame it's made, and once, what's read next saying so too
TEST(PressesTest, ACommandsPressIsHeardOnce) {
  Controls controls;
  controls.frame();
  controls.presses.press(Button::Start);
  EXPECT_TRUE(controls.presses.buttons().pressed(Button::Start));
  controls.presses.tap();
  EXPECT_TRUE(controls.presses.touch());
  controls.presses.read({.pad = controls.presses.pad(), .touch = true});
  EXPECT_FALSE(controls.presses.wentDown());
  EXPECT_TRUE(controls.presses.touch());
}
