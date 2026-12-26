// MenuScreens.hpp - the app's menus on the touch panel, and what they
// keep: the title's buttons (Play, How to play, Settings, Quit; and Play
// together where the app has a table between devices), the pause
// menu's (Resume, Restart, Title, Quit), the setup (StartMenu, its board
// shown on the stage), who's playing when several people share the console
// (PeopleScreen), a game between devices (host or join it, JoinScreen, and
// its lobby, LobbyScreen, the lobby's board on the stage, following what
// the table says: TableNews), How to play's pages (HowToPlay), and the settings
// (your name, how much the game animates, the bots' pace, the first-time
// tips and which have been shown, the sounds' level), each kept on the card. ScreenPadd owns one,
// and takes each step of its ScreenFlow the menus ask for (Hooks), as they ask.
#pragma once

#include "AppBasics.hpp"
#include "ScreenLayout.hpp"

#include <CosmicHex/Handheld/ButtonMenu.hpp>
#include <CosmicHex/Handheld/HowToPlay.hpp>
#include <CosmicHex/Handheld/JoinScreen.hpp>
#include <CosmicHex/Handheld/LobbyScreen.hpp>
#include <CosmicHex/Handheld/MenuPicture.hpp>
#include <CosmicHex/Handheld/PeopleScreen.hpp>
#include <CosmicHex/Handheld/ScreenFlow.hpp>
#include <CosmicHex/Handheld/Seating.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>
#include <CosmicHex/Handheld/StartMenu.hpp>
#include <CosmicHex/Handheld/TableMessages.hpp>
#include <CosmicHex/Handheld/Tips.hpp>
#include <CosmicHex/Rules.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/Input/Gamepad.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace CosmicHex::Handheld::App {

// The buttons to a screen's keys, for its press to loop over: the D-pad,
// Confirm and Back, which every screen whose Key has them takes alike, and
// any of the screen's own after them (`more`: {button, key} pairs)
template <typename Key, typename... More>
constexpr auto padKeys(ScratchPadd::Input::Button confirm, ScratchPadd::Input::Button back,
                       More... more) {
  using ScratchPadd::Input::Button;
  return std::array<std::pair<Button, Key>, 6 + sizeof...(More)>{{{Button::Up, Key::Up},
                                                                  {Button::Down, Key::Down},
                                                                  {Button::Left, Key::Left},
                                                                  {Button::Right, Key::Right},
                                                                  {confirm, Key::Confirm},
                                                                  {back, Key::Back},
                                                                  more...}};
}

// What the menus ask of a table between devices (TableMessages.hpp)
using TableAsk =
    std::variant<OpenTable, LookForTables, JoinTable, LeaveTable, ChooseTable, StartTable>;

class MenuScreens {
public:
  // What the menus ask of the app that owns them
  struct Hooks {
    std::function<void(ScreenFlow::Event)> step; // a step of the flow, taken at once
    std::function<void()> settingsChanged;       // (Settings: the clocks paced, the sounds' level)
    std::function<void(const char *file, std::string_view bytes)> save; // kept on the card
    // (a table between devices: hosted, looked for, joined, left, chosen, started)
    std::function<void(const TableAsk &)> table;
  };
  // `flow`: the app's, read for which screen shows
  MenuScreens(const ScreenFlow &flow, Hooks hooks);

  // Whether a menu shows on the touch panel (the title, the pause menu, the
  // setup, who's playing, How to play, the settings)
  bool showing() const;
  // The buttons on a menu screen: the title's and the pause menu's (up,
  // down, Confirm), the setup's (up, down, left, right, L and R for the
  // board, Confirm to start, Back), the settings' (and START, done). True
  // when the menu's picture changed
  bool press(const ScratchPadd::Input::Edges &pressed, ScratchPadd::Input::Button confirm,
             ScratchPadd::Input::Button back, double now);
  // A tap on a menu screen (as the stylus comes down)
  void tap(int x, int y, double now);
  // The picture of the menu showing, drawn (the settings' into `canvas`)
  std::span<const ScratchPadd::Canvas::Pixel> draw(ScratchPadd::Canvas &canvas, double now);
  // The menus' last picture: the setup's or who's playing's, as a game
  // starts (the touch panel fades from it to the map)
  std::span<const ScratchPadd::Canvas::Pixel> lastPicture() const { return lastPicture_; }
  // A key's glow still fading (the settings', who's playing's)
  bool pressing(double now) const;
  // Each change of screen: the pause menu's focus back on Resume
  void screenChanged() { pauseMenu_.setFocus(0); }
  // The -watch builds: the setup's Mode row set to watching
  void chooseWatching();

  // The app has a table between devices (the NetPlay padds, on a console
  // with a network): the title offers Play together
  void offerTogether();
  // What the table says, as it changes: the join and lobby screens follow
  // it, and the flow moves on (in, started, ended: why, on Together)
  void tableNews(const TableNews &news);
  // The tables heard nearby, as they change (the join screen lists them)
  void tablesNearby(const TablesNearby &nearby);
  // This run's own, not kept: your name (several on one desktop, each its
  // own person), the code a table you host is joined with (none: one made
  // up), and the address the join screen opens with (none: the last joined)
  void thisRun(ThisRun run);
  const TableNews &news() const;

