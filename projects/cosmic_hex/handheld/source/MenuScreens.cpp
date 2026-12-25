#include "MenuScreens.hpp"

#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/TableGame.hpp>
#include <ScratchPadd/OwnerName/OwnerName.hpp>
#include <ScratchPadd/Storage/Files.hpp>
#include <ScratchPadd/Storage/Folders.hpp>

#include <array>
#include <cctype>
#include <charconv>
#include <utility>

namespace CosmicHex::Handheld::App {

namespace Input = ScratchPadd::Input;
using Screen = ScreenFlow::Screen;

MenuScreens::MenuScreens(const ScreenFlow &flow, Hooks hooks)
    : flow_(flow), hooks_(std::move(hooks)), consoleName_(ScratchPadd::OwnerName::get()),
      yourName_(savedName().value_or(consoleName_)), animations_(savedAnimations()),
      closeUps_(savedCloseUps()), bots_(savedBots()), tips_(savedTips()), sound_(savedSound()),
      preview_(previewOf(setup_)), previewBefore_(preview_) {}

bool MenuScreens::showing() const {
  const Screen screen = flow_.screen();
  return screen == Screen::Title || screen == Screen::Paused || screen == Screen::Setup ||
         screen == Screen::People || screen == Screen::Settings || screen == Screen::HowToPlay ||
         screen == Screen::Together || screen == Screen::Join || screen == Screen::Lobby;
}

bool MenuScreens::pressing(double now) const {
  const Screen screen = flow_.screen();
  if constexpr (kThisPlatform.network)
    if (together_ && ((screen == Screen::Join && together_->join.pressing(now)) ||
                      (screen == Screen::Lobby && together_->lobby.pressing(now))))
      return true;
  return (screen == Screen::Settings && settings_.pressing(now)) ||
         (screen == Screen::People && people_.pressing(now));
}

// (on a console without a network, never: the DS's program leaves the
// screens below out, kThisPlatform.network being false)
void MenuScreens::offerTogether() {
  if constexpr (kThisPlatform.network) {
    together_.emplace();
    titleMenu_ = ButtonMenu({"Play", "Play together", "How to play", "Settings", "Quit"});
  }
}

void MenuScreens::thisRun(ThisRun run) {
  if (!run.name.empty())
    yourName_ = std::move(run.name);
  code_ = std::move(run.code);
  address_ = std::move(run.address);
}

MenuScreens::Together::Together() = default;

// The pause menu (between devices, one with no Restart) or Together's
ButtonMenu &MenuScreens::menuOn(Screen screen) {
  if constexpr (kThisPlatform.network)
    if (together_ && (screen == Screen::Together || flow_.networked()))
      return screen == Screen::Together ? together_->menu : together_->pauseMenu;
  return pauseMenu_;
}

void MenuScreens::ask(const TableAsk &ask) const {
  if (hooks_.table)
    hooks_.table(ask);
}

const TableNews &MenuScreens::news() const {
  static const TableNews kNone;
  return together_ ? together_->news : kNone;
}

void MenuScreens::tableNews(const TableNews &news) {
  if constexpr (kThisPlatform.network)
    followTable(news);
}

void MenuScreens::tablesNearby(const TablesNearby &nearby) {
  if constexpr (kThisPlatform.network)
    if (together_)
      together_->join.setNearby(nearby.tables);
}

// (between devices: the join and lobby screens, and the flow's steps)
void MenuScreens::followTable(const TableNews &news) {
  using Stage = TableNews::Stage;
  using Event = ScreenFlow::Event;
  if (!together_)
    return;
  Together &together = *together_;
  together.news = news;
  if (news.stage == Stage::Playing && !news.hosting)
    keepToken(news);
  JoinScreen &join = together.join;
  std::string &note = together.note;
  const Screen screen = flow_.screen();
  const bool ended = news.stage == Stage::Ended;
  if (ended && (screen == Screen::Join || screen == Screen::Lobby || screen == Screen::Game ||
                screen == Screen::Paused)) {
    // (each reason's a sentence of its own: "You joined from another device")
    note = news.why;
    if (!note.empty())
      note.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(note.front())));
    if (screen == Screen::Join) {
      join.setRefused(news.why);
      note.clear();
      return; // (to fix the code and try again)
    }
    hooks_.step(Event::TableEnded);
    return;
  }
  if (screen == Screen::Join && news.stage == Stage::Joining)
    join.setLooking(true);
  // (in: its lobby, or the game, joined again as it goes on)
  if (screen == Screen::Join && (news.stage == Stage::Lobby || news.stage == Stage::Playing)) {
    ask(LookForTables{.on = false});
    hooks_.step(Event::Joined);
  }
  if (flow_.screen() == Screen::Lobby &&
      (news.stage == Stage::Lobby || news.stage == Stage::Joining)) {
    together.lobby.show(news.lobby, news.hosting, news.code, news.address, news.problem);
    // (the lobby's board on the stage)
    if (!news.lobby.board.empty())
      for (const NamedBoard &board : boardChoices(news.lobby.players))
        if (board.name == news.lobby.board && board.board.homes != preview_.settings.homeHexes) {
          previewBefore_ = preview_;
          preview_ = previewOf(news.lobby.players, board.board);
          sliding_ = true;
          slideStarted_ = Clock::now();
        }
  }
  if (flow_.screen() == Screen::Lobby && news.stage == Stage::Playing)
    hooks_.step(Event::TableStarted);
}

