// The game's sounds (GameSounds): one table, every moment's sound made and
// rendered, the touches' answers above everything, the Sounds setting (its
// steps, the music's too), the
// limit on how many sound at once, each pitch a little different (the same
// each run of a seed), the shows' marks played once as their clock passes
// them (after B only the ending's), the check that the sounds line up with
// the shows, and the sounds within a DS's memory; the win's fanfare and
// the music, tunes on the instrument at their settings' levels; a bot's
// shows softer with quieter bots; the shows that were silent given sounds
// already made, each soft at the pitch it plays
#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/PlatformProfile.hpp>

#include "SoundMeasures.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

using namespace CosmicHex::Handheld;
using ScratchPadd::Audio::PlaySound;

namespace {
// The game's own sounds, whatever's in the sounds folder (SoundsFolder_test
// has a person's)
[[maybe_unused]] const bool kMadeSounds = [] {
  GameSoundSamples::use(GameSoundSamples::Packs::kMade);
  return true;
}();

// (each played as a sound: all but the fanfare, a tune)
constexpr std::array<SoundMoment, kSoundMoments - 1> kMoments{
    SoundMoment::Tap,        SoundMoment::No,
    SoundMoment::DiceThrow,  SoundMoment::DiceKnock,
    SoundMoment::CardFlip,   SoundMoment::RollResult,
    SoundMoment::CardLand,   SoundMoment::Build,
    SoundMoment::Banner,     SoundMoment::Find,
    SoundMoment::DieSpin,    SoundMoment::DieSettle,
    SoundMoment::Seat,       SoundMoment::Flight,
    SoundMoment::Steal,      SoundMoment::YourTurn,
    SoundMoment::Point,      SoundMoment::Badge,
    SoundMoment::DiceWarp,   SoundMoment::PlanetWater,
    SoundMoment::PlanetFuel, SoundMoment::PlanetCrystals,
    SoundMoment::PlanetFood, SoundMoment::PlanetMinerals,
    SoundMoment::GoldRing};

// What a moment plays here, on a DS's sounds: its made sound, or the note its
// figure's on
std::string_view playedFor(SoundMoment moment) {
  return figureOf(moment).empty() ? cueOf(moment).sound : kInstrumentsNote;
}

// The sounds sent, kept
struct Heard {
  explicit Heard(GameSounds &sounds) {
    sounds.setSend([this](const PlaySound &play) { plays.push_back(play); });
  }
  std::vector<PlaySound> plays;
};

// The tunes sent (nothing: the music stopped), kept
struct TunesHeard {
  explicit TunesHeard(GameSounds &sounds) {
    sounds.setSendTune([this](const std::optional<ScratchPadd::Audio::PlayMidiSequence> &play) {
      tunes.push_back(play);
    });
  }
  std::vector<std::optional<ScratchPadd::Audio::PlayMidiSequence>> tunes;
};
} // namespace

// Every moment's sound is one made and rendered; a touch's answer above
// everything (it's never the one to give way), the roll's result above the
// shows' small sounds, the knocks (many) lowest
TEST(GameSoundsTest, EveryMomentHasItsSoundAndPriority) {
  for (const SoundMoment moment : kMoments) {
    const SoundCue &cue = cueOf(moment);
    const GameSoundSamples::Rendered *sound = GameSoundSamples::find(playedFor(moment));
    ASSERT_NE(sound, nullptr) << nameOf(moment);
    EXPECT_GT(GameSoundSamples::seconds(*sound), 0.01) << nameOf(moment);
    EXPECT_GE(cue.mostAtOnce, 1) << nameOf(moment);
    EXPECT_GT(cue.volume, 0) << nameOf(moment);
  }
  EXPECT_EQ(cueOf(SoundMoment::Tap).priority, ScratchPadd::Audio::kTopPriority);
  EXPECT_EQ(cueOf(SoundMoment::No).priority, ScratchPadd::Audio::kTopPriority);
  EXPECT_GT(cueOf(SoundMoment::RollResult).priority, cueOf(SoundMoment::CardFlip).priority);
  EXPECT_GT(cueOf(SoundMoment::CardFlip).priority, cueOf(SoundMoment::DiceKnock).priority);
  EXPECT_EQ(cueOf(SoundMoment::RollResult).role, SoundRole::Result);
}

