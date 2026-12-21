// SettingsScreen.hpp - the settings, on the bottom screen from the title:
// your name (your console's owner name at first, the user's), Change to
// type another on a keyboard (ScratchPadd::OnScreenKeyboard); how much the
// game animates (Animations: Full, Quick or Off, the user's: for playing
// through quickly) and whose ship moves the camera comes close for ("Zoom
// all", "Zoom mine" or "Zoom off": CloseUps), side by side; the bots' pace (Bots: Normal or Quick,
// their turns faster and yours as they are) and their sounds (Same as yours, or Softer), side by
// side, the row saying which is which ("Bots: pace, sound"); the first-time tips (Tips: On or Off,
// on again bringing every one back); the game's sounds and its music (each Off or a step from 1 to
// 5, a press one louder and the loudest round to Off), side by side, each
// button saying which it is ("Sounds 4", "Music 2"); and Back.
//
//   SettingsScreen settings(256, 192);
//   settings.open("James", true, Animations::Full, Bots::Normal, true); // (the console's)
//   settings.touch(x, y, now) / settings.press(Key::Confirm, now)
//   if (outcome == Outcome::NameChanged) save settings.name()
//   if (outcome == Outcome::AnimationsChanged) save settings.animations()
//   if (outcome == Outcome::CloseUpsChanged) save settings.closeUps()
//   if (outcome == Outcome::BotsChanged) save settings.bots()
//   if (outcome == Outcome::TipsChanged) save settings.tips()
//   if (outcome == Outcome::SoundsChanged) save settings.sound() (the sounds, music, bots')
//   settings.draw(canvas, now);
//
// Drawing and touches only: the app keeps the settings (on the card).
#pragma once

#include <CosmicHex/Handheld/GameSounds.hpp>
#include <ScratchPadd/Buttons/Buttons.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {

// How much the game animates: in full; quickly (twice as fast); or off
// (each animation straight to its end, as B skips one)
enum class Animations { Full, Quick, Off };
// Its word (on the screen, and on the card), and back
std::string_view wordOf(Animations animations);
std::optional<Animations> animationsFrom(std::string_view word);
// How fast animations run against real time
double rateOf(Animations animations);

// The bots' pace (the user's: a whole round was mostly watching the bots):
// Normal, or Quick: a bot's turn kQuickBotsRate times as fast, its shows
// on the stage, its thinking and the table's time between its moves; your
// own turn as it is, whichever
enum class Bots { Normal, Quick };
inline constexpr double kQuickBotsRate = 2;
std::string_view wordOf(Bots bots);
std::optional<Bots> botsFrom(std::string_view word);
// How many times as fast a bot's turn goes
double rateOf(Bots bots);

// Whose ship moves the camera comes close for (CameraRig, ShipCloseUp: the
// Zoom button): everyone's (a bot's and another person's too, the
// first), only yours (the person holding the console's), or no one's. One
// setting with three choices, not a second one beside it: the DS's four
// rows are full, and Animations Off already leaves every show out
enum class CloseUps { Everyone, Yours, Off };
std::string_view wordOf(CloseUps closeUps);
// (the first settings' "On" was everyone's)
std::optional<CloseUps> closeUpsFrom(std::string_view word);

class SettingsScreen {
public:
  SettingsScreen(int width, int height);

  // Shown, with `name`, which is the console's own when `fromConsole`
  void open(std::string name, bool fromConsole, Animations animations, Bots bots, bool tips = true,
            SoundSettings sound = {}, CloseUps closeUps = CloseUps::Everyone);
  const std::string &name() const { return name_; }
  Animations animations() const { return animations_; }
  CloseUps closeUps() const { return closeUps_; }
  Bots bots() const { return bots_; }
  bool tips() const { return tips_; }
  SoundLevel sounds() const { return sound_.sounds; }
  const SoundSettings &sound() const { return sound_; }
  bool typing() const { return keyboard_.has_value(); }

  using Key = ScratchPadd::OnScreenKeyboard::Key;
  enum class Outcome {
    None,
    Back,
    NameChanged,
    AnimationsChanged,
    CloseUpsChanged,
    BotsChanged,
    TipsChanged,
    SoundsChanged
  };
  Outcome press(Key key, double now);
  Outcome touch(int x, int y, double now);

  void draw(ScratchPadd::Canvas &canvas, double now);
  // What it draws, to check it fits: each setting's row, its label and what
  // its choice means under it (from x, top down), and the buttons (each
  // row's at its right; a pair's labelled "Sounds 4", "Music 2")
  struct RowWords {
    std::string_view label, meaning;
    float x, top;
  };
  std::array<RowWords, 4> rowWords() const;
  const std::vector<ScratchPadd::Buttons::Button> &buttons() const { return buttons_.buttons(); }
  // Whether something on it is still moving (a button's press glow)
  bool pressing(double now) const;

  static constexpr std::size_t kLongestName = 10; // (a DS's own allows 10)

private:
  enum Id : int {
    IdChange = 1,
    IdAnimations,
    IdCloseUps,
    IdBots,
    IdBotSounds,
    IdTips,
    IdSounds,
    IdMusic,
    IdBack
  };
  void setButtons();
  Outcome typed(); // (after a key on the keyboard: done typing?)

  int width_, height_;
  std::string name_;
  bool fromConsole_ = false;
  Animations animations_ = Animations::Full;
  CloseUps closeUps_ = CloseUps::Everyone;
  Bots bots_ = Bots::Normal;
  bool tips_ = true;
  SoundSettings sound_;
  ScratchPadd::Buttons::Panel buttons_;
  std::optional<ScratchPadd::OnScreenKeyboard> keyboard_;
};

} // namespace CosmicHex::Handheld
