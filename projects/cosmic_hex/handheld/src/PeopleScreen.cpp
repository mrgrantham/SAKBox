#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PeopleScreen.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>

#include <algorithm>
#include <utility>
#include <vector>

namespace CosmicHex::Handheld {

namespace {
// The rows, a DS's pixels down and across: the first's top and from one
// to the next; each seat's label, then its name's button
constexpr float kFirstRow = 50, kRowStep = 28, kLabelX = 16, kNameX = 76, kNameWidth = 120,
                kNameHeight = 22;
} // namespace

PeopleScreen::PeopleScreen(int width, int height) : width_(width), height_(height) {
  for (std::size_t seat = 1; seat < names_.size(); ++seat)
    names_[seat] = PlayerNames::seatName(static_cast<int>(seat));
}

void PeopleScreen::open(const std::string &yours, int people) {
  names_[0] = yours;
  people_ = static_cast<std::size_t>(std::clamp(people, 1, kMaxPlayers));
  keyboard_.reset();
  setButtons();
  buttons_.setFocus(IdStart);
}

float PeopleScreen::rowTop(std::size_t seat) const {
  const float k = designScale(width_);
  return (kFirstRow + kRowStep * static_cast<float>(seat)) * k;
}

void PeopleScreen::setButtons() {
  const float k = designScale(width_);
  std::vector<ScratchPadd::Buttons::Button> buttons;
  for (std::size_t seat = 1; seat < people_; ++seat)
    buttons.push_back({.id = static_cast<int>(seat),
                       .area = {kNameX * k, rowTop(seat), kNameWidth * k, kNameHeight * k},
                       .label = names_[seat]});
  buttons.push_back(FootButtons::back(width_, IdBack));
  buttons.push_back(FootButtons::go(width_, IdStart, "Start"));
  buttons_.set(std::move(buttons));
}

void PeopleScreen::typed() {
  if (!keyboard_ || keyboard_->outcome() != ScratchPadd::OnScreenKeyboard::Outcome::Done)
    return;
  const std::string typed = keyboard_->text();
  keyboard_.reset();
  // (nothing typed, or another's name: the one it had kept, so everyone's
  // told apart)
  const bool taken = std::ranges::any_of(names(), [&](const std::string &name) {
    return &name != &names_[naming_] && PlayerNames::sameName(name, typed);
  });
  if (!typed.empty() && !taken)
    names_[naming_] = typed;
  setButtons();
  buttons_.setFocus(static_cast<int>(naming_));
}

PeopleScreen::Outcome PeopleScreen::press(Key key, double now) {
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
    return Outcome::Start;
  case Key::Confirm:
    if (const auto focused = buttons_.focus()) {
      buttons_.press(*focused, now);
      if (*focused == IdBack)
        return Outcome::Back;
      if (*focused == IdStart)
        return Outcome::Start;
      naming_ = static_cast<std::size_t>(*focused);
      keyboard_.emplace(names_[naming_], SettingsScreen::kLongestName);
      keyboard_->layOut(width_, height_);
    }
    break;
  }
  return Outcome::None;
}

PeopleScreen::Outcome PeopleScreen::touch(int x, int y, double now) {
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

void PeopleScreen::draw(ScratchPadd::Canvas &canvas, double now) {
  if (keyboard_) {
    keyboard_->draw(canvas, {.keys = FootButtons::kMenuButtons}, now);
    return;
  }
  const float k = designScale(width_);
  canvas.clear(Palette::kSpace);
  canvas.textCentred(static_cast<float>(width_) / 2, 12 * k, "WHO'S PLAYING", Palette::kWords,
                     k >= 1.2f ? 2.5f : 2);
  canvas.textCentred(static_cast<float>(width_) / 2, 30 * k, "Pass the console round: each",
                     Palette::kDimWords);
  canvas.textCentred(static_cast<float>(width_) / 2, 39 * k, "sees only their own cards",
                     Palette::kDimWords);
  for (std::size_t seat = 0; seat < people_; ++seat) {
    const float top = rowTop(seat);
    const ScratchPadd::Canvas::Colour colour = Palette::player(static_cast<int>(seat));
    canvas.text(kLabelX * k, top + 7 * k, "Seat " + std::to_string(seat + 1), colour);
    if (seat == 0) { // (yours: the settings' name)
      canvas.text((kNameX + 6) * k, top + 7 * k, names_[seat], Palette::kWords);
      canvas.text((kNameX + kNameWidth + 6) * k, top + 7 * k, "you", Palette::kDimWords);
    }
  }
  buttons_.setTime(now);
  buttons_.draw(canvas, FootButtons::kMenuButtons);
}

bool PeopleScreen::pressing(double now) const {
  return keyboard_ ? keyboard_->pressing(now) : buttons_.pressing(now);
}

} // namespace CosmicHex::Handheld