// The game's sounds fit the DS's share of main memory for them, as kept to
// play (GameSoundsMemory_test measures it in the DS's AudioPadd)
TEST(GameSoundsTest, TheSoundsAreSmall) {
  EXPECT_LE(GameSoundSamples::bytes(), kDsProfile.soundBytes);
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all()) {
    if (!sound.instruments) {
      EXPECT_LE(GameSoundSamples::seconds(sound), 0.35) << sound.name; // (short: each)
    }
  }
}

// The shows that were silent sound with what's already there: the eleven
// made sounds, or the instrument's note (the music's: its bytes not the
// game's), each at a pitch of its own; no sample of their own
TEST(GameSoundsTest, TheSilentShowsSoundWithWhatsThere) {
  const auto own = std::ranges::count_if(GameSoundSamples::all(),
                                         [](const auto &sound) { return !sound.instruments; });
  EXPECT_EQ(own, 11);
  std::size_t all = 0;
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
    if (!sound.instruments)
      all += sound.bytes.size();
  EXPECT_EQ(GameSoundSamples::bytes(), all);
  const GameSoundSamples::Rendered *note =
      GameSoundSamples::find(cueOf(SoundMoment::YourTurn).sound);
  ASSERT_NE(note, nullptr);
  EXPECT_TRUE(note->instruments);
  for (const SoundMoment moment :
       {SoundMoment::Find, SoundMoment::DieSpin, SoundMoment::DieSettle, SoundMoment::Seat,
        SoundMoment::Flight, SoundMoment::Steal, SoundMoment::Point, SoundMoment::Badge}) {
    const SoundCue &cue = cueOf(moment);
    EXPECT_EQ(cue.role, SoundRole::Show) << nameOf(moment);
    EXPECT_LT(cue.volume, cueOf(SoundMoment::RollResult).volume) << nameOf(moment); // (soft)
  }
  // (your turn's figure rising, a beat apart; a cue's pitch sent with it)
  EXPECT_LT(kYourTurnSteps[0], kYourTurnSteps[1]);
  EXPECT_FLOAT_EQ(pitchOfSteps(12), 2);
  GameSounds sounds;
  Heard heard(sounds);
  sounds.play(SoundMoment::Steal, 0);
  ASSERT_EQ(heard.plays.size(), 1u);
  EXPECT_EQ(heard.plays[0].name, "refusal");
  EXPECT_FLOAT_EQ(heard.plays[0].settings.pitch, cueOf(SoundMoment::Steal).pitch);
  EXPECT_LT(heard.plays[0].settings.pitch, 1); // (a low "no")
}

// A roll's dice warping up into its badge: the ship's flight, higher, so
// quicker and gone within the exit (its beats: RollExit), as loud as the
// shows' small sounds, well under the roll's result; no sample of its own
TEST(GameSoundsTest, TheDiceWarpWithTheShipsFlight) {
  const SoundCue &warp = cueOf(SoundMoment::DiceWarp), &flight = cueOf(SoundMoment::Flight),
                 &result = cueOf(SoundMoment::RollResult);
  EXPECT_EQ(warp.sound, flight.sound);
  EXPECT_GT(warp.pitch, 1.5f * flight.pitch);
  EXPECT_LT(warp.volume, 0.6f * result.volume);
  EXPECT_LT(warp.priority, result.priority);
  EXPECT_EQ(warp.role, SoundRole::Show);
  EXPECT_EQ(warp.mostAtOnce, 1);
  const GameSoundSamples::Rendered *sound = GameSoundSamples::find(warp.sound);
  ASSERT_NE(sound, nullptr);
  const double lowest = warp.pitch * (1 - warp.pitchSpread);
  EXPECT_LT(RollExit::kSoundAt + GameSoundSamples::seconds(*sound) / lowest, RollExit::kSeconds);
}

