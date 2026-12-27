// The input library without a pad: profiles and labels, presses counted
// and compared, the dead zone, each platform's device state made into a
// Gamepad (made-up states), and the keyboard laid onto the pad.
#include <ScratchPadd/Input/Devices.hpp>
#include <ScratchPadd/Input/Reader.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <map>
#include <optional>
#include <string_view>
#include <utility>

using namespace ScratchPadd::Input;

namespace {
// Linux's input-event-codes.h
constexpr int kEvSyn = 0, kEvKey = 1, kEvAbs = 3, kSynReport = 0, kSynDropped = 3;
constexpr int kBtnSouth = 0x130, kBtnEast = 0x131, kBtnTr = 0x137;
constexpr int kBtnNorthOrX = 0x133, kBtnWestOrY = 0x134; // (each two names for one code)
constexpr int kBtnDpadUp = 0x220;                        // (then down, left and right)
constexpr int kAbsX = 0x00, kAbsY = 0x01, kAbsZ = 0x02, kAbsRx = 0x03, kAbsRy = 0x04;
constexpr int kAbsHat0X = 0x10;

// What the test's pad source gives the Reader
Gamepad nextPad;
Gamepad testPad() { return nextPad; }

double lengthOf(Stick s) { return std::hypot(double(s.x), double(s.y)) / kStickFull; }
} // namespace

// The same button has the name on the pad in hand: the bottom face button
// is A on an Xbox pad, Cross on a PlayStation's, B on Nintendo's.
TEST(InputTest, LabelsFollowThePad) {
  EXPECT_STREQ(labelOf(Button::FaceBottom, Kind::Xbox), "A");
  EXPECT_STREQ(labelOf(Button::FaceBottom, Kind::PlayStation), "Cross");
  EXPECT_STREQ(labelOf(Button::FaceBottom, Kind::ThreeDs), "B");
  EXPECT_STREQ(labelOf(Button::FaceRight, Kind::Ds), "A");
  EXPECT_STREQ(labelOf(Button::FaceBottom, Kind::Keyboard), "K");
  EXPECT_STREQ(labelOf(Button::Start, Kind::SwitchPro), "+");
  EXPECT_STREQ(labelOf(Button::L, Kind::PlayStation), "L1");
  const Gamepad pad{.kind = Kind::PlayStation};
  EXPECT_STREQ(pad.labelOf(Button::FaceTop), "Triangle");
  // The keyboard's labels are the standard key map's keys
  const KeyMap standard = KeyMap::standard();
  for (std::size_t b = 0; b < kButtons; ++b)
    EXPECT_STREQ(labelOf(Button(b), Kind::Keyboard), standard.labelOf(Button(b))) << b;
  // What each has
  EXPECT_FALSE(profileOf(Kind::Ds).features & std::uint32_t(Feature::RightStick));
  EXPECT_TRUE(profileOf(Kind::NewThreeDs).features & std::uint32_t(Feature::RightStick));
  EXPECT_TRUE(profileOf(Kind::Xbox).features & std::uint32_t(Feature::AnalogTriggers));
}

// The Reader counts each press and release; a reader comparing its last
// copy with this one sees each once, whenever it reads, and two readers
// each see them all.
TEST(InputTest, PressesAreCountedForEveryReader) {
  Reader reader(testPad);
  nextPad = {.kind = Kind::Xbox};
  const Gamepad start = reader.read();
  Gamepad seenBySlowReader = start;

  nextPad.held = bitOf(Button::FaceBottom);
  const Gamepad first = reader.read();
  EXPECT_TRUE(Edges(start, first).pressed(Button::FaceBottom));
  nextPad.held = 0;
  const Gamepad second = reader.read();
  EXPECT_FALSE(Edges(first, second).pressed(Button::FaceBottom));
  EXPECT_TRUE(Edges(first, second).released(Button::FaceBottom));
  nextPad.held = bitOf(Button::FaceBottom) | bitOf(Button::Start);
  const Gamepad third = reader.read();

  // A reader that missed the reads in between still sees both presses
  const Edges slow(seenBySlowReader, third);
  EXPECT_EQ(slow.presses(Button::FaceBottom), 2u);
  EXPECT_EQ(slow.releases(Button::FaceBottom), 1u);
  EXPECT_TRUE(slow.pressed(Button::Start));
  EXPECT_EQ(slow.pressedBits(), bitOf(Button::FaceBottom) | bitOf(Button::Start));
  EXPECT_EQ(Edges(third, third).pressedBits(), 0u);

  // Across the counts wrapping round
  Gamepad before, after;
  before.presses[0] = 65535;
  after.presses[0] = 1;
  EXPECT_EQ(Edges(before, after).presses(Button(0)), 2u);
}

