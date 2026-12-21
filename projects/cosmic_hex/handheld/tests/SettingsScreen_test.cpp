// The settings: Change opens the keyboard, Done gives the new name, Back
// leaves; an empty or unchanged name is kept; Animations, Bots, Tips and
// Sounds go round their choices, their words kept on the card read back; the
// sounds' and music's steps on the D-pad's way too; every
// button inside the screen, above the foot's Back, none overlapping; the
// pairs' buttons say which is which, and every word fits
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <ScratchPadd/Scene/Font.hpp>

#include <algorithm>
#include <string>
#include <string_view>
#include <tuple>

using namespace CosmicHex::Handheld;
using TestPictures::writeOut;
using Key = SettingsScreen::Key;
using Outcome = SettingsScreen::Outcome;

TEST(SettingsScreenTest, ChangeYourName) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Full, Bots::Normal);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::None); // (Change: the keyboard)
  ASSERT_TRUE(settings.typing());
  for (int i = 0; i < 5; ++i)
    settings.press(Key::Back, 0);  // (James deleted)
  settings.press(Key::Confirm, 0); // Q (the first letter a capital)
  EXPECT_EQ(settings.press(Key::Done, 0), Outcome::NameChanged);
  EXPECT_FALSE(settings.typing());
  EXPECT_EQ(settings.name(), "Q");
}

TEST(SettingsScreenTest, AnEmptyNameIsKeptAndBackLeaves) {
  SettingsScreen settings(256, 192);
  settings.open("Nova", false, Animations::Full, Bots::Normal);
  settings.touch(190, 58, 0); // Change
  ASSERT_TRUE(settings.typing());
  for (int i = 0; i < 4; ++i)
    settings.press(Key::Back, 0);
  EXPECT_EQ(settings.press(Key::Done, 0), Outcome::None); // (nothing typed: kept)
  EXPECT_EQ(settings.name(), "Nova");
  EXPECT_EQ(settings.touch(30, 178, 0), Outcome::Back); // (where every screen's Back is)
  EXPECT_EQ(settings.press(Key::Back, 0), Outcome::Back);
}

// On both consoles' screens (pictures in the test's outputs), the keyboard
// too; Back where every screen has it
TEST(SettingsScreenTest, ItDraws) {
  for (const auto &[w, h] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const TestPictures::AsConsole asConsole(w);
    SettingsScreen settings(w, h);
    settings.open("James", true, Animations::Full, Bots::Quick);
    ScratchPadd::Canvas canvas(w, h);
    settings.draw(canvas, 0);
    writeOut(canvas, "settings_" + std::to_string(w) + ".ppm");
    settings.press(Key::Confirm, 0); // (Change, in focus at first: the keyboard)
    settings.draw(canvas, 0);
    EXPECT_TRUE(settings.typing());
    settings.open("James", true, Animations::Full, Bots::Quick);
    const FootButtons::Area back = FootButtons::backArea(w);
    const int x = static_cast<int>(back.x + back.width / 2),
              y = static_cast<int>(back.y + back.height / 2);
    EXPECT_EQ(settings.touch(x, y, 0.0), Outcome::Back);
  }
}

// Bots: Normal and Quick and round again, by touch or A; Quick's rate,
// Normal's 1; its words on the card read back
TEST(SettingsScreenTest, BotsGoRound) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Full, Bots::Normal);
  EXPECT_EQ(settings.touch(167, 106, 0), Outcome::BotsChanged);
  EXPECT_EQ(settings.bots(), Bots::Quick);
  EXPECT_EQ(settings.animations(), Animations::Full); // (the other setting left as it was)
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::BotsChanged); // (still focused)
  EXPECT_EQ(settings.bots(), Bots::Normal);
  for (const Bots b : {Bots::Normal, Bots::Quick})
    EXPECT_EQ(botsFrom(wordOf(b)), b);
  EXPECT_FALSE(botsFrom("Slow").has_value());
  EXPECT_DOUBLE_EQ(rateOf(Bots::Quick), kQuickBotsRate);
  EXPECT_DOUBLE_EQ(rateOf(Bots::Normal), 1);
}