// A point and a badge won sound on the instrument's note (no sample of
// their own: the DS has no room for one), a point's a step higher for each
// of the total, so the climb to the target is heard, the 8th the note
// itself; a badge's pair above it, quicker than your turn's figure
TEST(GameSoundsTest, PointsClimbAndBadgesRing) {
  for (const SoundMoment moment : {SoundMoment::Point, SoundMoment::Badge}) {
    EXPECT_EQ(cueOf(moment).sound, cueOf(SoundMoment::YourTurn).sound) << nameOf(moment);
    EXPECT_GT(cueOf(moment).priority, cueOf(SoundMoment::Build).priority) << nameOf(moment);
  }
  EXPECT_EQ(pointSteps(1), -12);
  EXPECT_EQ(pointSteps(8), 0);
  for (int points = 2; points <= 12; ++points)
    EXPECT_GT(pointSteps(points), pointSteps(points - 1)) << points;
  EXPECT_EQ(pointSteps(20), kHighestPointStep);
  EXPECT_GT(kBadgeSteps[0], 0);
  EXPECT_LT(kBadgeSteps[0], kBadgeSteps[1]);
  EXPECT_LT(kBadgeBeat, kYourTurnBeat);
}

// Every moment's sound soft as it plays: under an eighth of its energy
// above 3 kHz (MadeSounds_test's edge for the made sounds) at the highest
// pitch it plays at, its cue's, its spread up and a show's mark's (a
// pitch p moves each frequency f to p f, so above 3 kHz played is above
// 3 kHz / p made); the instrument's note its first quarter second, as there
TEST(GameSoundsTest, EverySoundIsSoftAtItsPitch) {
  const auto highestMark = [](SoundMoment moment) {
    switch (moment) {
    case SoundMoment::Find:
      return kRarerFindPitch;
    case SoundMoment::YourTurn:
      return pitchOfSteps(*std::ranges::max_element(kYourTurnSteps));
    case SoundMoment::Point:
      return pitchOfSteps(kHighestPointStep);
    case SoundMoment::Badge:
      return pitchOfSteps(*std::ranges::max_element(kBadgeSteps));
    default: {
      int highest = 0;
      for (const FigureNote &note : figureOf(moment))
        highest = std::max(highest, note.steps);
      return pitchOfSteps(highest);
    }
    }
  };
  for (const SoundMoment moment : kMoments) {
    const SoundCue &cue = cueOf(moment);
    const std::string_view played = playedFor(moment);
    const std::span<const std::string_view> takes =
        cue.takes.empty() ? std::span<const std::string_view>(&played, 1) : cue.takes;
    for (const std::string_view take : takes) {
      const GameSoundSamples::Rendered *sound = GameSoundSamples::find(take);
      ASSERT_NE(sound, nullptr) << nameOf(moment);
      std::vector<float> samples;
      for (const std::int16_t sample : GameSoundSamples::samples(*sound))
        samples.push_back(static_cast<float>(sample) / 32768);
      if (sound->instruments)
        samples.resize(sound->rate / 4);
      const float pitch = cue.pitch * (1 + cue.pitchSpread) * highestMark(moment);
      EXPECT_LT(ScratchPadd::Audio::SoundMeasures::energyAbove(samples, sound->rate, 3000 / pitch),
                0.125f)
          << take << " at " << pitch;
    }
  }
}