// Within the dead zone a stick is at rest; past it, it stretches to reach
// full again, keeping its direction.
TEST(InputTest, DeadZone) {
  EXPECT_EQ(lengthOf(withoutDeadZone(stickFrom(0.02f, -0.01f), 0.1f)), 0);
  EXPECT_NEAR(lengthOf(withoutDeadZone(stickFrom(1, 0), 0.1f)), 1.0, 1e-4);
  EXPECT_NEAR(lengthOf(withoutDeadZone(stickFrom(0.55f, 0), 0.1f)), 0.5, 1e-3);
  const Stick diagonal = withoutDeadZone(stickFrom(-0.4f, 0.4f), 0.1f);
  EXPECT_EQ(diagonal.x, -diagonal.y);
  EXPECT_NEAR(axis<double>(kStickFull), 1.0, 1e-9);
  EXPECT_NEAR(trigger<double>(65535), 1.0, 1e-9);
}

// The DS's and 3DS's keys, by position (Nintendo's A on the right); the
// DS's D-pad is its left stick too, the 3DS's circle pad its own.
TEST(InputTest, NintendoKeys) {
  using K = NintendoKeys;
  const Gamepad ds = fromNintendo(Kind::Ds, K::kA | K::kUp | K::kRight, 0, 0, 0, 0, {});
  EXPECT_TRUE(ds.isHeld(Button::FaceRight));
  EXPECT_FALSE(ds.isHeld(Button::FaceBottom));
  EXPECT_TRUE(ds.isHeld(Button::Up));
  EXPECT_NEAR(lengthOf(ds.left), 1.0, 1e-3);
  EXPECT_GT(ds.left.x, 0);
  EXPECT_GT(ds.left.y, 0);
  EXPECT_TRUE(ds.has(Feature::Touch));

  const Gamepad old = fromNintendo(Kind::ThreeDs, K::kB | K::kZl, 156, -78, 100, 0, {true, 10, 20});
  EXPECT_TRUE(old.isHeld(Button::FaceBottom));
  EXPECT_FALSE(old.isHeld(Button::ZL)); // (an old 3DS has no ZL)
  EXPECT_EQ(old.left.x, kStickFull);
  EXPECT_NEAR(axis<double>(old.left.y), -0.5, 1e-3);
  EXPECT_EQ(old.right.x, 0);
  EXPECT_TRUE(old.touch.down);
  EXPECT_EQ(old.touch.y, 20);

  const Gamepad n = fromNintendo(Kind::NewThreeDs, K::kZl, 0, 0, 0, 156, {});
  EXPECT_TRUE(n.isHeld(Button::ZL));
  EXPECT_EQ(n.leftTrigger, 65535);
  EXPECT_EQ(n.right.y, kStickFull);
}

// Apple's GameController: buttonA is the bottom one on every pad (Cross on
// a DualShock 4); the pad's kind from its product; a trigger counts as ZL
// or ZR once half pressed.
TEST(InputTest, GameController) {
  GameControllerState s{};
  s.productCategory = "DualShock 4";
  s.bottom = true;
  s.leftY = 1;
  s.rightX = -0.5f;
  s.leftTrigger = 0.64f;
  s.rightTrigger = 0.3f;
  s.hasOptions = true;
  s.options = true;
  const Gamepad pad = fromGameController(s);
  EXPECT_EQ(pad.kind, Kind::PlayStation);
  EXPECT_TRUE(pad.isHeld(Button::FaceBottom));
  EXPECT_STREQ(pad.labelOf(Button::FaceBottom), "Cross");
  EXPECT_TRUE(pad.isHeld(Button::Select));
  EXPECT_TRUE(pad.isHeld(Button::ZL));
  EXPECT_FALSE(pad.isHeld(Button::ZR));
  EXPECT_EQ(pad.left.y, kStickFull);
  EXPECT_NEAR(axis<double>(pad.right.x), -0.5, 1e-3);
  EXPECT_NEAR(trigger<double>(pad.leftTrigger), 0.64, 1e-3);
  EXPECT_EQ(kindOfProduct("Xbox Wireless Controller"), Kind::Xbox);
  EXPECT_EQ(kindOfProduct("DualSense"), Kind::PlayStation);
  EXPECT_EQ(kindOfProduct("Nintendo Switch Pro Controller"), Kind::SwitchPro);
  EXPECT_EQ(kindOfProduct("8BitDo"), Kind::Other);
}

