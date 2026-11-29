#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

namespace CosmicHex::Handheld {

namespace {
const ScratchPadd::Buttons::Style kButtons{.face = {31, 42, 64, 255},
                                           .edge = {58, 74, 106, 255},
                                           .words = Palette::kWords,
                                           .focus = Palette::kHighlight};
constexpr std::array<std::string_view, 3> kAnimationWords{"Full", "Quick", "Off"};
constexpr std::array<std::string_view, 2> kBotsWords{"Normal", "Quick"};
// The settings' rows, a DS's pixels down: the first's top, and from one
// to the next
constexpr float kFirstRow = 72, kRowStep = 24;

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

void SettingsScreen::open(std::string name, bool fromConsole, Animations animations, Bots bots,
                          bool tips, SoundLevel sounds) {
  name_ = std::move(name);
  fromConsole_ = fromConsole;
  animations_ = animations;
  bots_ = bots;
  tips_ = tips;
  sounds_ = sounds;
  keyboard_.reset();
  setButtons();
  buttons_.setFocus(IdChange);
}

void SettingsScreen::setButtons() {
  const float k = static_cast<float>(width_) / 256;
  // (Change beside your name; a setting's button at the right of its row,
  // its label and what it means at the left; Back where every screen has
  // it: FootButtons)
  const auto row = [k](int r) {
    return ScratchPadd::Buttons::Area{144 * k, kFirstRow * k + kRowStep * k * static_cast<float>(r),
                                      96 * k, 20 * k};
  };
  buttons_.set({{.id = IdChange, .area = {144 * k, 40 * k, 96 * k, 24 * k}, .label = "Change"},
                {.id = IdAnimations, .area = row(0), .label = std::string(wordOf(animations_))},
                {.id = IdBots, .area = row(1), .label = std::string(wordOf(bots_))},
                {.id = IdTips, .area = row(2), .label = tips_ ? "On" : "Off"},
                {.id = IdSounds, .area = row(3), .label = std::string(wordOf(sounds_))},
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
      if (*focused == IdAnimations || *focused == IdBots || *focused == IdTips ||
          *focused == IdSounds) {
        // (Full, Quick, Off; Normal, Quick; On, Off; On, Off, Quiet; and
        // round again)
        Outcome changed = Outcome::TipsChanged;
        if (*focused == IdAnimations) {
          animations_ = static_cast<Animations>((static_cast<int>(animations_) + 1) % 3);
          changed = Outcome::AnimationsChanged;
        } else if (*focused == IdBots) {
          bots_ = bots_ == Bots::Normal ? Bots::Quick : Bots::Normal;
          changed = Outcome::BotsChanged;
        } else if (*focused == IdSounds) {
          sounds_ = sounds_ == SoundLevel::On    ? SoundLevel::Off
                    : sounds_ == SoundLevel::Off ? SoundLevel::Quiet
                                                 : SoundLevel::On;
          changed = Outcome::SoundsChanged;
        } else {
          tips_ = !tips_;
        }
        setButtons();
        buttons_.setFocus(focused);
        buttons_.press(*focused, now);
        return changed;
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
  canvas.textCentred(static_cast<float>(width_) / 2, 16 * k, "SETTINGS", Palette::kWords,
                     k >= 1.2f ? 2.5f : 2);
  canvas.text(16 * k, 30 * k, "Your name", Palette::kDimWords);
  canvas.outline(16 * k, 40 * k, 120 * k, 24 * k, Palette::kAccent);
  canvas.text(22 * k, 47 * k, name_, Palette::kWords, k >= 1.2f ? 2.0f : 1.5f);
  if (fromConsole_)
    canvas.text(144 * k, 30 * k, "from the console", Palette::kDimWords);
  // Each setting's row: its label, what its choice means under it
  const std::array<std::pair<std::string_view, std::string_view>, 4> rows{{
      {"Animations", animations_ == Animations::Full    ? "every flourish"
                     : animations_ == Animations::Quick ? "twice as fast"
                                                        : "straight to the end"},
      {"Bots' turns", bots_ == Bots::Quick ? "twice as fast" : "as long as yours"},
      {"Tips", tips_ ? "a note the first time" : "none"},
      {"Sounds", sounds_ == SoundLevel::On      ? "every tap and roll"
                 : sounds_ == SoundLevel::Quiet ? "softly"
                                                : "silent"},
  }};
  for (std::size_t r = 0; r < rows.size(); ++r) {
    const float top = (kFirstRow + kRowStep * static_cast<float>(r)) * k;
    canvas.text(16 * k, top, rows[r].first, Palette::kWords);
    canvas.text(16 * k, top + 11 * k, rows[r].second, Palette::kDimWords);
  }
  buttons_.setTime(now);
  buttons_.draw(canvas, kButtons);
}

bool SettingsScreen::pressing(double now) const {
  return keyboard_ ? keyboard_->pressing(now) : buttons_.pressing(now);
}

} // namespace CosmicHex::Handheld
