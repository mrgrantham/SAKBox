#include <ScratchPadd/Input/Devices.hpp>

#include <algorithm>
#include <cmath>

namespace ScratchPadd::Input {

namespace {

std::int16_t toAxis(float value) {
  return static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * kStickFull));
}
std::uint16_t toTrigger(float value) {
  return static_cast<std::uint16_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 65535.0f));
}
void hold(Gamepad &pad, Button button, bool down) {
  if (down)
    pad.held |= bitOf(button);
}
std::uint32_t featuresOf(Kind kind) { return profileOf(kind).features; }

} // namespace

#if !defined(__NDS__)
bool readPlatformPresses(std::array<std::uint16_t, kButtons> &,
                         std::array<std::uint16_t, kButtons> &) {
  return false; // (the Reader counts them)
}
#endif

Stick stickFrom(float x, float y) { return {toAxis(x), toAxis(y)}; }

Stick withoutDeadZone(Stick stick, float deadZone) {
  if (stick.x == 0 && stick.y == 0)
    return stick;
  const float x = static_cast<float>(stick.x) / kStickFull,
              y = static_cast<float>(stick.y) / kStickFull;
  const float length = std::sqrt(x * x + y * y);
  if (length <= deadZone)
    return {};
  const float reach = std::min(1.0f, (length - deadZone) / (1.0f - deadZone));
  return stickFrom(x / length * reach, y / length * reach);
}

Gamepad fromNintendo(Kind kind, std::uint32_t held, int circleX, int circleY, int cStickX,
                     int cStickY, Touch touch) {
  using K = NintendoKeys;
  Gamepad pad{.kind = kind, .features = featuresOf(kind)};
  // By position: Nintendo's A is the right button, B the bottom
  hold(pad, Button::FaceRight, held & K::kA);
  hold(pad, Button::FaceBottom, held & K::kB);
  hold(pad, Button::FaceTop, held & K::kX);
  hold(pad, Button::FaceLeft, held & K::kY);
  hold(pad, Button::L, held & K::kL);
  hold(pad, Button::R, held & K::kR);
  hold(pad, Button::Start, held & K::kStart);
  hold(pad, Button::Select, held & K::kSelect);
  hold(pad, Button::Up, held & K::kUp);
  hold(pad, Button::Down, held & K::kDown);
  hold(pad, Button::Left, held & K::kLeft);
  hold(pad, Button::Right, held & K::kRight);
  if (kind == Kind::NewThreeDs) {
    hold(pad, Button::ZL, held & K::kZl);
    hold(pad, Button::ZR, held & K::kZr);
    pad.leftTrigger = pad.isHeld(Button::ZL) ? 65535 : 0;
    pad.rightTrigger = pad.isHeld(Button::ZR) ? 65535 : 0;
  }
  if (kind == Kind::Ds) {
    // No stick: the D-pad is the left one too
    const float x = pad.isHeld(Button::Right) - pad.isHeld(Button::Left);
    const float y = pad.isHeld(Button::Up) - pad.isHeld(Button::Down);
    const float diagonal = (x != 0 && y != 0) ? 0.70710678f : 1.0f;
    pad.left = stickFrom(x * diagonal, y * diagonal);
  } else {
    constexpr float kReach = 156.0f; // the circle pad's, about
    pad.left = stickFrom(circleX / kReach, circleY / kReach);
    if (kind == Kind::NewThreeDs)
      pad.right = stickFrom(cStickX / kReach, cStickY / kReach);
  }
  pad.touch = touch;
  return pad;
}

Kind kindOfProduct(std::string_view product) {
  const auto has = [&](std::string_view part) {
    return product.find(part) != std::string_view::npos;
  };
  if (has("DualShock") || has("DualSense") || has("PlayStation"))
    return Kind::PlayStation;
  if (has("Xbox"))
    return Kind::Xbox;
  if (has("Switch") || has("Joy-Con") || has("Nintendo"))
    return Kind::SwitchPro;
  return Kind::Other;
}

Gamepad fromGameController(const GameControllerState &s) {
  const Kind kind = kindOfProduct(s.productCategory);
  Gamepad pad{.kind = kind, .features = featuresOf(kind)};
  hold(pad, Button::FaceBottom, s.bottom);
  hold(pad, Button::FaceRight, s.right);
  hold(pad, Button::FaceLeft, s.left);
  hold(pad, Button::FaceTop, s.top);
  hold(pad, Button::L, s.leftShoulder);
  hold(pad, Button::R, s.rightShoulder);
  hold(pad, Button::Start, s.menu);
  hold(pad, Button::Select, s.hasOptions && s.options);
  hold(pad, Button::LeftStickClick, s.hasThumbButtons && s.leftThumb);
  hold(pad, Button::RightStickClick, s.hasThumbButtons && s.rightThumb);
  hold(pad, Button::Up, s.up);
  hold(pad, Button::Down, s.down);
  hold(pad, Button::Left, s.leftDpad);
  hold(pad, Button::Right, s.rightDpad);
  // A trigger is ZL or ZR once half pressed
  pad.leftTrigger = toTrigger(s.leftTrigger);
  pad.rightTrigger = toTrigger(s.rightTrigger);
  hold(pad, Button::ZL, s.leftTrigger >= 0.5f);
  hold(pad, Button::ZR, s.rightTrigger >= 0.5f);
  pad.left = stickFrom(s.leftX, s.leftY);
  pad.right = stickFrom(s.rightX, s.rightY);
  return pad;
}