// XInput's bits and numbers (an Xbox pad: A at the bottom)
TEST(InputTest, XInput) {
  const Gamepad pad = fromXInput({.buttons = 0x1000 | 0x0001 | 0x0100,
                                  .leftTrigger = 255,
                                  .rightTrigger = 10,
                                  .leftX = -32768,
                                  .leftY = 16384,
                                  .rightX = 0,
                                  .rightY = 32767});
  EXPECT_EQ(pad.kind, Kind::Xbox);
  EXPECT_TRUE(pad.isHeld(Button::FaceBottom));
  EXPECT_TRUE(pad.isHeld(Button::Up));
  EXPECT_TRUE(pad.isHeld(Button::L));
  EXPECT_TRUE(pad.isHeld(Button::ZL));
  EXPECT_FALSE(pad.isHeld(Button::ZR));
  EXPECT_EQ(pad.leftTrigger, 65535);
  EXPECT_EQ(pad.left.x, -kStickFull);
  EXPECT_EQ(pad.right.y, kStickFull);
}

// evdev: the kernel's buttons by position, sticks scaled from the device's
// ranges with y turned up, triggers, a hat D-pad, the kind by vendor
TEST(InputTest, Evdev) {
  EvdevPad sony(0x054c);
  EXPECT_EQ(sony.pad().kind, Kind::PlayStation);
  sony.setRange(0x00, {0, 255}); // ABS_X
  sony.setRange(0x01, {0, 255}); // ABS_Y
  sony.setRange(0x02, {0, 255}); // ABS_Z: the left trigger
  sony.apply(kEvKey, 0x130, 1);  // BTN_SOUTH
  sony.apply(kEvAbs, 0x00, 255);
  sony.apply(kEvAbs, 0x01, 0); // (pushed up: evdev's y grows downward)
  sony.apply(kEvAbs, 0x02, 255);
  sony.apply(kEvAbs, 0x11, -1); // ABS_HAT0Y: up
  EXPECT_TRUE(sony.pad().isHeld(Button::FaceBottom));
  EXPECT_EQ(sony.pad().left.x, kStickFull);
  EXPECT_EQ(sony.pad().left.y, kStickFull);
  EXPECT_EQ(sony.pad().leftTrigger, 65535);
  EXPECT_TRUE(sony.pad().isHeld(Button::Up));
  sony.apply(kEvKey, 0x130, 0);
  sony.apply(kEvAbs, 0x11, 0);
  EXPECT_FALSE(sony.pad().isHeld(Button::FaceBottom));
  EXPECT_FALSE(sony.pad().isHeld(Button::Up));
  EXPECT_EQ(EvdevPad(0x045e).pad().kind, Kind::Xbox);
  EXPECT_EQ(EvdevPad(0x1234).pad().kind, Kind::Other);
}

// The two face buttons whose codes have two names each. Xbox pads' driver
// (xpad.c) and Valve's (hid-steam.c) report X, on the left, as BTN_X, and Y, at
// the top, as BTN_Y;
// input-event-codes.h has those as BTN_NORTH and BTN_WEST, which PlayStation's
// and Nintendo's drivers report for the top button and the left.
TEST(InputTest, EvdevLeftAndTopButtons) {
  const auto heldBy = [](std::uint16_t vendor, std::string_view driver, int code) {
    EvdevPad pad(vendor, driver);
    pad.apply(kEvKey, code, 1);
    return pad.pad().held;
  };
  constexpr std::uint16_t kSony = 0x054c, kNintendo = 0x057e, kMicrosoft = 0x045e, kHori = 0x0f0d,
                          kValve = 0x28de;
  using Pad = std::pair<std::uint16_t, std::string_view>;
  for (const auto &[vendor, driver] :
       {Pad{kSony, "playstation"}, Pad{kSony, "sony"}, Pad{kSony, ""}, Pad{kNintendo, "nintendo"},
        Pad{kNintendo, ""}, Pad{kHori, "hid-generic"}, Pad{kHori, ""}}) {
    EXPECT_EQ(heldBy(vendor, driver, kBtnNorthOrX), bitOf(Button::FaceTop)) << vendor << driver;
    EXPECT_EQ(heldBy(vendor, driver, kBtnWestOrY), bitOf(Button::FaceLeft)) << vendor << driver;
  }
  // By USB, whoever made it; and by Bluetooth, where another driver passes on
  // the pad's own numbers, the same ones. Valve's, and the pad Steam makes of
  // another, which has no driver
  for (const auto &[vendor, driver] :
       {Pad{kMicrosoft, "xpad"}, Pad{kHori, "xpad"}, Pad{kMicrosoft, "microsoft"},
        Pad{kMicrosoft, ""}, Pad{kValve, "hid-steam"}, Pad{kValve, ""}}) {
    EXPECT_EQ(heldBy(vendor, driver, kBtnNorthOrX), bitOf(Button::FaceLeft)) << vendor << driver;
    EXPECT_EQ(heldBy(vendor, driver, kBtnWestOrY), bitOf(Button::FaceTop)) << vendor << driver;
  }
  // The other codes have one meaning on every pad
  for (int code = 0x120; code < 0x230; ++code)
    if (code != kBtnNorthOrX && code != kBtnWestOrY) {
      EXPECT_EQ(heldBy(kMicrosoft, "xpad", code), heldBy(kSony, "playstation", code)) << code;
    }
}