// Off is silent; a step the same sounds, softer, the loudest at the
// table's loudness; a moment's priority sent with it
TEST(GameSoundsTest, TheSoundsSetting) {
  GameSounds sounds;
  Heard heard(sounds);
  EXPECT_EQ(sounds.level(), kSoundsAtFirst);
  sounds.setLevel({});
  EXPECT_FALSE(sounds.play(SoundMoment::Tap, 0));
  sounds.setLevel({2});
  EXPECT_TRUE(sounds.play(SoundMoment::RollResult, 1));
  sounds.setLevel({SoundLevel::kLoudest});
  EXPECT_TRUE(sounds.play(SoundMoment::RollResult, 2));
  ASSERT_EQ(heard.plays.size(), 2u);
  EXPECT_EQ(heard.plays[0].name, "ping");
  EXPECT_FLOAT_EQ(heard.plays[0].settings.volume,
                  cueOf(SoundMoment::RollResult).volume * volumeOf(SoundLevel{2}));
  EXPECT_FLOAT_EQ(heard.plays[1].settings.volume, cueOf(SoundMoment::RollResult).volume);
  EXPECT_EQ(heard.plays[1].settings.priority, cueOf(SoundMoment::RollResult).priority);
}

// No more of a moment at once than its limit: the next held back (and
// logged so) until one has played out
TEST(GameSoundsTest, ALimitOnHowManyAtOnce) {
  GameSounds sounds;
  SoundLog log;
  sounds.setLog(&log);
  Heard heard(sounds);
  const int most = cueOf(SoundMoment::DiceKnock).mostAtOnce;
  for (int i = 0; i < most + 2; ++i)
    sounds.play(SoundMoment::DiceKnock, 0, {.pitch = 1});
  EXPECT_EQ(heard.plays.size(), static_cast<std::size_t>(most));
  EXPECT_EQ(log.heldBack(SoundMoment::DiceKnock), 2u);
  EXPECT_EQ(log.count(SoundMoment::DiceKnock), static_cast<std::size_t>(most));
  EXPECT_TRUE(sounds.play(SoundMoment::DiceKnock, 1)); // (they've played out)
}

// At its limit, a louder play takes the quietest one's place (a hard knock
// heard over a soft one: Gregory 15.5.8.4), and one no louder is held back
TEST(GameSoundsTest, AtItsLimitTheLouderPlays) {
  GameSounds sounds;
  SoundLog log;
  sounds.setLog(&log);
  Heard heard(sounds);
  const int most = cueOf(SoundMoment::DiceKnock).mostAtOnce;
  for (int i = 0; i < most; ++i)
    sounds.play(SoundMoment::DiceKnock, 0, {.loudness = 0.2f});
  EXPECT_FALSE(sounds.play(SoundMoment::DiceKnock, 0, {.loudness = 0.2f}));
  EXPECT_TRUE(sounds.play(SoundMoment::DiceKnock, 0, {.loudness = 0.9f}));
  EXPECT_FALSE(sounds.play(SoundMoment::DiceKnock, 0, {.loudness = 0.2f})); // (still full)
  EXPECT_EQ(log.heldBack(SoundMoment::DiceKnock), 2u);
  EXPECT_EQ(heard.plays.size(), static_cast<std::size_t>(most + 1));
}

// A knock is one of its takes for how hard the die hit: the soft one for
// the softest hits, the hard one for the hardest, and near the line
// between two, either; each take one made and rendered, and soft as played
TEST(GameSoundsTest, AKnocksTakeIsForHowHardItHit) {
  const SoundCue &knock = cueOf(SoundMoment::DiceKnock);
  ASSERT_EQ(knock.takes.size(), 3u);
  for (const std::string_view take : knock.takes)
    EXPECT_NE(GameSoundSamples::find(take), nullptr) << take;
  const auto takesFor = [&](float loudness) {
    GameSounds sounds;
    Heard heard(sounds);
    std::set<std::string> names;
    for (int i = 0; i < 200; ++i) {
      sounds.play(SoundMoment::DiceKnock, i, {.loudness = loudness});
      names.insert(heard.plays.back().name);
    }
    return names;
  };
  EXPECT_EQ(takesFor(0.1f), (std::set<std::string>{"softClack"}));
  EXPECT_EQ(takesFor(0.5f), (std::set<std::string>{"clack"}));
  EXPECT_EQ(takesFor(1.0f), (std::set<std::string>{"hardClack"}));
  EXPECT_EQ(takesFor(1.0f / 3), (std::set<std::string>{"softClack", "clack"})); // (on the line)
}

