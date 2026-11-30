#include "MenuScreens.hpp"

#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/TableGame.hpp>
#include <ScratchPadd/OwnerName/OwnerName.hpp>
#include <ScratchPadd/Storage/Files.hpp>
#include <ScratchPadd/Storage/Folders.hpp>

#include <array>
#include <utility>

namespace CosmicHex::Handheld::App {

namespace Input = ScratchPadd::Input;
using Screen = ScreenFlow::Screen;

MenuScreens::MenuScreens(const ScreenFlow &flow, Hooks hooks)
    : flow_(flow), hooks_(std::move(hooks)), consoleName_(ScratchPadd::OwnerName::get()),
      yourName_(savedName().value_or(consoleName_)), animations_(savedAnimations()),
      bots_(savedBots()), tips_(savedTips()), sound_(savedSound()), preview_(previewOf(setup_)),
      previewBefore_(preview_) {}

bool MenuScreens::showing() const {
  const Screen screen = flow_.screen();
  return screen == Screen::Title || screen == Screen::Paused || screen == Screen::Setup ||
         screen == Screen::People || screen == Screen::Settings || screen == Screen::HowToPlay;
}

bool MenuScreens::pressing(double now) const {
  const Screen screen = flow_.screen();
  return (screen == Screen::Settings && settings_.pressing(now)) ||
         (screen == Screen::People && people_.pressing(now));
}

bool MenuScreens::press(const Input::Edges &pressed, Input::Button confirm, Input::Button back,
                        double now) {
  using Input::Button;
  bool changed = false;
  switch (flow_.screen()) {
  case Screen::Title:
  case Screen::Paused: {
    ButtonMenu &menu = flow_.screen() == Screen::Title ? titleMenu_ : pauseMenu_;
    std::optional<std::size_t> chosen;
    for (const auto &[button, key] : {std::pair{Button::Up, ButtonMenu::Key::Up},
                                      std::pair{Button::Down, ButtonMenu::Key::Down},
                                      std::pair{confirm, ButtonMenu::Key::Confirm}})
      if (pressed.pressed(button)) {
        chosen = menu.press(key);
        changed = true;
      }
    if (chosen)
      choose(*chosen);
    break;
  }
  case Screen::Setup: {
    using Key = StartMenu::Key;
    StartMenu::Outcome outcome = StartMenu::Outcome::None;
    for (const auto &[button, key] :
         {std::pair{Button::Up, Key::Up}, std::pair{Button::Down, Key::Down},
          std::pair{Button::Left, Key::Left}, std::pair{Button::Right, Key::Right},
          std::pair{Button::L, Key::PreviousBoard}, std::pair{Button::R, Key::NextBoard},
          std::pair{confirm, Key::Confirm}, std::pair{back, Key::Back}})
      if (pressed.pressed(button) && outcome == StartMenu::Outcome::None) {
        if (key == Key::Left || key == Key::PreviousBoard)
          slideWay_ = -1;
        if (key == Key::Right || key == Key::NextBoard)
          slideWay_ = 1;
        outcome = setup_.press(key);
        changed = true;
        updatePreview();
      }
    setupOutcome(outcome);
    break;
  }
  case Screen::Settings:
  case Screen::People: {
    // (the keyboard's keys: the settings' and who's playing's both type on it)
    using Key = ScratchPadd::OnScreenKeyboard::Key;
    const Screen showing = flow_.screen();
    for (const auto &[button, key] :
         {std::pair{Button::Up, Key::Up}, std::pair{Button::Down, Key::Down},
          std::pair{Button::Left, Key::Left}, std::pair{Button::Right, Key::Right},
          std::pair{confirm, Key::Confirm}, std::pair{back, Key::Back},
          std::pair{Button::Start, Key::Done}})
      if (pressed.pressed(button) && flow_.screen() == showing) {
        if (showing == Screen::Settings)
          settingsOutcome(settings_.press(key, now));
        else
          peopleOutcome(people_.press(key, now));
        changed = true;
      }
    break;
  }
  case Screen::HowToPlay: {
    using Key = HowToPlay::Key;
    for (const auto &[button, key] :
         {std::pair{Button::Up, Key::Up}, std::pair{Button::Down, Key::Down},
          std::pair{Button::Left, Key::Left}, std::pair{Button::Right, Key::Right},
          std::pair{confirm, Key::Confirm}, std::pair{back, Key::Back}})
      if (pressed.pressed(button) && flow_.screen() == Screen::HowToPlay) {
        changed = true;
        if (howToPlay_.press(key) == HowToPlay::Outcome::Back)
          hooks_.step(ScreenFlow::Event::Back);
      }
    break;
  }
  case Screen::Game:
  case Screen::Won:
    break;
  }
  return changed;
}

void MenuScreens::tap(int x, int y, double now) {
  const Screen screen = flow_.screen();
  if (screen == Screen::Setup) {
    slideWay_ = x > kTouchWidth / 2 ? 1 : -1; // (the right arrow, or the left)
    setupOutcome(setup_.touch(x, y, kTouchWidth, kTouchHeight));
    updatePreview();
  } else if (screen == Screen::Settings) {
    settingsOutcome(settings_.touch(x, y, now));
  } else if (screen == Screen::People) {
    peopleOutcome(people_.touch(x, y, now));
  } else if (screen == Screen::HowToPlay) {
    if (howToPlay_.touch(x, y) == HowToPlay::Outcome::Back)
      hooks_.step(ScreenFlow::Event::Back);
  } else if (screen == Screen::Title || screen == Screen::Paused) {
    ButtonMenu &menu = screen == Screen::Title ? titleMenu_ : pauseMenu_;
    if (const auto chosen = menu.touch(x, y, kTouchWidth, kTouchHeight))
      choose(*chosen);
  }
}

std::span<const Scene::Colour> MenuScreens::draw(ScratchPadd::Canvas &canvas, double now) {
  const Screen screen = flow_.screen();
  if (screen == Screen::Title || screen == Screen::Paused) {
    picture_.draw(screen == Screen::Title ? titleMenu_ : pauseMenu_);
    lastPicture_ = picture_.pixels();
  } else if (screen == Screen::Setup) {
    picture_.draw(setup_);
    lastPicture_ = picture_.pixels();
  } else {
    if (screen == Screen::HowToPlay)
      howToPlay_.draw(canvas);
    else if (screen == Screen::People)
      people_.draw(canvas, now);
    else
      settings_.draw(canvas, now);
    lastPicture_ = canvas.pixels();
  }
  return lastPicture_;
}

void MenuScreens::chooseWatching() { setup_.setPeople(0); }

Seating MenuScreens::seating() const {
  std::vector<std::string> names;
  if (setup_.people() == 1)
    names.push_back(yourName_);
  else if (setup_.people() > 1)
    names.assign(people_.names().begin(), people_.names().end()); // (who's playing's)
  return Seating::of(setup_.players(), names);
}

// (the setup's board slides on the dice's curve: slideAcross)
float MenuScreens::slideThrough() {
  const float through = sliding_ ? slideAcross(static_cast<float>(secondsSince(slideStarted_))) : 1;
  if (through >= 1)
    sliding_ = false;
  return through;
}

void MenuScreens::choose(std::size_t button) {
  using Event = ScreenFlow::Event;
  if (flow_.screen() == Screen::Title) {
    static constexpr std::array<Event, 4> kTitle{Event::Play, Event::HowToPlay, Event::Settings,
                                                 Event::Quit};
    if (button < kTitle.size())
      hooks_.step(kTitle[button]);
    if (flow_.screen() == Screen::Settings)
      settings_.open(yourName_, yourName_ == consoleName_ && !consoleName_.empty(), animations_,
                     bots_, tips_.on(), sound_);
    if (flow_.screen() == Screen::HowToPlay)
      howToPlay_.open(preview_.settings); // (the setup's game's numbers)
    updatePreview();
    return;
  }
  static constexpr std::array<Event, 4> kPause{Event::Resume, Event::Restart, Event::ToTitle,
                                               Event::Quit};
  if (button < kPause.size())
    hooks_.step(kPause[button]);
}

void MenuScreens::settingsOutcome(SettingsScreen::Outcome outcome) {
  if (outcome == SettingsScreen::Outcome::NameChanged) {
    yourName_ = settings_.name();
    hooks_.save(kNameFile, yourName_);
  } else if (outcome == SettingsScreen::Outcome::AnimationsChanged) {
    animations_ = settings_.animations();
    hooks_.settingsChanged();
    hooks_.save(kAnimationsFile, wordOf(animations_));
  } else if (outcome == SettingsScreen::Outcome::BotsChanged) {
    bots_ = settings_.bots();
    hooks_.settingsChanged();
    hooks_.save(kBotsFile, wordOf(bots_));
  } else if (outcome == SettingsScreen::Outcome::TipsChanged) {
    tips_.setOn(settings_.tips()); // (on again: every tip back)
    hooks_.save(kTipsFile, tips_.word());
  } else if (outcome == SettingsScreen::Outcome::SoundsChanged) {
    sound_ = settings_.sound();
    hooks_.settingsChanged();
    hooks_.save(kSoundsFile, wordOf(sound_.sounds));
    hooks_.save(kMusicFile, wordOf(sound_.music));
    hooks_.save(kBotSoundsFile, sound_.quieterBots ? "Softer" : "Same");
  } else if (outcome == SettingsScreen::Outcome::Back) {
    hooks_.step(ScreenFlow::Event::Back);
  }
}

void MenuScreens::setupOutcome(StartMenu::Outcome outcome) {
  if (outcome == StartMenu::Outcome::Start && setup_.people() > 1) {
    people_.open(yourName_, setup_.people());
    hooks_.step(ScreenFlow::Event::People);
  } else if (outcome == StartMenu::Outcome::Start) {
    hooks_.step(ScreenFlow::Event::Start);
  } else if (outcome == StartMenu::Outcome::Back) {
    hooks_.step(ScreenFlow::Event::Back);
  }
}

void MenuScreens::peopleOutcome(PeopleScreen::Outcome outcome) {
  if (outcome == PeopleScreen::Outcome::Start) {
    hooks_.step(ScreenFlow::Event::Start);
  } else if (outcome == PeopleScreen::Outcome::Back) {
    hooks_.step(ScreenFlow::Event::Back);
  }
}

void MenuScreens::updatePreview() {
  State next = previewOf(setup_);
  const bool changed = next.settings.homeHexes != preview_.settings.homeHexes ||
                       next.settings.planetHexes != preview_.settings.planetHexes;
  if (changed && flow_.screen() == Screen::Setup) {
    previewBefore_ = preview_;
    sliding_ = true;
    slideStarted_ = Clock::now();
  }
  preview_ = std::move(next);
}

State MenuScreens::previewOf(const StartMenu &menu) {
  TableSettings settings{.players = menu.players(), .board = menu.boardItself()};
  return CosmicHex::newGame(settings.players, rulesFor(settings));
}

std::optional<std::string> MenuScreens::savedName() {
  const auto bytes =
      ScratchPadd::Storage::loadFile(ScratchPadd::Storage::Folders::forApp().files + kNameFile);
  if (!bytes || bytes->empty())
    return std::nullopt;
  return std::string(bytes->begin(), bytes->end());
}

std::optional<std::string> MenuScreens::savedWord(const char *file) {
  const auto bytes =
      ScratchPadd::Storage::loadFile(ScratchPadd::Storage::Folders::forApp().files + file);
  if (!bytes)
    return std::nullopt;
  return std::string(bytes->begin(), bytes->end());
}

Animations MenuScreens::savedAnimations() {
  const auto word = savedWord(kAnimationsFile);
  return word ? animationsFrom(*word).value_or(Animations::Full) : Animations::Full;
}

void MenuScreens::keepTips(const Tips &tips) {
  if (tips == tips_)
    return;
  tips_ = tips;
  hooks_.save(kTipsFile, tips_.word());
}

Tips MenuScreens::savedTips() {
  const auto word = savedWord(kTipsFile);
  return word ? Tips::from(*word) : Tips{};
}

SoundSettings MenuScreens::savedSound() {
  // (a word that isn't a level, the first settings' Quiet or On: the level
  // at first)
  const auto level = [](const char *file, SoundLevel atFirst) {
    const auto word = savedWord(file);
    return word ? soundLevelFrom(*word).value_or(atFirst) : atFirst;
  };
  return {.sounds = level(kSoundsFile, kSoundsAtFirst),
          .music = level(kMusicFile, kMusicAtFirst),
          .quieterBots = savedWord(kBotSoundsFile) == "Softer"};
}

Bots MenuScreens::savedBots() {
  const auto word = savedWord(kBotsFile);
  return word ? botsFrom(*word).value_or(Bots::Normal) : Bots::Normal;
}

} // namespace CosmicHex::Handheld::App