// The kernel keeps so many events for an app that isn't reading, then drops
// them and says so. What's left of the report they were cut in is passed
// over, and the pad's state asked for at its end, so a button let go
// meanwhile isn't held for good.
TEST(InputTest, EvdevStateIsReadAgainAfterLostEvents) {
  EvdevPad pad(0x054c, "playstation");
  pad.setRange(kAbsX, {0, 255});
  pad.setRange(kAbsZ, {0, 255});
  pad.setRange(kAbsHat0X, {-1, 1});
  EXPECT_TRUE(pad.apply(kEvKey, kBtnSouth, 1));
  EXPECT_TRUE(pad.apply(kEvAbs, kAbsHat0X, -1));
  EXPECT_TRUE(pad.apply(kEvSyn, kSynReport, 0));

  // Nobody reads: South and the D-pad are let go, East pressed, the stick
  // and the trigger moved
  EXPECT_TRUE(pad.apply(kEvSyn, kSynDropped, 0));
  EXPECT_TRUE(pad.apply(kEvKey, kBtnTr, 1));
  EXPECT_FALSE(pad.pad().isHeld(Button::R));
  EXPECT_FALSE(pad.apply(kEvSyn, kSynReport, 0));

  const std::map<std::pair<int, int>, int> now = {{{kEvKey, kBtnEast}, 1},
                                                  {{kEvAbs, kAbsX}, 255},
                                                  {{kEvAbs, kAbsZ}, 255},
                                                  {{kEvAbs, kAbsHat0X}, 0}};
  pad.setState([&](int type, int code) -> std::optional<int> {
    const auto found = now.find({type, code});
    if (found != now.end())
      return found->second;
    // (every button has a state; an axis the pad doesn't have, none)
    return type == kEvKey ? std::optional(0) : std::nullopt;
  });
  EXPECT_EQ(pad.pad().held, bitOf(Button::FaceRight));
  EXPECT_EQ(pad.pad().left.x, kStickFull);
  EXPECT_EQ(pad.pad().left.y, 0);
  EXPECT_EQ(pad.pad().leftTrigger, 65535);
  EXPECT_EQ(pad.pad().rightTrigger, 0);

  // The events after count as before
  EXPECT_TRUE(pad.apply(kEvKey, kBtnEast, 0));
  EXPECT_TRUE(pad.apply(kEvSyn, kSynReport, 0));
  EXPECT_EQ(pad.pad().held, 0u);
}

// A pad whose D-pad is buttons and that has no hat: the kernel gives 0 for an
// axis a pad hasn't got (EVIOCGABS, once it has any), which isn't a hat let go
TEST(InputTest, EvdevDirectionsHeldAsButtonsAreKeptAsTheStateIsRead) {
  for (const int held : {kBtnDpadUp, kBtnDpadUp + 1, kBtnDpadUp + 2, kBtnDpadUp + 3}) {
    EvdevPad pad(0x057e, "nintendo");
    for (const int stick : {kAbsX, kAbsY, kAbsRx, kAbsRy})
      pad.setRange(stick, {-100, 100});
    pad.setState([&](int type, int code) -> std::optional<int> {
      return type == kEvKey && code == held ? 1 : 0;
    });
    EXPECT_EQ(pad.pad().held,
              bitOf(static_cast<Button>(static_cast<int>(Button::Up) + (held - kBtnDpadUp))))
        << held;
    EXPECT_EQ(pad.pad().left.x, 0);
    EXPECT_EQ(pad.pad().right.y, 0);
    // (nor is an analogue trigger it hasn't got half pressed)
    EXPECT_EQ(pad.pad().leftTrigger, 0);
  }
}