// Each play a little higher or lower, within the moment's spread; the same
// each run of a seed
TEST(GameSoundsTest, PitchVariesWithinItsSpread) {
  const auto pitches = [](std::uint64_t seed) {
    GameSounds sounds(seed);
    Heard heard(sounds);
    std::vector<float> made;
    for (int i = 0; i < 20; ++i) {
      sounds.play(SoundMoment::CardFlip, i);
      made.push_back(heard.plays.back().settings.pitch);
    }
    return made;
  };
  const std::vector<float> one = pitches(3);
  const float spread = cueOf(SoundMoment::CardFlip).pitchSpread;
  for (const float pitch : one) {
    EXPECT_GE(pitch, 1 - spread - 1e-6f);
    EXPECT_LE(pitch, 1 + spread + 1e-6f);
  }
  EXPECT_NE(*std::min_element(one.begin(), one.end()), *std::max_element(one.begin(), one.end()));
  EXPECT_EQ(one, pitches(3));
}

// A show's marks played once each as its clock passes them; a new show
// (another key) starts over; skipped, only the ending's mark plays
TEST(GameSoundsTest, AShowsMarksPlayAsItsClockPassesThem) {
  GameSounds sounds;
  SoundLog log;
  sounds.setLog(&log);
  SoundTimeline timeline(ShowKind::CardFlights);
  const std::vector<SoundMark> marks{
      {.at = 10.1, .moment = SoundMoment::CardFlip},
      {.at = 10.3, .moment = SoundMoment::CardFlip},
      {.at = 10.6, .moment = SoundMoment::RollResult, .ending = true}};
  timeline.follow(10.0, marks, 10.0, sounds, 0);
  EXPECT_EQ(log.entries().size(), 0u);
  timeline.follow(10.0, marks, 10.2, sounds, 0.2);
  timeline.follow(10.0, marks, 10.25, sounds, 0.25);
  ASSERT_EQ(log.entries().size(), 1u);
  EXPECT_EQ(log.entries()[0].show, ShowKind::CardFlights);
  // (B: the clock jumps past the rest; only the ending sounds)
  timeline.skipped();
  timeline.follow(10.0, marks, 40, sounds, 0.3);
  ASSERT_EQ(log.entries().size(), 2u);
  EXPECT_EQ(log.entries()[1].moment, SoundMoment::RollResult);
  // (another show: its marks from the start)
  timeline.follow(50.0, {{{.at = 50.0, .moment = SoundMoment::CardFlip}}}, 50.0, sounds, 0.5);
  EXPECT_EQ(log.entries().size(), 3u);
  timeline.follow(std::nullopt, marks, 60, sounds, 0.6); // (none showing: nothing)
  EXPECT_EQ(log.entries().size(), 3u);
}

// A long sound ends with its show: once the show's over, or B takes it to its
// end, what's still sounding of it is stopped, once, by the tag it was sent
// with; not one that has played out, a short one, or another show's
TEST(GameSoundsTest, ALongSoundEndsWithItsShow) {
  using ScratchPadd::Audio::StopTagged;
  const auto soundsOf = [](double lasts, bool skip, SoundMoment moment) {
    GameSounds sounds;
    Heard heard(sounds);
    std::vector<StopTagged> stops;
    sounds.setSendStop([&](const StopTagged &stop) { stops.push_back(stop); });
    SoundTimeline timeline(ShowKind::Discovery), other(ShowKind::Pieces);
    const std::vector<SoundMark> marks{{.at = 10, .moment = moment},
                                       {.at = 11, .moment = SoundMoment::Seat, .ending = true}};
    timeline.follow(10.0, marks, 10, sounds, 0);
    other.follow(10.0, {}, 10, sounds, 0);
    other.follow(std::nullopt, {}, 10, sounds, 0.05); // (another show over)
    EXPECT_TRUE(stops.empty());
    if (skip)
      timeline.skipped();
    timeline.follow(skip ? std::optional(10.0) : std::nullopt, marks, 40, sounds, lasts);
    const std::size_t atOnce = stops.size(); // (in that frame: a show can stay on after B)
    timeline.follow(std::nullopt, {}, 41, sounds, lasts + 0.1);
    EXPECT_EQ(stops.size(), atOnce);
    EXPECT_EQ(heard.plays.size(), skip ? 2u : 1u); // (its ending, after)
    EXPECT_EQ(heard.plays.back().tag, skip ? 0u : heard.plays.front().tag);
    if (!stops.empty()) {
      EXPECT_EQ(stops.front().tag, heard.plays.front().tag);
    }
    return stops.size();
  };
  for (const bool skip : {false, true}) {
    EXPECT_EQ(soundsOf(0.1, skip, SoundMoment::PlanetWater), 1u);
    EXPECT_EQ(soundsOf(3, skip, SoundMoment::PlanetWater), 0u); // (played out)
    EXPECT_EQ(soundsOf(0.01, skip, SoundMoment::CardFlip), 0u);
  }
}