// Animations: Full, Quick, Off and round again, by touch or A; its words
// on the card read back
TEST(SettingsScreenTest, AnimationsGoRound) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Full, Bots::Normal);
  EXPECT_EQ(settings.touch(150, 82, 0), Outcome::AnimationsChanged);
  EXPECT_EQ(settings.animations(), Animations::Quick);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::AnimationsChanged); // (still focused)
  EXPECT_EQ(settings.animations(), Animations::Off);
  settings.press(Key::Confirm, 0);
  EXPECT_EQ(settings.animations(), Animations::Full);
  for (const Animations a : {Animations::Full, Animations::Quick, Animations::Off})
    EXPECT_EQ(animationsFrom(wordOf(a)), a);
  EXPECT_FALSE(animationsFrom("Sometimes").has_value());
  EXPECT_DOUBLE_EQ(rateOf(Animations::Quick), 2);
}

// Whose moves are shown close up (Zoom) beside the animations: everyone's
// at first, then only yours, then no one's and round again, by touch or A,
// the button saying which; Animations left as it was; each choice's word
// on the card read back, and the first settings' "On" read as everyone's
TEST(SettingsScreenTest, ZoomBesideTheAnimations) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Quick, Bots::Normal);
  EXPECT_EQ(settings.closeUps(), CloseUps::Everyone);
  const auto labelled = [&](std::string_view label) {
    return std::ranges::any_of(settings.buttons(),
                               [&](const auto &button) { return button.label == label; });
  };
  EXPECT_TRUE(labelled("Zoom all"));
  EXPECT_EQ(settings.touch(210, 82, 0), Outcome::CloseUpsChanged);
  EXPECT_EQ(settings.closeUps(), CloseUps::Yours);
  EXPECT_TRUE(labelled("Zoom mine"));
  EXPECT_EQ(settings.animations(), Animations::Quick);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::CloseUpsChanged); // (still focused)
  EXPECT_EQ(settings.closeUps(), CloseUps::Off);
  EXPECT_TRUE(labelled("Zoom off"));
  settings.press(Key::Confirm, 0);
  EXPECT_EQ(settings.closeUps(), CloseUps::Everyone);
  settings.open("James", true, Animations::Full, Bots::Normal, true, {}, CloseUps::Yours);
  EXPECT_EQ(settings.closeUps(), CloseUps::Yours);
  for (const CloseUps c : {CloseUps::Everyone, CloseUps::Yours, CloseUps::Off})
    EXPECT_EQ(closeUpsFrom(wordOf(c)), c);
  EXPECT_EQ(closeUpsFrom("On"), CloseUps::Everyone);
  EXPECT_FALSE(closeUpsFrom("Sometimes").has_value());
}

// Tips: On and Off and round again, by touch or A, from the D-pad's way
// down the rows; the other settings left as they were
TEST(SettingsScreenTest, TipsGoRound) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Quick, Bots::Quick, true);
  EXPECT_TRUE(settings.tips());
  EXPECT_EQ(settings.touch(167, 130, 0), Outcome::TipsChanged);
  EXPECT_FALSE(settings.tips());
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::TipsChanged); // (still focused)
  EXPECT_TRUE(settings.tips());
  EXPECT_EQ(settings.animations(), Animations::Quick);
  EXPECT_EQ(settings.bots(), Bots::Quick);
  // (from Change, down: Animations, Bots, then Tips)
  settings.open("James", true, Animations::Full, Bots::Normal, false);
  for (int i = 0; i < 3; ++i)
    settings.press(Key::Down, 0);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::TipsChanged);
  EXPECT_TRUE(settings.tips());
}

// Each row's button at its row's right, the rows apart and above the foot,
// on both consoles' screens: what's under each row's button middle is that
// row's (a touch there changes it)
TEST(SettingsScreenTest, TheRowsAreApartAboveTheFoot) {
  for (const auto &[w, h] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const TestPictures::AsConsole asConsole(w);
    const float k = static_cast<float>(w) / 256;
    const FootButtons::Area back = FootButtons::backArea(w);
    for (const auto &[y, outcome] :
         {std::pair{82, Outcome::AnimationsChanged}, std::pair{106, Outcome::BotsChanged},
          std::pair{130, Outcome::TipsChanged}, std::pair{154, Outcome::SoundsChanged}}) {
      SettingsScreen settings(w, h);
      settings.open("James", true, Animations::Full, Bots::Normal, true);
      EXPECT_LT(static_cast<float>(y) * k + 10 * k, back.y) << w;
      const int x = static_cast<int>(167 * k), down = static_cast<int>(static_cast<float>(y) * k);
      EXPECT_EQ(settings.touch(x, down, 0.0), outcome) << w << " " << y;
    }
  }
}

