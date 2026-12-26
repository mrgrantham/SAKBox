// The web's input snapshot (WebSnapshot.hpp), without a browser: what the
// page's handlers write, read back as the pad, the keyboard and key presses.
#include <ScratchPadd/Input/WebSnapshot.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <thread>
#include <vector>

using namespace ScratchPadd::Input;

namespace {
int numberOf(Button button) { return static_cast<int>(button); }
int numberOf(Key key) { return static_cast<int>(key); }
} // namespace

// No pad until a button or a pad is reported; then a pad of Kind::Other with
// the buttons held, and none once they're up again (with no pad connected)
TEST(WebSnapshotTest, ButtonsMakeAPad) {
  WebSnapshot page;
  EXPECT_EQ(page.pad().kind, Kind::None);
  page.setButton(numberOf(Button::Up), true);
  page.setButton(numberOf(Button::FaceBottom), true);
  const Gamepad pad = page.pad();
  EXPECT_EQ(pad.kind, Kind::Other);
  EXPECT_TRUE(pad.isHeld(Button::Up));
  EXPECT_TRUE(pad.isHeld(Button::FaceBottom));
  EXPECT_FALSE(pad.has(Feature::AnalogTriggers)); // (the page doesn't report them)
  page.setButton(numberOf(Button::Up), false);
  page.setButton(numberOf(Button::FaceBottom), false);
  EXPECT_EQ(page.pad().kind, Kind::None);
  page.setGamepad(true);
  EXPECT_EQ(page.pad().kind, Kind::Other);
}

// A number that isn't a button, a key or a mouse button changes nothing
TEST(WebSnapshotTest, IgnoresNumbersOutOfRange) {
  WebSnapshot page;
  for (const int number : {-1, static_cast<int>(kButtons), 32, 1000})
    page.setButton(number, true);
  EXPECT_EQ(page.pad().kind, Kind::None);
  for (const int number : {-1, static_cast<int>(kKeys), 1000})
    page.setKey(number, true);
  EXPECT_EQ(page.keyboard().down, Keyboard{}.down);
  EXPECT_TRUE(page.takePresses().empty());
  page.setMouse(5, 6, 3, true);
  page.setMouse(5, 6, -2, true);
  for (int button = 0; button < 3; button++)
    EXPECT_FALSE(page.mouseButtonDown(button)) << button;
}

// A key going down is held and queued as a press once: the browser's repeats
// while it's held aren't presses, and taking the presses empties the queue
TEST(WebSnapshotTest, AKeyIsPressedOnce) {
  WebSnapshot page;
  page.setKey(numberOf(Key::Escape), true);
  page.setKey(numberOf(Key::Escape), true); // (a repeat)
  page.setKey(numberOf(Key::X), true);
  EXPECT_TRUE(page.keyboard().isDown(Key::Escape));
  EXPECT_TRUE(page.keyboard().open);
  EXPECT_EQ(page.takePresses(), (std::vector<Key>{Key::Escape, Key::X}));
  EXPECT_TRUE(page.takePresses().empty());
  page.setKey(numberOf(Key::Escape), false);
  EXPECT_FALSE(page.keyboard().isDown(Key::Escape));
  EXPECT_TRUE(page.takePresses().empty()); // (a key going up isn't a press)
  page.setKey(numberOf(Key::Escape), true);
  EXPECT_EQ(page.takePresses(), (std::vector<Key>{Key::Escape}));
}

// Presses nobody takes stop queuing at kMaxPresses
TEST(WebSnapshotTest, PressesWaitingAreBounded) {
  WebSnapshot page;
  for (std::size_t i = 0; i < 2 * WebSnapshot::kMaxPresses; i++) {
    page.setKey(numberOf(Key::A), true);
    page.setKey(numberOf(Key::A), false);
  }
  EXPECT_EQ(page.takePresses().size(), WebSnapshot::kMaxPresses);
}

// The cursor moves with every pointer event; a button is held from its down
// to its up
TEST(WebSnapshotTest, TheMouse) {
  WebSnapshot page;
  page.setMouse(10, 20, -1, false);
  EXPECT_EQ(page.keyboard().cursorX, 10);
  EXPECT_EQ(page.keyboard().cursorY, 20);
  page.setMouse(11, 21, 0, true);
  EXPECT_TRUE(page.mouseButtonDown(0));
  EXPECT_FALSE(page.mouseButtonDown(1));
  page.setMouse(12, 22, -1, false); // (a move keeps it held)
  EXPECT_TRUE(page.mouseButtonDown(0));
  page.setMouse(12, 22, 0, false);
  EXPECT_FALSE(page.mouseButtonDown(0));
}

// In the build with threads the page's handlers write on the browser's own
// thread as the app reads on a worker: every press is taken once, and none
// is seen half written
TEST(WebSnapshotTest, ThePageWritesWhileTheAppReads) {
  constexpr int kPresses = 20'000;
  WebSnapshot page;
  std::atomic<std::size_t> taken{0};
  std::atomic<bool> written{false};
  std::thread browser([&] {
    for (int i = 0; i < kPresses; ++i) {
      // (kept to fewer than are dropped with nobody taking them)
      while (static_cast<std::size_t>(i) >= taken + WebSnapshot::kMaxPresses / 2)
        std::this_thread::yield();
      page.setKey(numberOf(Key::A), true);
      page.setKey(numberOf(Key::A), false);
      page.setMouse(i, i, -1, false);
    }
    written = true;
  });
  int halfMoved = 0;
  for (bool last = false; !last;) {
    last = written;
    for (const Key key : page.takePresses())
      taken += key == Key::A ? 1 : 0;
    const Keyboard keyboard = page.keyboard();
    halfMoved += keyboard.cursorX == keyboard.cursorY ? 0 : 1;
  }
  browser.join();
  EXPECT_EQ(taken, static_cast<std::size_t>(kPresses));
  EXPECT_EQ(halfMoved, 0);
}

// The sticks and the touch screen, as the page reports them
TEST(WebSnapshotTest, SticksAndTouch) {
  WebSnapshot page;
  page.setGamepad(true);
  page.setStick(0, 100, -200);
  page.setStick(1, -300, 400);
  page.setStick(2, 1, 1); // (no third stick)
  page.setTouch(true, 30, 40);
  const Gamepad pad = page.pad();
  EXPECT_EQ(pad.left.x, 100);
  EXPECT_EQ(pad.left.y, -200);
  EXPECT_EQ(pad.right.x, -300);
  EXPECT_EQ(pad.right.y, 400);
  EXPECT_TRUE(pad.touch.down);
  EXPECT_EQ(pad.touch.x, 30);
}