Gamepad fromXInput(const XInputState &s) {
  // XINPUT_GAMEPAD's button bits
  constexpr std::uint16_t kUp = 0x1, kDown = 0x2, kLeft = 0x4, kRight = 0x8, kStart = 0x10,
                          kBack = 0x20, kLeftThumb = 0x40, kRightThumb = 0x80,
                          kLeftShoulder = 0x100, kRightShoulder = 0x200, kA = 0x1000, kB = 0x2000,
                          kX = 0x4000, kY = 0x8000;
  Gamepad pad{.kind = Kind::Xbox, .features = featuresOf(Kind::Xbox)};
  const auto bit = [&](std::uint16_t b) { return (s.buttons & b) != 0; };
  hold(pad, Button::FaceBottom, bit(kA));
  hold(pad, Button::FaceRight, bit(kB));
  hold(pad, Button::FaceLeft, bit(kX));
  hold(pad, Button::FaceTop, bit(kY));
  hold(pad, Button::L, bit(kLeftShoulder));
  hold(pad, Button::R, bit(kRightShoulder));
  hold(pad, Button::Start, bit(kStart));
  hold(pad, Button::Select, bit(kBack));
  hold(pad, Button::LeftStickClick, bit(kLeftThumb));
  hold(pad, Button::RightStickClick, bit(kRightThumb));
  hold(pad, Button::Up, bit(kUp));
  hold(pad, Button::Down, bit(kDown));
  hold(pad, Button::Left, bit(kLeft));
  hold(pad, Button::Right, bit(kRight));
  pad.leftTrigger = static_cast<std::uint16_t>(s.leftTrigger * 257); // 255 → 65535
  pad.rightTrigger = static_cast<std::uint16_t>(s.rightTrigger * 257);
  hold(pad, Button::ZL, s.leftTrigger >= 128);
  hold(pad, Button::ZR, s.rightTrigger >= 128);
  const auto axis = [](std::int16_t v) {
    return static_cast<std::int16_t>(std::max<int>(v, -kStickFull));
  };
  pad.left = {axis(s.leftX), axis(s.leftY)};
  pad.right = {axis(s.rightX), axis(s.rightY)};
  return pad;
}

// --- evdev ---

namespace {
// Linux's input-event-codes.h
constexpr int kEvSyn = 0, kEvKey = 1, kEvAbs = 3;
constexpr int kSynReport = 0, kSynDropped = 3;
constexpr int kAbsX = 0x00, kAbsY = 0x01, kAbsZ = 0x02, kAbsRx = 0x03, kAbsRy = 0x04, kAbsRz = 0x05,
              kAbsHat0X = 0x10, kAbsHat0Y = 0x11;
constexpr int kFirstButton = 0x130, kLastButton = 0x223;
constexpr int kAxes[] = {kAbsX, kAbsY, kAbsZ, kAbsRx, kAbsRy, kAbsRz, kAbsHat0X, kAbsHat0Y};
// The kernel's gamepad buttons, by position (BTN_SOUTH...). Two of the codes
// have a second name, by an Xbox pad's labels, whose X is on the left:
// BTN_NORTH is BTN_X too, and BTN_WEST BTN_Y. `leftIsBtnX` for a pad whose
// driver means those.
Button buttonOfCode(int code, bool leftIsBtnX, bool &known) {
  known = true;
  switch (code) {
  case 0x130:
    return Button::FaceBottom; // BTN_SOUTH
  case 0x131:
    return Button::FaceRight; // BTN_EAST
  case 0x133:
    return leftIsBtnX ? Button::FaceLeft : Button::FaceTop; // BTN_NORTH, BTN_X
  case 0x134:
    return leftIsBtnX ? Button::FaceTop : Button::FaceLeft; // BTN_WEST, BTN_Y
  case 0x136:
    return Button::L; // BTN_TL
  case 0x137:
    return Button::R; // BTN_TR
  case 0x138:
    return Button::ZL; // BTN_TL2
  case 0x139:
    return Button::ZR; // BTN_TR2
  case 0x13a:
    return Button::Select; // BTN_SELECT
  case 0x13b:
    return Button::Start; // BTN_START
  case 0x13d:
    return Button::LeftStickClick; // BTN_THUMBL
  case 0x13e:
    return Button::RightStickClick; // BTN_THUMBR
  case 0x220:
    return Button::Up; // BTN_DPAD_UP
  case 0x221:
    return Button::Down;
  case 0x222:
    return Button::Left;
  case 0x223:
    return Button::Right;
  default:
    known = false;
    return Button::Start;
  }
}
void setHeld(Gamepad &pad, Button button, bool down) {
  if (down)
    pad.held |= bitOf(button);
  else
    pad.held &= ~bitOf(button);
}
} // namespace