// All it has for AudioPadd goes one way, as the app sends it (setSendAll): a
// sound; the stop, by that sound's tag, as its show's over; a tune; and the
// music stopped for none
TEST(GameSoundsTest, AllItSendsGoesOneWay) {
  namespace Audio = ScratchPadd::Audio;
  std::vector<Audio::PlaySound> plays;
  std::vector<Audio::StopTagged> stops;
  std::vector<std::string> tunes;
  int musicStopped = 0;
  GameSounds sounds;
  sounds.playMusic(Tune::Title);
  sounds.setSendAll([&](const auto &message) {
    using Message = std::decay_t<decltype(message)>;
    if constexpr (std::is_same_v<Message, Audio::PlaySound>) {
      plays.push_back(message);
    } else if constexpr (std::is_same_v<Message, Audio::StopTagged>) {
      stops.push_back(message);
    } else if constexpr (std::is_same_v<Message, Audio::PlayMidiSequence>) {
      tunes.push_back(message.name);
    } else {
      static_assert(std::is_same_v<Message, Audio::StopMusic>);
      ++musicStopped;
    }
  });
  EXPECT_EQ(tunes, std::vector<std::string>{"title"}); // (playing already: sent at once)
  ASSERT_TRUE(sounds.play(SoundMoment::PlanetWater, 0, {.show = ShowKind::Discovery}));
  ASSERT_EQ(plays.size(), 1u);
  EXPECT_NE(plays[0].tag, 0u);
  EXPECT_TRUE(stops.empty());
  sounds.endShow(ShowKind::Discovery, 0.1);
  ASSERT_EQ(stops.size(), 1u);
  EXPECT_EQ(stops[0].tag, plays[0].tag);
  sounds.playMusic(Tune::Game);
  EXPECT_EQ(tunes.size(), 2u);
  EXPECT_EQ(musicStopped, 0);
  sounds.playMusic(std::nullopt);
  EXPECT_EQ(musicStopped, 1);
}

// The check finds a show's sound outside every show of its kind, and a dice
// show seen whole without its throw or its result
TEST(GameSoundsTest, SoundsOutOfLineAreFound) {
  ShowLog shows;
  const ShowSeen dice{.kind = ShowKind::Dice, .on = true, .moving = true, .visible = true};
  shows.frame(1.0, 0.02, std::vector<ShowSeen>{dice}, ShowKind::Banner);
  shows.frame(2.0, 0.02, std::vector<ShowSeen>{dice}, ShowKind::Banner);
  shows.finish(2.0);
  SoundLog sounds;
  sounds.played({.at = 1.0, .moment = SoundMoment::DiceThrow, .show = ShowKind::Dice});
  sounds.played({.at = 1.5, .moment = SoundMoment::RollResult, .show = ShowKind::Dice});
  EXPECT_TRUE(soundsOutOfLine(shows, sounds, 0.05).empty());
  sounds.played({.at = 3.0, .moment = SoundMoment::DiceKnock, .show = ShowKind::Dice});
  sounds.played({.at = 3.0, .moment = SoundMoment::Tap}); // (a touch: no show)
  EXPECT_EQ(soundsOutOfLine(shows, sounds, 0.05).size(), 1u);
  SoundLog silent;
  EXPECT_EQ(soundsOutOfLine(shows, silent, 0.05).size(), 2u); // (no throw, no result)
}