// Sounds: a step louder each press, by touch or A, the last row's left,
// the loudest round to Off and up again; a little under the loudest at
// first (GameSounds_test: the steps' loudness and words)
TEST(SettingsScreenTest, SoundsGoUpAndRound) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Full, Bots::Normal, true);
  EXPECT_EQ(settings.sounds(), kSoundsAtFirst);
  EXPECT_EQ(settings.touch(167, 154, 0), Outcome::SoundsChanged);
  EXPECT_EQ(settings.sounds(), SoundLevel{SoundLevel::kLoudest});
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::SoundsChanged); // (still focused)
  EXPECT_TRUE(settings.sounds().off());
  settings.press(Key::Confirm, 0);
  EXPECT_EQ(settings.sounds(), SoundLevel{1});
  EXPECT_TRUE(settings.tips()); // (the others left as they were)
  EXPECT_EQ(settings.sound().music, kMusicAtFirst);
  // (from Change, down: Animations, Bots, Tips, then Sounds)
  settings.open("James", true, Animations::Full, Bots::Normal, true, {.sounds = {2}});
  for (int i = 0; i < 4; ++i)
    settings.press(Key::Down, 0);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::SoundsChanged);
  EXPECT_EQ(settings.sounds(), SoundLevel{3});
}

// Beside the bots' pace their sounds, Same or Softer; beside the sounds the
// music, quiet at first and a step louder each press: by touch, or the
// D-pad's way right along the row; the others left as they were
TEST(SettingsScreenTest, BotsSoundsAndMusicBesideTheirRows) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Full, Bots::Quick, true);
  EXPECT_FALSE(settings.sound().quieterBots); // (the user's: as loud as yours, at first)
  EXPECT_EQ(settings.touch(219, 106, 0), Outcome::SoundsChanged);
  EXPECT_TRUE(settings.sound().quieterBots);
  EXPECT_EQ(settings.bots(), Bots::Quick);
  EXPECT_EQ(settings.sound().music, kMusicAtFirst);
  EXPECT_EQ(settings.touch(219, 154, 0), Outcome::SoundsChanged);
  EXPECT_EQ(settings.sound().music, kMusicAtFirst.louder());
  EXPECT_EQ(settings.sounds(), kSoundsAtFirst);
  // (from the sounds, right: the music)
  settings.touch(167, 154, 0);
  settings.press(Key::Right, 0);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::SoundsChanged);
  EXPECT_EQ(settings.sound().music, kMusicAtFirst.louder().louder());
  EXPECT_EQ(settings.sounds(), kSoundsAtFirst.louder()); // (the touch before)
}

// Each of a pair of buttons says which it is (the polish review's: "Quick |
// Same" and "4 | 2" said nothing of the second): the bots' row names its
// two in order, the sounds' buttons name themselves; and every word fits,
// in a DS's Silkscreen and the 3DS's font at their widest (Off, Softer):
// a row's words end before its buttons, a button's label inside it
TEST(SettingsScreenTest, ThePairsSayWhichIsWhichAndEveryWordFits) {
  namespace Scene = ScratchPadd::Scene;
  const auto silkscreen = [](std::string_view text) {
    return Scene::Font::silkscreen().width(text);
  };
  const auto platform = [](std::string_view text) { return Scene::Overlay::textWidth(text); };
  using Width = float (*)(std::string_view);
  for (const auto &[w, h, width] :
       {std::tuple{256, 192, Width{silkscreen}}, std::tuple{320, 240, Width{platform}}}) {
    const float k = static_cast<float>(w) / 256;
    for (const bool tips : {true, false}) {
      SettingsScreen settings(w, h);
      settings.open("James", true, Animations::Off, Bots::Normal, tips,
                    {.sounds = SoundLevel{0}, .music = SoundLevel{0}, .quieterBots = true});
      const auto rows = settings.rowWords();
      EXPECT_EQ(rows[1].label, "Bots: pace, sound");
      const auto &buttons = settings.buttons();
      for (const auto &row : rows) {
        float left = static_cast<float>(w);
        for (const auto &button : buttons)
          if (button.area.y <= row.top && row.top < button.area.y + button.area.height)
            left = std::min(left, button.area.x);
        EXPECT_LE(row.x + width(row.label), left - 2 * k) << w << " " << row.label;
        EXPECT_LE(row.x + width(row.meaning), left - 2 * k) << w << " " << row.meaning;
      }
      int named = 0;
      for (const auto &button : buttons) {
        EXPECT_LE(width(button.label), button.area.width - 2 * k) << w << " " << button.label;
        named += button.label == "Sounds Off" || button.label == "Music Off" ? 1 : 0;
      }
      EXPECT_EQ(named, 2);
    }
  }
}