// xpad, the kernel's driver for Xbox pads by USB and the many made to act as
// one, reports BTN_X and BTN_Y (xpad.c); Sony's drivers and Nintendo's go by
// position (hid-playstation.c, hid-sony.c, hid-nintendo.c). By Bluetooth a
// Microsoft pad has another driver, which passes on the pad's own numbers for
// its buttons, X's being BTN_X's. Valve's pads report BTN_X and BTN_Y too
// (hid-steam.c), and so does the pad Steam makes of any other, which has
// Valve's vendor and no driver (SDL's list of pads has its X at that code).
EvdevPad::EvdevPad(std::uint16_t vendor, std::string_view driver)
    : leftIsBtnX_(driver == "xpad" || vendor == 0x045e || vendor == 0x28de) {
  const Kind kind = vendor == 0x054c   ? Kind::PlayStation
                    : vendor == 0x045e ? Kind::Xbox
                    : vendor == 0x057e ? Kind::SwitchPro
                                       : Kind::Other;
  pad_.kind = kind;
  pad_.features = featuresOf(kind);
}

void EvdevPad::setRange(int code, Range range) {
  if (code >= 0 && code < static_cast<int>(ranges_.size()))
    ranges_[static_cast<std::size_t>(code)] = range;
}

EvdevPad::Range EvdevPad::rangeOf(int code) const {
  return ranges_[static_cast<std::size_t>(code)].value_or(Range{});
}

float EvdevPad::normalised(int code, int value) const {
  const Range r = rangeOf(code);
  if (r.maximum <= r.minimum)
    return 0;
  return (2.0f * (value - r.minimum) / (r.maximum - r.minimum)) - 1.0f;
}

void EvdevPad::setStick(Stick &stick, bool isY, float value) {
  (isY ? stick.y : stick.x) = toAxis(isY ? -value : value); // (evdev's y grows downward)
}

void EvdevPad::setState(const std::function<std::optional<int>(int type, int code)> &valueOf) {
  for (int code = kFirstButton; code <= kLastButton; ++code)
    if (const std::optional<int> value = valueOf(kEvKey, code))
      apply(kEvKey, code, *value);
  // (a pad whose D-pad is buttons has no hat, whose 0 would let them go)
  for (const int code : kAxes)
    if (ranges_[static_cast<std::size_t>(code)])
      if (const std::optional<int> value = valueOf(kEvAbs, code))
        apply(kEvAbs, code, *value);
}

bool EvdevPad::apply(int type, int code, int value) {
  if (type == kEvSyn && code == kSynDropped)
    lostEvents_ = true;
  if (lostEvents_) {
    // The rest of the report the drop cut is part of the state to be read
    lostEvents_ = type != kEvSyn || code != kSynReport;
    return lostEvents_;
  }
  if (type == kEvKey) {
    bool known = false;
    const Button button = buttonOfCode(code, leftIsBtnX_, known);
    if (known)
      setHeld(pad_, button, value != 0);
    return true;
  }
  if (type != kEvAbs || code < 0 || code >= static_cast<int>(ranges_.size()))
    return true;
  switch (code) {
  case kAbsX:
    setStick(pad_.left, false, normalised(code, value));
    break;
  case kAbsY:
    setStick(pad_.left, true, normalised(code, value));
    break;
  case kAbsRx:
    setStick(pad_.right, false, normalised(code, value));
    break;
  case kAbsRy:
    setStick(pad_.right, true, normalised(code, value));
    break;
  case kAbsZ:
  case kAbsRz: {
    const Range r = rangeOf(code);
    const float amount =
        r.maximum > r.minimum ? static_cast<float>(value - r.minimum) / (r.maximum - r.minimum) : 0;
    (code == kAbsZ ? pad_.leftTrigger : pad_.rightTrigger) = toTrigger(amount);
    break;
  }
  case kAbsHat0X: // a D-pad as a hat: -1, 0, 1
    setHeld(pad_, Button::Left, value < 0);
    setHeld(pad_, Button::Right, value > 0);
    break;
  case kAbsHat0Y:
    setHeld(pad_, Button::Up, value < 0);
    setHeld(pad_, Button::Down, value > 0);
    break;
  default:
    break;
  }
  return true;
}

} // namespace ScratchPadd::Input