// ...and a tile seen turned over with neither its planet's sound nor the
// ping, but not one the end of the game came upon in its first frames
TEST(GameSoundsTest, ASilentDiscoveryIsFound) {
  const auto found = [](double seen, std::optional<SoundMoment> heard) {
    ShowLog shows;
    const ShowSeen tile{.kind = ShowKind::Discovery, .on = true, .moving = true, .visible = true};
    for (double at = 1; at < 1 + seen; at += 0.02)
      shows.frame(at, 0.02, std::vector<ShowSeen>{tile}, ShowKind::Banner);
    shows.finish(1 + seen);
    SoundLog sounds;
    if (heard)
      sounds.played({.at = 1.01, .moment = *heard, .show = ShowKind::Discovery});
    return soundsOutOfLine(shows, sounds, 0.05).size();
  };
  EXPECT_EQ(found(2, std::nullopt), 1u);
  EXPECT_EQ(found(2, SoundMoment::CardFlip), 1u);
  EXPECT_EQ(found(2, SoundMoment::PlanetFood), 0u);
  EXPECT_EQ(found(2, SoundMoment::Find), 0u);
  EXPECT_EQ(found(0.02, std::nullopt), 0u);
}

// The win's fanfare: a tune on the instrument, once, at the sounds' level
// (Off: none), above the shows' sounds; logged as a moment
TEST(GameSoundsTest, TheFanfareIsATune) {
  GameSounds sounds;
  SoundLog log;
  sounds.setLog(&log);
  Heard heard(sounds);
  TunesHeard tunes(sounds);
  EXPECT_TRUE(sounds.play(SoundMoment::Fanfare, 0, {.show = ShowKind::Celebration}));
  EXPECT_TRUE(heard.plays.empty());
  ASSERT_EQ(tunes.tunes.size(), 1u);
  ASSERT_TRUE(tunes.tunes[0].has_value());
  EXPECT_EQ(tunes.tunes[0]->name, "fanfare");
  EXPECT_EQ(tunes.tunes[0]->sequence, sequenceOf(Tune::Fanfare));
  EXPECT_FALSE(tunes.tunes[0]->settings.loop);
  EXPECT_GT(tunes.tunes[0]->settings.priority, cueOf(SoundMoment::CardFlip).priority);
  EXPECT_EQ(log.count(SoundMoment::Fanfare), 1u);
  sounds.setLevel({});
  EXPECT_FALSE(sounds.play(SoundMoment::Fanfare, 10));
  EXPECT_EQ(tunes.tunes.size(), 1u);
}

// The music: a tune looping, sent once (asked again, it plays on), another
// in its place; the Music setting's level, Off stopping it and On bringing
// it back; below every sound; the tune playing sent to a new listener
TEST(GameSoundsTest, TheMusic) {
  GameSounds sounds;
  TunesHeard tunes(sounds);
  sounds.playMusic(Tune::Title);
  sounds.playMusic(Tune::Title);
  ASSERT_EQ(tunes.tunes.size(), 1u);
  EXPECT_EQ(tunes.tunes[0]->name, "title");
  EXPECT_TRUE(tunes.tunes[0]->settings.loop);
  EXPECT_FLOAT_EQ(tunes.tunes[0]->settings.volume,
                  volumeOf(Tune::Title) * volumeOf(kMusicAtFirst)); // (quiet, at first)
  for (const SoundMoment moment : kMoments)
    EXPECT_LT(tunes.tunes[0]->settings.priority, cueOf(moment).priority) << nameOf(moment);
  sounds.playMusic(Tune::Game);
  ASSERT_EQ(tunes.tunes.size(), 2u);
  EXPECT_EQ(tunes.tunes[1]->name, "game");
  sounds.setSettings({.music = {SoundLevel::kLoudest}});
  ASSERT_EQ(tunes.tunes.size(), 3u);
  EXPECT_FLOAT_EQ(tunes.tunes[2]->settings.volume, volumeOf(Tune::Game));
  sounds.setSettings({.music = {}});
  ASSERT_EQ(tunes.tunes.size(), 4u);
  EXPECT_FALSE(tunes.tunes[3].has_value());
  sounds.setSettings({.music = {1}});
  ASSERT_EQ(tunes.tunes.size(), 5u);
  EXPECT_EQ(tunes.tunes[4]->name, "game");
  EXPECT_FLOAT_EQ(tunes.tunes[4]->settings.volume, volumeOf(Tune::Game) * volumeOf(SoundLevel{1}));
  TunesHeard later(sounds);
  ASSERT_EQ(later.tunes.size(), 1u);
  EXPECT_EQ(later.tunes[0]->name, "game");
}

