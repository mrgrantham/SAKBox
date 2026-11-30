// The settings: Change opens the keyboard, Done gives the new name, Back
// leaves; an empty or unchanged name is kept; Animations, Bots, Tips and
// Sounds go round their choices, their words kept on the card read back; every
// button inside the screen, above the foot's Back, none overlapping
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <string>

using namespace CosmicHex::Handheld;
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

namespace {
void writeOut(const ScratchPadd::Canvas &canvas, const std::string &name) {
  const char *dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (!dir)
    return;
  std::ofstream out(std::string(dir) + "/" + name, std::ios::binary);
  out << "P6\n" << canvas.width() << " " << canvas.height() << "\n255\n";
  for (const auto &c : canvas.pixels())
    out.put(static_cast<char>(c.r)).put(static_cast<char>(c.g)).put(static_cast<char>(c.b));
}
} // namespace

// On both consoles' screens (pictures in the test's outputs), the keyboard
// too; Back where every screen has it
TEST(SettingsScreenTest, ItDraws) {
  for (const auto [w, h] : {std::pair{256, 192}, std::pair{320, 240}}) {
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
  EXPECT_EQ(settings.touch(190, 82, 0), Outcome::AnimationsChanged);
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
  for (const auto [w, h] : {std::pair{256, 192}, std::pair{320, 240}}) {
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

// Sounds: On, Off, Quiet and round again, by touch or A, the last row's
// left;
// its words on the card read back, Off silent and Quiet softer
TEST(SettingsScreenTest, SoundsGoRound) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Full, Bots::Normal, true, {.sounds = SoundLevel::On});
  EXPECT_EQ(settings.touch(167, 154, 0), Outcome::SoundsChanged);
  EXPECT_EQ(settings.sounds(), SoundLevel::Off);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::SoundsChanged); // (still focused)
  EXPECT_EQ(settings.sounds(), SoundLevel::Quiet);
  settings.press(Key::Confirm, 0);
  EXPECT_EQ(settings.sounds(), SoundLevel::On);
  EXPECT_TRUE(settings.tips()); // (the others left as they were)
  // (from Change, down: Animations, Bots, Tips, then Sounds)
  settings.open("James", true, Animations::Full, Bots::Normal, true, {.sounds = SoundLevel::Quiet});
  for (int i = 0; i < 4; ++i)
    settings.press(Key::Down, 0);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::SoundsChanged);
  EXPECT_EQ(settings.sounds(), SoundLevel::On);
  for (const SoundLevel level : {SoundLevel::Off, SoundLevel::Quiet, SoundLevel::On})
    EXPECT_EQ(soundLevelFrom(wordOf(level)), level);
  EXPECT_FALSE(soundLevelFrom("Loud").has_value());
  EXPECT_EQ(volumeOf(SoundLevel::Off), 0);
  EXPECT_LT(volumeOf(SoundLevel::Quiet), volumeOf(SoundLevel::On));
}

// Beside the bots' pace their sounds, Same or Softer; beside the sounds the
// music, On, Off, Quiet: by touch, or the D-pad's way right along the row;
// the others left as they were
TEST(SettingsScreenTest, BotsSoundsAndMusicBesideTheirRows) {
  SettingsScreen settings(256, 192);
  settings.open("James", true, Animations::Full, Bots::Quick, true);
  EXPECT_FALSE(settings.sound().quieterBots); // (the user's: as loud as yours, at first)
  EXPECT_EQ(settings.touch(219, 106, 0), Outcome::SoundsChanged);
  EXPECT_TRUE(settings.sound().quieterBots);
  EXPECT_EQ(settings.bots(), Bots::Quick);
  EXPECT_EQ(settings.touch(219, 154, 0), Outcome::SoundsChanged);
  EXPECT_EQ(settings.sound().music, SoundLevel::Off);
  EXPECT_EQ(settings.sounds(), SoundLevel::On);
  // (from the sounds, right: the music)
  settings.touch(167, 154, 0);
  settings.press(Key::Right, 0);
  EXPECT_EQ(settings.press(Key::Confirm, 0), Outcome::SoundsChanged);
  EXPECT_EQ(settings.sound().music, SoundLevel::Quiet);
  EXPECT_EQ(settings.sounds(), SoundLevel::Off); // (the touch before)
}
