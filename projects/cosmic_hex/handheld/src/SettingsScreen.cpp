#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace CosmicHex::Handheld {

namespace {
const ScratchPadd::Buttons::Style &kButtons = FootButtons::kMenuButtons;
constexpr std::array<std::string_view, 3> kAnimationWords{"Full", "Quick", "Off"};
constexpr std::array<std::string_view, 2> kBotsWords{"Normal", "Quick"};
constexpr std::array<std::string_view, 3> kCloseUpsWords{"Everyone", "Yours", "Off"};
// (the Zoom button: whose moves it comes close for, in a DS's 54 pixels)
constexpr std::array<std::string_view, 3> kCloseUpsLabels{"Zoom all", "Zoom mine", "Zoom off"};
// The settings' rows, a DS's pixels down: the first's top, and from one
// to the next; and across, where their buttons start (each row's words
// end before it: SettingsScreen_test)
constexpr float kFirstRow = 72, kRowStep = 24, kButtonsLeft = 120;

// A word's setting, by its place among `words`
template <typename Setting, std::size_t N>
std::optional<Setting> settingFrom(const std::array<std::string_view, N> &words,
                                   std::string_view word) {
  for (std::size_t i = 0; i < words.size(); ++i)
    if (word == words[i])
      return static_cast<Setting>(i);
  return std::nullopt;
}
// What the bots' pace means (their sound says itself on its button)
std::string_view botsWords(Bots bots) {
  return bots == Bots::Quick ? "twice as fast" : "as long as yours";
}

// What the sounds' and music's steps mean, both together: silent, or how
// their buttons' steps go (each button its step, or Off)
static_assert(SoundLevel::kLoudest == 5, "the words below say the loudest step");
std::string_view soundWords(const SoundSettings &sound) {
  return sound.sounds.off() && sound.music.off() ? "silent" : "1 quiet to 5 loud";
}

// The sounds' and the music's buttons: what each is and its step ("Music
// 2", "Sounds Off"), so each of the pair says which it is (the polish
// review's: "4 | 2" said nothing of which was the music), by the step
// (wordOf's order: Off, then 1 to the loudest)
constexpr std::array<std::string_view, SoundLevel::kLoudest + 1> kSoundsLabels{
    "Sounds Off", "Sounds 1", "Sounds 2", "Sounds 3", "Sounds 4", "Sounds 5"};
constexpr std::array<std::string_view, SoundLevel::kLoudest + 1> kMusicLabels{
    "Music Off", "Music 1", "Music 2", "Music 3", "Music 4", "Music 5"};
std::string labelOf(const std::array<std::string_view, SoundLevel::kLoudest + 1> &labels,
                    SoundLevel level) {
  return std::string(
      labels[static_cast<std::size_t>(std::clamp(level.step, 0, SoundLevel::kLoudest))]);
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

std::string_view wordOf(CloseUps closeUps) {
  return kCloseUpsWords[static_cast<std::size_t>(closeUps)];
}

std::optional<CloseUps> closeUpsFrom(std::string_view word) {
  if (word == "On")
    return CloseUps::Everyone;
  return settingFrom<CloseUps>(kCloseUpsWords, word);
}

SettingsScreen::SettingsScreen(int width, int height) : width_(width), height_(height) {
  setButtons();
}

void SettingsScreen::open(std::string name, bool fromConsole, Animations animations, Bots bots,
                          bool tips, SoundSettings sound, CloseUps closeUps) {
  name_ = std::move(name);
  fromConsole_ = fromConsole;
  animations_ = animations;
  closeUps_ = closeUps;
  bots_ = bots;
  tips_ = tips;
  sound_ = sound;
  keyboard_.reset();
  setButtons();
  buttons_.setFocus(IdChange);
}

void SettingsScreen::setButtons() {
  const float k = static_cast<float>(width_) / 256;
  // (Change beside your name, over the first column, so the D-pad comes
  // down onto it; a setting's buttons at the right of its row
  // in two columns, its label and what it means at the left: each row's
  // own setting in the first, the second of a pair beside it, so the D-pad
  // comes straight down the first column, row by row; Back where every
  // screen has it: FootButtons)
  const auto row = [k](int r, int column = 0) {
    const float top = kFirstRow * k + kRowStep * k * static_cast<float>(r);
    return column == 0 ? ScratchPadd::Buttons::Area{kButtonsLeft * k, top, 62 * k, 20 * k}
                       : ScratchPadd::Buttons::Area{186 * k, top, 54 * k, 20 * k};
  };
  buttons_.set(
      {{.id = IdChange, .area = {140 * k, 40 * k, 62 * k, 24 * k}, .label = "Change"},
       {.id = IdAnimations, .area = row(0), .label = std::string(wordOf(animations_))},
       {.id = IdCloseUps,
        .area = row(0, 1),
        .label = std::string(kCloseUpsLabels[static_cast<std::size_t>(closeUps_)])},
       {.id = IdBots, .area = row(1), .label = std::string(wordOf(bots_))},
       {.id = IdBotSounds, .area = row(1, 1), .label = sound_.quieterBots ? "Softer" : "Same"},
       {.id = IdTips, .area = row(2), .label = tips_ ? "On" : "Off"},
       {.id = IdSounds, .area = row(3), .label = labelOf(kSoundsLabels, sound_.sounds)},
       {.id = IdMusic, .area = row(3, 1), .label = labelOf(kMusicLabels, sound_.music)},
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
  case Key::Left:
    buttons_.move(ScratchPadd::Buttons::Direction::Left);
    break;
  case Key::Right:
    buttons_.move(ScratchPadd::Buttons::Direction::Right);
    break;
  case Key::Back:
    return Outcome::Back;
  case Key::Confirm:
    if (const auto focused = buttons_.focus()) {
      buttons_.press(*focused, now);
      if (*focused == IdBack)
        return Outcome::Back;
      if (*focused != IdChange) {
        // (Full, Quick, Off; all, mine, off; Normal, Quick; Same, Softer; On, Off;
        // a step louder, the loudest to Off; and round again)
        Outcome changed = Outcome::SoundsChanged;
        if (*focused == IdAnimations) {
          animations_ = static_cast<Animations>((static_cast<int>(animations_) + 1) % 3);
          changed = Outcome::AnimationsChanged;
        } else if (*focused == IdCloseUps) {
          closeUps_ = static_cast<CloseUps>((static_cast<int>(closeUps_) + 1) % 3);
          changed = Outcome::CloseUpsChanged;
        } else if (*focused == IdBots) {
          bots_ = bots_ == Bots::Normal ? Bots::Quick : Bots::Normal;
          changed = Outcome::BotsChanged;
        } else if (*focused == IdBotSounds) {
          sound_.quieterBots = !sound_.quieterBots;
        } else if (*focused == IdSounds) {
          sound_.sounds = sound_.sounds.louder();
        } else if (*focused == IdMusic) {
          sound_.music = sound_.music.louder();
        } else {
          tips_ = !tips_;
          changed = Outcome::TipsChanged;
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
  for (const RowWords &row : rowWords()) {
    canvas.text(row.x, row.top, row.label, Palette::kWords);
    canvas.text(row.x, row.top + 11 * k, row.meaning, Palette::kDimWords);
  }
  buttons_.setTime(now);
  buttons_.draw(canvas, kButtons);
}

std::array<SettingsScreen::RowWords, 4> SettingsScreen::rowWords() const {
  const float k = static_cast<float>(width_) / 256;
  const auto at = [k](int r) { return (kFirstRow + kRowStep * static_cast<float>(r)) * k; };
  return {{
      {"Animations",
       animations_ == Animations::Full    ? "every flourish"
       : animations_ == Animations::Quick ? "twice as fast"
                                          : "straight to the end",
       16 * k, at(0)},
      {"Bots: pace, sound", botsWords(bots_), 16 * k, at(1)},
      {"Tips", tips_ ? "a note at first" : "none", 16 * k, at(2)},
      {"Loudness", soundWords(sound_), 16 * k, at(3)},
  }};
}

bool SettingsScreen::pressing(double now) const {
  return keyboard_ ? keyboard_->pressing(now) : buttons_.pressing(now);
}

} // namespace CosmicHex::Handheld
