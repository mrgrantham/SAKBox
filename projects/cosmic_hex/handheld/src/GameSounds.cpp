// The game's sounds as a table: its moments, their names and how each plays,
// and the settings' levels. The player of them is GameSoundsPlayer.cpp;
// this is apart, as the program that packs the sounds folder is built with
// it before the game is (it takes the folder's names from here).
#include <CosmicHex/Handheld/GameSounds.hpp>

#include <algorithm>
#include <cmath>

namespace CosmicHex::Handheld {

namespace {

using ScratchPadd::Audio::kTopPriority;

// The dice's knocks: a soft, a firm and a hard one (MadeSounds' dieKnock)
constexpr std::array<std::string_view, 3> kKnockTakes{"softClack", "clack", "hardClack"};

// The table: each moment's sound, loudness, pitch's spread, priority (a
// touch's answer above all; the results above the shows' small sounds, the
// knocks lowest: there are many) and most at once. The loudnesses in order
// of what matters (Gregory 15.5.8.1: "each sound's gain is appropriate
// relative to the other sounds"): the roll's result loudest, your turn's
// figure under it (it had been the loudest of all), a touch's answers and
// the shows' moments 3 dB under the first ones, the many small ones (the
// knocks, a card's flick and landing) 6 dB
constexpr std::array<SoundCue, kSoundMoments> kCues{{
    {.sound = "tap",
     .volume = 0.43f,
     .pitchSpread = 0.04f,
     .priority = kTopPriority,
     .mostAtOnce = 2,
     .role = SoundRole::Touch},
    {.sound = "refusal",
     .volume = 0.39f,
     .pitchSpread = 0,
     .priority = kTopPriority,
     .mostAtOnce = 1,
     .role = SoundRole::Touch},
    {.sound = "rattle",
     .volume = 0.8f,
     .pitchSpread = 0.05f,
     .priority = 170,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "clack",
     .takes = kKnockTakes, // (the physics says how hard: ImpactKnocks)
     .volume = 0.6f,
     .pitchSpread = 0, // (the physics varies each knock's: ImpactKnocks)
     .priority = 100,
     .mostAtOnce = 4,
     .role = SoundRole::Show},
    {.sound = "flick",
     .volume = 0.28f,
     .pitchSpread = 0.08f,
     .priority = 130,
     .mostAtOnce = 3,
     .role = SoundRole::Show},
    {.sound = "ping",
     .volume = 0.43f,
     .pitchSpread = 0,
     .priority = 200,
     .mostAtOnce = 1,
     .role = SoundRole::Result},
    {.sound = "land",
     .volume = 0.25f,
     .pitchSpread = 0.06f,
     .priority = 120,
     .mostAtOnce = 3,
     .role = SoundRole::Show},
    {.sound = "place",
     .volume = 0.5f,
     .pitchSpread = 0.03f,
     .priority = 160,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    {.sound = "sweep",
     .volume = 0.25f,
     .pitchSpread = 0,
     .priority = 140,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "fanfare", // (GameTunes': on the instrument)
     .volume = 1,
     .pitchSpread = 0,
     .priority = 210,
     .mostAtOnce = 1,
     .role = SoundRole::Result},
    // The shows that were silent, each a made sound used again, softer and
    // most lower (the dice's rattle and clack for the home die, the build's
    // place for setting it or a tile back down, the banner's sweep for a
    // flight, and higher for the dice's warp), or the instrument's note
    // (your turn): no new sample
    {.sound = "ping", // (a tile turned face up: a little brighter than the roll's)
     .volume = 0.32f,
     .pitch = 1.19f,
     .pitchSpread = 0,
     .priority = 180,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "rattle", // (the die spun off: the dice's shake, lower)
     .volume = 0.42f,
     .pitch = 0.8f,
     .pitchSpread = 0.04f,
     .priority = 150,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "softClack", // (...and settling: a soft knock, lower)
     .volume = 0.42f,
     .pitch = 0.9f,
     .pitchSpread = 0.03f,
     .priority = 150,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "place",
     .volume = 0.36f,
     .pitch = 0.9f,
     .pitchSpread = 0.03f,
     .priority = 150,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    {.sound = "sweep", // (under the banner's: a ship's flight is small)
     .volume = 0.16f,
     .pitch = 0.75f,
     .pitchSpread = 0.04f,
     .priority = 110,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    {.sound = "refusal", // (a low "no": yours taken)
     .volume = 0.32f,
     .pitch = 0.8f,
     .pitchSpread = 0,
     .priority = 190,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "note", // (the instrument's, as the music plays it)
     .volume = 0.16f,
     .pitchSpread = 0,
     .priority = 195,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    // A point and a badge won: the instrument's note again (no sample of
    // their own), as soft as your turn's figure; several points won at
    // once each heard
    {.sound = "note",
     .volume = 0.16f,
     .pitchSpread = 0,
     .priority = 185,
     .mostAtOnce = 4,
     .role = SoundRole::Show},
    {.sound = "note",
     .volume = 0.14f,
     .pitchSpread = 0,
     .priority = 185,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    {.sound = "sweep", // (the ship's flight again, higher, so quicker: 0.17 s)
     .volume = 0.2f,
     .pitch = 1.3f,
     .pitchSpread = 0.04f,
     .priority = 110,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
}};

constexpr std::array<std::string_view, kSoundMoments> kMomentNames{
    "tap",    "no",     "dice throw", "dice knock", "card flip", "roll result", "card land",
    "build",  "banner", "fanfare",    "find",       "die spin",  "die settle",  "seat",
    "flight", "steal",  "your turn",  "point",      "badge",     "dice warp"};
constexpr std::array<std::string_view, SoundLevel::kLoudest + 1> kLevelWords{"Off", "1", "2",
                                                                             "3",   "4", "5"};

} // namespace

std::string_view nameOf(SoundMoment moment) {
  return kMomentNames[static_cast<std::size_t>(moment)];
}

std::string_view nameOf(Tune tune) {
  constexpr std::array<std::string_view, kTunes> kNames{"title", "game", "final round", "fanfare"};
  return kNames[static_cast<std::size_t>(tune)];
}

const SoundCue &cueOf(SoundMoment moment) { return kCues[static_cast<std::size_t>(moment)]; }

float pitchOfSteps(int semitones) { return std::pow(2.0f, static_cast<float>(semitones) / 12); }

int pointSteps(int points) {
  constexpr std::array<int, 7> kMajorScale{0, 2, 4, 5, 7, 9, 11};
  const int degree = std::max(0, points - 1);
  const int steps = 12 * (degree / 7) + kMajorScale[static_cast<std::size_t>(degree % 7)] - 12;
  return std::min(steps, kHighestPointStep);
}

std::string_view wordOf(SoundLevel level) {
  return kLevelWords[static_cast<std::size_t>(std::clamp(level.step, 0, SoundLevel::kLoudest))];
}

std::optional<SoundLevel> soundLevelFrom(std::string_view word) {
  for (std::size_t i = 0; i < kLevelWords.size(); ++i)
    if (word == kLevelWords[i])
      return SoundLevel{static_cast<int>(i)};
  return std::nullopt;
}

float volumeOf(SoundLevel level) {
  if (level.off())
    return 0;
  const int below = SoundLevel::kLoudest - std::clamp(level.step, 1, SoundLevel::kLoudest);
  return std::pow(10.0f, -kStepDecibels * static_cast<float>(below) / 20);
}

} // namespace CosmicHex::Handheld
