#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>

#include <array>

namespace CosmicHex::Handheld {

namespace {
const ScratchPadd::Buttons::Style kButtons{.face = {31, 42, 64, 255},
                                           .edge = {58, 74, 106, 255},
                                           .words = Palette::kWords,
                                           .focus = Palette::kHighlight};
constexpr std::array<std::string_view, 3> kAnimationWords{"Full", "Quick", "Off"};
constexpr std::array<std::string_view, 2> kBotsWords{"Normal", "Quick"};

// A word's setting, by its place among `words`
template <typename Setting, std::size_t N>
std::optional<Setting> settingFrom(const std::array<std::string_view, N> &words,
                                   std::string_view word) {
  for (std::size_t i = 0; i < words.size(); ++i)
    if (word == words[i])
      return static_cast<Setting>(i);
  return std::nullopt;
}
} // namespace

std::string_view wordOf(Animations animations) {
  return kAnimationWords[static_cast<std::size_t>(animations)];
}

std::optional<Animations> animationsFrom(std::string_view word) {
  return settingFrom<Animations>(kAnimationWords, word);
}

double rateOf(Animations animations) { return animations == Animations::Quick ? 2 : 1; }

std::string_view wordOf(Bots bots) { return kBotsWords[static_cast<std::size_t>(bots)]; }

std::optional<Bots> botsFrom(std::string_view word) { return settingFrom<Bots>(kBotsWords, word); }

double rateOf(Bots bots) { return bots == Bots::Quick ? kQuickBotsRate : 1; }

SettingsScreen::SettingsScreen(int width, int height) : width_(width), height_(height) {
  setButtons();
}

void SettingsScreen::open(std::string name, bool fromConsole, Animations animations, Bots bots) {
  name_ = std::move(name);
  fromConsole_ = fromConsole;
  animations_ = animations;
  bots_ = bots;
  keyboard_.reset();
  setButtons();
  buttons_.setFocus(IdChange);
}

void SettingsScreen::setButtons() {
  const float k = static_cast<float>(width_) / 256;
  // (Change beside your name; a setting's button under its label, what it
  // means beside it; Back where every screen has it: FootButtons)
  buttons_.set({{.id = IdChange, .area = {144 * k, 46 * k, 96 * k, 24 * k}, .label = "Change"},
                {.id = IdAnimations,
                 .area = {16 * k, 94 * k, 96 * k, 22 * k},
                 .label = std::string(wordOf(animations_))},
                {.id = IdBots,
                 .area = {16 * k, 136 * k, 96 * k, 22 * k},
                 .label = std::string(wordOf(bots_))},
                FootButtons::back(width_, IdBack)});
}

SettingsScreen::Outcome SettingsScreen::typed() {
  if (!keyboard_ || keyboard_->outcome() != ScratchPadd::OnScreenKeyboard::Outcome::Done)
    return Outcome::None;
  const std::string typed = keyboard_->text();
  keyboard_.reset();
  if (typed.empty() || typed == name_)
    return Outcome::None; // (nothing typed, or the same: kept)
  name_ = typed;
  fromConsole_ = false;
  return Outcome::NameChanged;
}

SettingsScreen::Outcome SettingsScreen::press(Key key, double now) {
  if (keyboard_) {
    keyboard_->press(key, now);
    return typed();
  }
  switch (key) {
  case Key::Up:
    buttons_.move(ScratchPadd::Buttons::Direction::Up);
    break;
  case Key::Down:
    buttons_.move(ScratchPadd::Buttons::Direction::Down);
    break;
  case Key::Back:
    return Outcome::Back;
  case Key::Confirm:
    if (const auto focused = buttons_.focus()) {
      buttons_.press(*focused, now);
      if (*focused == IdBack)
        return Outcome::Back;
      if (*focused == IdAnimations || *focused == IdBots) {
        // (Full, Quick, Off; Normal, Quick; and round again)
        const bool animations = *focused == IdAnimations;
        if (animations)
          animations_ = static_cast<Animations>((static_cast<int>(animations_) + 1) % 3);
        else
          bots_ = bots_ == Bots::Normal ? Bots::Quick : Bots::Normal;
        setButtons();
        buttons_.setFocus(focused);
        buttons_.press(*focused, now);
        return animations ? Outcome::AnimationsChanged : Outcome::BotsChanged;
      }
      keyboard_.emplace(name_, kLongestName);
      keyboard_->layOut(width_, height_);
    }
    break;
  default:
    break;
  }
  return Outcome::None;
}

SettingsScreen::Outcome SettingsScreen::touch(int x, int y, double now) {
  if (keyboard_) {
    keyboard_->touch(x, y, now);
    return typed();
  }
  const auto touched = buttons_.at(x, y);
  if (!touched)
    return Outcome::None;
  buttons_.setFocus(touched);
  return press(Key::Confirm, now);
}

void SettingsScreen::draw(ScratchPadd::Canvas &canvas, double now) {
  if (keyboard_) {
    keyboard_->draw(canvas, {.keys = kButtons}, now);
    return;
  }
  const float k = static_cast<float>(width_) / 256;
  canvas.clear(Palette::kSpace);
  canvas.textCentred(static_cast<float>(width_) / 2, 18 * k, "SETTINGS", Palette::kWords,
                     k >= 1.2f ? 2.5f : 2);
  canvas.text(16 * k, 36 * k, "Your name", Palette::kDimWords);
  canvas.outline(16 * k, 46 * k, 120 * k, 24 * k, Palette::kAccent);
  canvas.text(22 * k, 53 * k, name_, Palette::kWords, k >= 1.2f ? 2.0f : 1.5f);
  if (fromConsole_)
    canvas.text(144 * k, 36 * k, "from the console", Palette::kDimWords);
  canvas.text(16 * k, 84 * k, "Animations", Palette::kDimWords);
  canvas.text(120 * k, 101 * k,
              animations_ == Animations::Full    ? "every flourish"
              : animations_ == Animations::Quick ? "twice as fast"
                                                 : "straight to the end",
              Palette::kDimWords);
  canvas.text(16 * k, 126 * k, "Bots' turns", Palette::kDimWords);
  canvas.text(120 * k, 143 * k, bots_ == Bots::Quick ? "twice as fast" : "as long as yours",
              Palette::kDimWords);
  buttons_.setTime(now);
  buttons_.draw(canvas, kButtons);
}

bool SettingsScreen::pressing(double now) const {
  return keyboard_ ? keyboard_->pressing(now) : buttons_.pressing(now);
}

} // namespace CosmicHex::Handheld
