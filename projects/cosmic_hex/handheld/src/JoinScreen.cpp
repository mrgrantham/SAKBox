#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/JoinScreen.hpp>
#include <CosmicHex/Handheld/Palette.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

namespace CosmicHex::Handheld {

namespace {
// The fields, a DS's pixels: each label's top, its box below it
constexpr float kCodeTop = 34, kAddressTop = 76, kFieldLeft = 16, kFieldHeight = 24;

std::string upper(std::string text) {
  std::ranges::transform(text, text.begin(),
                         [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return text;
}
} // namespace

JoinScreen::JoinScreen(int width, int height) : width_(width), height_(height) { setButtons(); }

void JoinScreen::open(std::string code, std::string address) {
  code_ = upper(std::move(code));
  address_ = std::move(address);
  refused_.clear();
  looking_ = false;
  keyboard_.reset();
  setButtons();
  buttons_.setFocus(ready() ? IdJoin : code_.empty() ? IdCode : IdAddress);
}

void JoinScreen::setLooking(bool looking) {
  looking_ = looking;
  if (looking)
    refused_.clear();
}

void JoinScreen::setRefused(std::string why) {
  refused_ = std::move(why);
  looking_ = false;
}

void JoinScreen::setButtons() {
  const float k = static_cast<float>(width_) / 256;
  // (each field a button: touched, the keyboard types it)
  buttons_.set({{.id = IdCode,
                 .area = {kFieldLeft * k, (kCodeTop + 10) * k, 72 * k, kFieldHeight * k},
                 .label = code_.empty() ? std::string("----") : code_},
                {.id = IdAddress,
                 .area = {kFieldLeft * k, (kAddressTop + 10) * k, 224 * k, kFieldHeight * k},
                 .label = address_.empty() ? std::string("type it") : address_},
                FootButtons::back(width_, IdBack),
                FootButtons::go(width_, IdJoin, "Join", ready())});
}

void JoinScreen::typed() {
  if (!keyboard_ || keyboard_->outcome() != ScratchPadd::OnScreenKeyboard::Outcome::Done)
    return;
  std::string typed = keyboard_->text();
  keyboard_.reset();
  if (typingField_ == IdCode)
    code_ = upper(std::move(typed));
  else
    address_ = std::move(typed);
  refused_.clear();
  setButtons();
  buttons_.setFocus(ready() ? IdJoin : typingField_ == IdCode ? IdAddress : IdCode);
}

JoinScreen::Outcome JoinScreen::press(Key key, double now) {
  if (keyboard_) {
    keyboard_->press(key, now);
    typed();
    return Outcome::None;
  }
  using Direction = ScratchPadd::Buttons::Direction;
  switch (key) {
  case Key::Up:
    buttons_.move(Direction::Up);
    break;
  case Key::Down:
    buttons_.move(Direction::Down);
    break;
  case Key::Left:
    buttons_.move(Direction::Left);
    break;
  case Key::Right:
    buttons_.move(Direction::Right);
    break;
  case Key::Back:
    return Outcome::Back;
  case Key::Done:
    return ready() && !looking_ ? Outcome::Join : Outcome::None;
  case Key::Confirm:
    if (const auto focused = buttons_.focus()) {
      buttons_.press(*focused, now);
      if (*focused == IdBack)
        return Outcome::Back;
      if (*focused == IdJoin)
        return ready() && !looking_ ? Outcome::Join : Outcome::None;
      if (looking_)
        break; // (the fields are kept while it looks)
      typingField_ = *focused;
      const bool code = typingField_ == IdCode;
      keyboard_.emplace(code ? code_ : address_, code ? kCodeLetters : kLongestAddress,
                        ScratchPadd::OnScreenKeyboard::Keys::WithDigits);
      keyboard_->layOut(width_, height_);
    }
    break;
  }
  return Outcome::None;
}

JoinScreen::Outcome JoinScreen::touch(int x, int y, double now) {
  if (keyboard_) {
    keyboard_->touch(x, y, now);
    typed();
    return Outcome::None;
  }
  const auto touched = buttons_.at(x, y);
  if (!touched)
    return Outcome::None;
  buttons_.setFocus(touched);
  return press(Key::Confirm, now);
}

void JoinScreen::draw(ScratchPadd::Canvas &canvas, double now) {
  if (keyboard_) {
    keyboard_->draw(canvas, {.keys = FootButtons::kMenuButtons}, now);
    return;
  }
  const float k = static_cast<float>(width_) / 256, middle = static_cast<float>(width_) / 2;
  canvas.clear(Palette::kSpace);
  canvas.textCentred(middle, 12 * k, "JOIN A GAME", Palette::kWords, k >= 1.2f ? 2.5f : 2);
  canvas.text(kFieldLeft * k, kCodeTop * k, "The code the host's screen shows", Palette::kDimWords);
  canvas.text(kFieldLeft * k, kAddressTop * k, "The host's address (under the code)",
              Palette::kDimWords);
  // Where it's got: looking for the table, or why the host refused it
  const std::string status = looking_            ? "Looking for the table at " + address_ + "..."
                             : !refused_.empty() ? "The host said: " + refused_
                                                 : std::string();
  if (!status.empty())
    canvas.textCentred(middle, 124 * k, status,
                       refused_.empty() ? Palette::kSoftWords : Palette::kHighlight);
  buttons_.setTime(now);
  buttons_.draw(canvas, FootButtons::kMenuButtons);
}

bool JoinScreen::pressing(double now) const {
  return keyboard_ ? keyboard_->pressing(now) : buttons_.pressing(now);
}

} // namespace CosmicHex::Handheld