// The keyboard through the standard map: keys held as buttons, WASD the
// left stick (a diagonal as long as straight), Alt half strength, the mouse
// as the right stick, a pad's own stick first
TEST(InputTest, Keyboard) {
  Reader reader(testPad);
  nextPad = {};
  Keyboard keys;
  keys.open = true;
  keys.set(Key::K, true);
  keys.set(Key::W, true);
  keys.set(Key::D, true);
  keys.set(Key::E, true);
  Gamepad pad = reader.read(&keys);
  EXPECT_EQ(pad.kind, Kind::Keyboard);
  EXPECT_TRUE(pad.isHeld(Button::FaceBottom));
  EXPECT_TRUE(pad.isHeld(Button::ZL));
  EXPECT_EQ(pad.leftTrigger, 65535);
  EXPECT_NEAR(lengthOf(pad.left), 1.0, 1e-3);
  EXPECT_EQ(pad.left.x, pad.left.y);

  keys.set(Key::LeftAlt, true);
  keys.set(Key::W, false);
  pad = reader.read(&keys);
  EXPECT_NEAR(axis<double>(pad.left.x), 0.5, 1e-3);
  EXPECT_EQ(pad.left.y, 0);

  // A pad's stick, when pushed, comes first; its kind is the pad's
  nextPad = {.kind = Kind::Xbox, .left = {-20000, 0}}; // (past the dead zone)
  pad = reader.read(&keys);
  EXPECT_EQ(pad.kind, Kind::Xbox);
  EXPECT_LT(pad.left.x, 0);
  EXPECT_TRUE(pad.isHeld(Button::FaceBottom)); // the keys still count

  // The mouse as the right stick, by how far the cursor moved
  KeyMap map = KeyMap::standard();
  map.mouseRightStick = 0.01f;
  reader.setKeyMap(map);
  nextPad = {};
  keys = {};
  keys.open = true;
  keys.cursorX = 100;
  reader.read(&keys);
  keys.cursorX = 150; // 50 points right, 0.5 of the stick
  keys.cursorY = -20; // and up
  pad = reader.read(&keys);
  EXPECT_NEAR(axis<double>(pad.right.x), 0.5, 1e-3);
  EXPECT_NEAR(axis<double>(pad.right.y), 0.2, 1e-3);

  // No pad and no keyboard: nothing
  EXPECT_EQ(reader.read().kind, Kind::None);
  EXPECT_STREQ(nameOf(Key::LeftShift), "Left Shift");
}

// Menu roles: Nintendo's pads confirm on the right and go back on the
// bottom; Xbox's, PlayStation's and the keyboard the other way; the options
// are left and top on all; the swap turns Confirm and Back round; and the
// prompt names the pad's own button
TEST(InputTest, MenuRolesFollowEachPadsConvention) {
  for (const Kind kind : {Kind::Ds, Kind::ThreeDs, Kind::NewThreeDs, Kind::SwitchPro}) {
    EXPECT_EQ(buttonFor(Role::Confirm, kind), Button::FaceRight);
    EXPECT_EQ(buttonFor(Role::Back, kind), Button::FaceBottom);
  }
  for (const Kind kind : {Kind::Xbox, Kind::PlayStation, Kind::Keyboard, Kind::Other}) {
    EXPECT_EQ(buttonFor(Role::Confirm, kind), Button::FaceBottom);
    EXPECT_EQ(buttonFor(Role::Back, kind), Button::FaceRight);
  }
  EXPECT_EQ(buttonFor(Role::Option1, Kind::Xbox), Button::FaceLeft);
  EXPECT_EQ(buttonFor(Role::Option2, Kind::Ds), Button::FaceTop);
  EXPECT_EQ(buttonFor(Role::Confirm, Kind::PlayStation, true), Button::FaceRight);
  Gamepad pad;
  pad.kind = Kind::Ds;
  EXPECT_STREQ(pad.labelOf(pad.buttonFor(Role::Confirm)), "A");
  pad.kind = Kind::PlayStation;
  EXPECT_STREQ(pad.labelOf(pad.buttonFor(Role::Confirm)), "Cross");
}