  // The game as the setup has it, and who sits where: the people (you
  // first, then those named on who's playing) in the first seats, bots after
  const StartMenu &setup() const { return setup_; }
  Seating seating() const;
  // Your name, as you set it in the settings (or the console's owner's)
  const std::string &yourName() const { return yourName_; }
  // How much the game animates (the user's: Full, Quick or Off)
  Animations animations() const { return animations_; }
  // Whose ship moves are shown close up (CloseUps; everyone's at first)
  CloseUps closeUps() const { return closeUps_; }
  // The bots' pace (Normal, or Quick: their turns faster)
  Bots bots() const { return bots_; }
  // The sounds and the music (each Off, Quiet or On), and the bots' sounds
  // (as loud as yours, or quieter)
  const SoundSettings &sound() const { return sound_; }
  // The first-time tips: on or off, and which have been shown; a game's
  // shown tips kept (on the card) as they're shown
  const Tips &tips() const { return tips_; }
  void keepTips(const Tips &tips);

  // The setup's board as a game would start on it (shown on the stage),
  // and the board sliding out when it changes
  const State &preview() const { return preview_; }
  const State &previewBefore() const { return previewBefore_; }
  // How far the slide from one to the other has gone, 0 to 1 (1: none)
  float slideThrough();
  // Which way it slides (+1: right was pressed, the new board comes in
  // from the right)
  int slideWay() const { return slideWay_; }

private:
  // A button on the title (Play, Settings, Quit) or the pause menu
  // (Resume, Restart, Title, Quit) chosen
  void choose(std::size_t button);
  // The settings' answer: your name changed (kept on the card), or back to
  // the title
  void settingsOutcome(SettingsScreen::Outcome outcome);
  // The setup's menu: Start (with two people or more, who's playing first)
  // or Back
  void setupOutcome(StartMenu::Outcome outcome);
  // Who's playing: Start or Back (to the setup)
  void peopleOutcome(PeopleScreen::Outcome outcome);
  // A game between devices: Host or Join chosen; Join's answer (join, or
  // back); the lobby's (leave, the host's start, or a choice)
  void togetherChosen(std::size_t button);
  void joinOutcome(JoinScreen::Outcome outcome);
  void lobbyOutcome(LobbyScreen::Outcome outcome);
  void ask(const TableAsk &ask) const;
  void followTable(const TableNews &news);
  ButtonMenu &menuOn(ScreenFlow::Screen screen);
  // The preview, made again; a slide when its board changed (the old one
  // out, the new one in, the way the arrow pointed: slideWay_)
  void updatePreview();
  static State previewOf(const StartMenu &menu);
  static State previewOf(int players, const Board &board);
  static std::optional<std::string> savedName();
  static std::optional<std::string> savedWord(const char *file); // (a setting's, on the card)
  static Animations savedAnimations();
  static CloseUps savedCloseUps();
  static Bots savedBots();
  static SoundSettings savedSound();
  static Tips savedTips();

  static constexpr const char *kNameFile = "name.txt";
  static constexpr const char *kAnimationsFile = "animations.txt";
  static constexpr const char *kCloseUpsFile = "close_ups.txt";
  static constexpr const char *kBotsFile = "bots.txt";
  static constexpr const char *kTipsFile = "tips.txt";
  static constexpr const char *kSoundsFile = "sounds.txt";
  static constexpr const char *kMusicFile = "music.txt";
  static constexpr const char *kBotSoundsFile = "bot_sounds.txt";
  static constexpr const char *kHostAddressFile = "host_address.txt";
  static constexpr const char *kTableTokenFile = "table_token.txt";
  // The token of the last game joined between devices (TableNews::token),
  // kept with its code: joined again with it, the app opened again or not, it's
  // this device's seat (0: none for that code)
  void keepToken(const TableNews &news);
  std::uint64_t tokenKeptFor(std::string_view code) const;

  const ScreenFlow &flow_;
  Hooks hooks_;
  // Who you are: as you set it in the settings, kept on the card, or else
  // the console's owner name
  std::string consoleName_;
  std::string yourName_;
  Animations animations_;
  CloseUps closeUps_;
  Bots bots_;
  Tips tips_;
  SoundSettings sound_;
  ButtonMenu titleMenu_{{"Play", "How to play", "Settings", "Quit"}};
  // How to play (from the title), its numbers the setup's game's
  HowToPlay howToPlay_{kTouchWidth, kTouchHeight};
  // The settings (from the title): your name, changed on a keyboard
  SettingsScreen settings_{kTouchWidth, kTouchHeight};
  ButtonMenu pauseMenu_{{"Resume", "Restart", "Title", "Quit"}};
  // A game between devices (offered where the app has a table for one:
  // none on a console without a network): host or join; the code and
  // address; the lobby; its pause menu (no Restart); what the table last
  // said, and why the last one ended, said on Together
  struct Together {
    Together(); // (its members' starts read once MenuScreens is whole)
    ButtonMenu menu{{"Host a game", "Join a game", "Back"}};
    ButtonMenu pauseMenu{{"Resume", "Leave game", "Quit"}};
    JoinScreen join{kTouchWidth, kTouchHeight};
    LobbyScreen lobby{kTouchWidth, kTouchHeight};
    TableNews news;
    std::string note;
    std::string tokenKept; // (as it's on the card: keepToken; empty: not read)
  };
  std::optional<Together> together_;
  std::string code_;    // (this run's, for a table hosted here)
  std::string address_; // (this run's, to join one at)
  StartMenu setup_;
  // Who's playing (the other people's names as they were last typed)
  PeopleScreen people_{kTouchWidth, kTouchHeight};
  MenuPicture picture_{kTouchWidth, kTouchHeight};
  std::span<const ScratchPadd::Canvas::Pixel> lastPicture_;
  State preview_;
  State previewBefore_; // (the board sliding out)
  bool sliding_ = false;
  int slideWay_ = 1;
  Clock::time_point slideStarted_;
};

} // namespace CosmicHex::Handheld::App