bool MenuScreens::press(const Input::Edges &pressed, Input::Button confirm, Input::Button back,
                        double now) {
  using Input::Button;
  bool changed = false;
  switch (flow_.screen()) {
  case Screen::Title:
  case Screen::Paused:
  case Screen::Together: {
    ButtonMenu &menu = flow_.screen() == Screen::Title ? titleMenu_ : menuOn(flow_.screen());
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
    else if (flow_.screen() == Screen::Together && pressed.pressed(back))
      hooks_.step(ScreenFlow::Event::Back);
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
  case Screen::Join:
  case Screen::Lobby:
  case Screen::Settings:
  case Screen::People: {
    // (the keyboard's keys: the settings' and who's playing's both type on
    // it, and joining's; the lobby's buttons go by the same)
    using Key = ScratchPadd::OnScreenKeyboard::Key;
    const Screen showing = flow_.screen();
    for (const auto &[button, key] :
         padKeys<Key>(confirm, back, std::pair{Button::Start, Key::Done}))
      if (pressed.pressed(button) && flow_.screen() == showing) {
        if (showing == Screen::Settings)
          settingsOutcome(settings_.press(key, now));
        else if (showing == Screen::People)
          peopleOutcome(people_.press(key, now));
        else if constexpr (kThisPlatform.network) {
          if (together_ && showing == Screen::Join)
            joinOutcome(together_->join.press(key, now));
          else if (together_)
            lobbyOutcome(together_->lobby.press(key, now));
        }
        changed = true;
      }
    break;
  }
  case Screen::HowToPlay: {
    using Key = HowToPlay::Key;
    for (const auto &[button, key] : padKeys<Key>(confirm, back))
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
  } else if (screen == Screen::Join || screen == Screen::Lobby) {
    if constexpr (kThisPlatform.network) {
      if (together_ && screen == Screen::Join)
        joinOutcome(together_->join.touch(x, y, now));
      else if (together_)
        lobbyOutcome(together_->lobby.touch(x, y, now));
    }
  } else if (screen == Screen::Title || screen == Screen::Paused || screen == Screen::Together) {
    ButtonMenu &menu = screen == Screen::Title ? titleMenu_ : menuOn(screen);
    if (const auto chosen = menu.touch(x, y, kTouchWidth, kTouchHeight))
      choose(*chosen);
  }
}

std::span<const ScratchPadd::Canvas::Pixel> MenuScreens::draw(ScratchPadd::Canvas &canvas,
                                                              double now) {
  const Screen screen = flow_.screen();
  if (screen == Screen::Title || screen == Screen::Paused) {
    picture_.draw(screen == Screen::Title ? titleMenu_ : menuOn(screen));
    lastPicture_ = picture_.pixels();
  } else if (screen == Screen::Together) {
    if constexpr (kThisPlatform.network) {
      if (together_)
        picture_.draw(together_->menu, together_->note);
    }
    lastPicture_ = picture_.pixels();
  } else if (screen == Screen::Join || screen == Screen::Lobby) {
    if constexpr (kThisPlatform.network) {
      if (together_ && screen == Screen::Join)
        together_->join.draw(canvas, now);
      else if (together_)
        together_->lobby.draw(canvas, now);
    }
    lastPicture_ = canvas.pixels();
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
  if (flow_.screen() == Screen::Together) {
    if constexpr (kThisPlatform.network)
      togetherChosen(button);
    return;
  }
  if (flow_.screen() == Screen::Title) {
    static constexpr std::array<Event, 4> kTitle{Event::Play, Event::HowToPlay, Event::Settings,
                                                 Event::Quit};
    static constexpr std::array<Event, 5> kTitleTogether{
        Event::Play, Event::Together, Event::HowToPlay, Event::Settings, Event::Quit};
    if (together_ && button < kTitleTogether.size()) {
      if (kTitleTogether[button] == Event::Together) {
        together_->note.clear();
        together_->menu.setFocus(0);
      }
      hooks_.step(kTitleTogether[button]);
    } else if (!together_ && button < kTitle.size()) {
      hooks_.step(kTitle[button]);
    }
    if (flow_.screen() == Screen::Settings)
      settings_.open(yourName_, yourName_ == consoleName_ && !consoleName_.empty(), animations_,
                     bots_, tips_.on(), sound_, closeUps_);
    if (flow_.screen() == Screen::HowToPlay)
      howToPlay_.open(preview_.settings); // (the setup's game's numbers)
    updatePreview();
    return;
  }
  static constexpr std::array<Event, 4> kPause{Event::Resume, Event::Restart, Event::ToTitle,
                                               Event::Quit};
  static constexpr std::array<Event, 3> kNetworkedPause{Event::Resume, Event::ToTitle, Event::Quit};
  if (flow_.networked() && button < kNetworkedPause.size())
    hooks_.step(kNetworkedPause[button]);
  else if (!flow_.networked() && button < kPause.size())
    hooks_.step(kPause[button]);
}

// Host (this console's table, its lobby at once), Join (the tables nearby
// listened for; the code and the address, the last one typed kept on the
// card), or Back
void MenuScreens::togetherChosen(std::size_t button) {
  if (!together_)
    return;
  Together &together = *together_;
  together.note.clear();
  JoinScreen &join = together.join;
  if (button == 0) {
    ask(OpenTable{.name = yourName_, .code = code_});
    together.lobby.show({}, true, "", "");
    hooks_.step(ScreenFlow::Event::Host);
  } else if (button == 1) {
    const std::string atFirst =
        address_.empty() ? savedWord(kHostAddressFile).value_or("") : address_;
    join.open(join.code(), join.address().empty() ? atFirst : join.address());
    ask(LookForTables{.on = true});
    hooks_.step(ScreenFlow::Event::Join);
  } else {
    hooks_.step(ScreenFlow::Event::Back);
  }
}

void MenuScreens::joinOutcome(JoinScreen::Outcome outcome) {
  if (!together_)
    return;
  JoinScreen &join = together_->join;
  if (outcome == JoinScreen::Outcome::Join) {
    hooks_.save(kHostAddressFile, join.address());
    join.setLooking(true);
    ask(JoinTable{.address = join.address(),
                  .code = join.code(),
                  .name = yourName_,
                  .port = join.port(),
                  .token = tokenKeptFor(join.code())});
  } else if (outcome == JoinScreen::Outcome::Back) {
    ask(LookForTables{.on = false});
    hooks_.step(ScreenFlow::Event::Back);
  }
}

// ("K7QM 1f3a...": the game's code, a space, the token in hex)
void MenuScreens::keepToken(const TableNews &news) {
  if (!together_)
    return;
  std::array<char, 16> digits{};
  // (by pointers: on Windows an array's iterator isn't one)
  char *const end = std::to_chars(digits.data(), digits.data() + digits.size(), news.token, 16).ptr;
  std::string word = news.code + " " + std::string(digits.data(), end);
  if (word == together_->tokenKept)
    return;
  together_->tokenKept = std::move(word);
  hooks_.save(kTableTokenFile, together_->tokenKept);
}

std::uint64_t MenuScreens::tokenKeptFor(std::string_view code) const {
  const std::string word = together_ && !together_->tokenKept.empty()
                               ? together_->tokenKept
                               : savedWord(kTableTokenFile).value_or("");
  std::uint64_t token = 0;
  if (word.size() > code.size() && word.starts_with(code) && word[code.size()] == ' ')
    std::from_chars(word.data() + code.size() + 1, word.data() + word.size(), token, 16);
  return token;
}

void MenuScreens::lobbyOutcome(LobbyScreen::Outcome outcome) {
  if (outcome == LobbyScreen::Outcome::Leave) {
    hooks_.step(ScreenFlow::Event::Back);
  } else if (outcome == LobbyScreen::Outcome::Start) {
    ask(StartTable{});
  } else if (outcome == LobbyScreen::Outcome::Chose && together_) {
    const TableLobby chosen = together_->lobby.choices();
    ask(ChooseTable{.players = chosen.players,
                    .board = chosen.board,
                    .botAfterSeconds = chosen.botAfterSeconds});
  }
}

void MenuScreens::settingsOutcome(SettingsScreen::Outcome outcome) {
  if (outcome == SettingsScreen::Outcome::NameChanged) {
    yourName_ = settings_.name();
    hooks_.save(kNameFile, yourName_);
  } else if (outcome == SettingsScreen::Outcome::AnimationsChanged) {
    animations_ = settings_.animations();
    hooks_.settingsChanged();
    hooks_.save(kAnimationsFile, wordOf(animations_));
  } else if (outcome == SettingsScreen::Outcome::CloseUpsChanged) {
    closeUps_ = settings_.closeUps();
    hooks_.settingsChanged();
    hooks_.save(kCloseUpsFile, wordOf(closeUps_));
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
  return previewOf(menu.players(), menu.boardItself());
}

State MenuScreens::previewOf(int players, const Board &board) {
  TableSettings settings{.players = players, .board = board};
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

CloseUps MenuScreens::savedCloseUps() {
  const auto word = savedWord(kCloseUpsFile);
  return word ? closeUpsFrom(*word).value_or(CloseUps::Everyone) : CloseUps::Everyone;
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