// The levels: Off silent, each step kStepDecibels louder than the one
// below, the loudest at full volume, and a press of the loudest round to
// Off; the sounds a step under the loudest at first and the music quiet,
// under them; each one's word read back, the first settings' words not
TEST(GameSoundsTest, TheLevelsGoUpInSteps) {
  EXPECT_EQ(volumeOf(SoundLevel{}), 0);
  EXPECT_FLOAT_EQ(volumeOf(SoundLevel{SoundLevel::kLoudest}), 1);
  for (int step = 1; step < SoundLevel::kLoudest; ++step)
    EXPECT_NEAR(20 * std::log10(volumeOf(SoundLevel{step + 1}) / volumeOf(SoundLevel{step})),
                kStepDecibels, 1e-3)
        << step;
  EXPECT_EQ(SoundLevel{SoundLevel::kLoudest}.louder(), SoundLevel{});
  EXPECT_EQ(SoundLevel{}.louder(), SoundLevel{1});
  EXPECT_EQ(kSoundsAtFirst.step, SoundLevel::kLoudest - 1);
  EXPECT_LT(volumeOf(kMusicAtFirst), volumeOf(kSoundsAtFirst));
  EXPECT_FALSE(kMusicAtFirst.off());
  EXPECT_EQ(SoundSettings{}.sounds, kSoundsAtFirst);
  EXPECT_EQ(SoundSettings{}.music, kMusicAtFirst);
  for (int step = 0; step <= SoundLevel::kLoudest; ++step)
    EXPECT_EQ(soundLevelFrom(wordOf(SoundLevel{step})), SoundLevel{step});
  EXPECT_EQ(wordOf(SoundLevel{}), "Off");
  EXPECT_EQ(wordOf(SoundLevel{3}), "3");
  for (const char *word : {"Quiet", "On", "Loud", "6"})
    EXPECT_FALSE(soundLevelFrom(word).has_value()) << word;
}

// Quieter bots: a bot's shows kQuieterBots as loud, yours as they are; as
// loud as yours unless set
TEST(GameSoundsTest, QuieterBots) {
  GameSounds sounds;
  Heard heard(sounds);
  sounds.play(SoundMoment::CardFlip, 0, {.bot = true});
  sounds.setSettings({.quieterBots = true});
  sounds.play(SoundMoment::CardFlip, 1, {.bot = true});
  sounds.play(SoundMoment::CardFlip, 2, {.bot = false});
  ASSERT_EQ(heard.plays.size(), 3u);
  EXPECT_NEAR(heard.plays[1].settings.volume, heard.plays[0].settings.volume * kQuieterBots, 0.001);
  EXPECT_NEAR(heard.plays[2].settings.volume, heard.plays[0].settings.volume, 0.001);
  // (a planet's, a figure of notes here, the same)
  sounds.play(SoundMoment::PlanetWater, 3, {.bot = true});
  sounds.play(SoundMoment::PlanetWater, 3, {.bot = false});
  ASSERT_EQ(heard.plays.size(), 5u);
  EXPECT_NEAR(heard.plays[3].settings.volume, heard.plays[4].settings.volume * kQuieterBots, 0.001);
}
