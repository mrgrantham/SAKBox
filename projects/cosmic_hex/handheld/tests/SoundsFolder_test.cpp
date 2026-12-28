// The sounds folder (projects/cosmic_hex/sounds): a person's file for a
// moment plays there in place of the made sound, as long and as high as it
// was on every platform, the other moments as they were; a MIDI file, its
// tune; a platform's own version; a made sound nothing plays any more not
// carried; and what's said of a file that can't be used, or files that are too
// much together. The files are made here, in code.
#include "../tools/sounds_folder/PackSounds.hpp"
#include "SoundTestFiles.hpp"

#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/SoundBudget.hpp>
#include <ScratchPadd/Audio/Engine.hpp>
#include <ScratchPadd/Audio/Output.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace CosmicHex::Handheld;
using namespace CosmicHex::SoundsFolder;
using ScratchPadd::Audio::PlaySound;
using ScratchPadd::Audio::SoundFiles::FolderFile;
using SoundTestFiles::strengthAt;
using SoundTestFiles::tone;
using SoundTestFiles::Wav;

namespace {

// A folder of files made here, gone when the test is
class Folder {
public:
  Folder() {
    const auto *test = ::testing::UnitTest::GetInstance()->current_test_info();
    path_ = std::filesystem::path(::testing::TempDir()) / (std::string("sounds-") + test->name());
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~Folder() { std::filesystem::remove_all(path_); }
  Folder(const Folder &) = delete;
  Folder &operator=(const Folder &) = delete;

  void add(const std::string &name, const std::vector<std::uint8_t> &bytes) {
    std::ofstream(path_ / name, std::ios::binary)
        .write(reinterpret_cast<const char *>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    files_.emplace_back(path_ / name);
  }
  void addTone(const std::string &name, double hertz, double seconds, std::uint32_t rate = 44100) {
    add(name, Wav{.samples = tone(hertz, seconds, rate), .rate = rate}.bytes());
  }
  Packed packed(Platform platform) const {
    std::vector<std::string> problems;
    Packed made = pack(platform, files_, problems);
    for (const std::string &problem : problems)
      ADD_FAILURE() << problem;
    return made;
  }
  // What's said (one thing, on any platform it's wrong on the same)
  std::string problem(Platform platform = Platform::Ds) const {
    std::vector<std::string> problems;
    pack(platform, files_, problems);
    EXPECT_EQ(problems.size(), 1u);
    return problems.empty() ? "" : problems.front();
  }

private:
  std::filesystem::path path_;
  std::vector<FolderFile> files_;
};

// A pack as the game sees one compiled in, in use while this lasts
class InUse {
public:
  explicit InUse(Packed packed) : packed_(std::move(packed)) {
    for (const PackedSound &sound : packed_.sounds)
      sounds_.push_back(
          {.name = sound.name,
           .bytes = sound.bytes,
           .rate = sound.rate,
           .instruments = sound.instruments,
           .coding = sound.coding,
           .moment = sound.moment ? static_cast<std::int8_t>(*sound.moment) : std::int8_t{-1}});
    for (const PackedTune &tune : packed_.tunes)
      tunes_.push_back({.tune = tune.tune, .events = tune.events, .length = tune.length});
    pack_ = {.sounds = sounds_, .tunes = tunes_};
    GameSoundSamples::use(pack_);
  }
  ~InUse() { GameSoundSamples::use(GameSoundSamples::Packs::kDesktop); }
  InUse(const InUse &) = delete;
  InUse &operator=(const InUse &) = delete;

private:
  Packed packed_;
  std::vector<GameSoundSamples::Rendered> sounds_;
  std::vector<GameSoundSamples::TuneFile> tunes_;
  GameSoundSamples::Pack pack_;
};

const PackedSound *soundNamed(const Packed &packed, std::string_view name) {
  const auto found = std::ranges::find(packed.sounds, name, &PackedSound::name);
  return found == packed.sounds.end() ? nullptr : &*found;
}

std::set<std::string> namesIn(const Packed &packed) {
  std::set<std::string> names;
  for (const PackedSound &sound : packed.sounds)
    names.insert(sound.name);
  return names;
}

// What the game sends for a moment
PlaySound playOf(SoundMoment moment) {
  GameSounds sounds;
  PlaySound sent;
  sounds.setSend([&](const PlaySound &play) { sent = play; });
  sounds.setLevel({SoundLevel::kLoudest});
  sounds.play(moment, 0);
  return sent;
}

// How many moments play the made sound `name`, and no takes of it
int playing(std::string_view name) {
  int moments = 0;
  for (std::size_t i = 0; i < kSoundMoments; ++i) {
    const SoundCue &cue = cueOf(static_cast<SoundMoment>(i));
    moments += cue.takes.empty() && cue.sound == name ? 1 : 0;
  }
  return moments;
}

// A MIDI file's track: `keys` together, held half a second, `times` over,
// one after another (at a file's own 120 beats a minute)
std::vector<std::uint8_t> chords(const std::vector<int> &keys, int times) {
  std::vector<std::uint8_t> track;
  for (int i = 0; i < times; ++i) {
    for (const int key : keys)
      track.insert(track.end(), {0, 0x90, static_cast<std::uint8_t>(key), 100});
    for (std::size_t k = 0; k < keys.size(); ++k) {
      if (k == 0)
        track.insert(track.end(), {0x83, 0x60}); // (480 ticks: a beat)
      else
        track.push_back(0);
      track.insert(track.end(), {0x80, static_cast<std::uint8_t>(keys[k]), 0});
    }
  }
  return track;
}
std::vector<std::uint8_t> midiOf(const std::vector<int> &keys, int times = 1) {
  return SoundTestFiles::Midi{.tracks = {chords(keys, times)}}.bytes();
}

bool has(const std::string &text, const std::string &words) {
  return text.find(words) != std::string::npos;
}

} // namespace

// The names a file can have come from the game's own table: one for every
// moment and tune, no two alike, none needing care in a shell
TEST(SoundsFolderTest, EveryMomentAndTuneHasAFilesName) {
  const auto names = folderNames();
  EXPECT_EQ(names.sounds.size(), kSoundMoments - 1); // (the fanfare's a tune)
  EXPECT_EQ(names.tunes.size(), kTunes);
  std::set<std::string> all(names.sounds.begin(), names.sounds.end());
  all.insert(names.tunes.begin(), names.tunes.end());
  EXPECT_EQ(all.size(), names.sounds.size() + names.tunes.size());
  for (const std::string &name : all) {
    EXPECT_FALSE(name.empty());
    EXPECT_EQ(name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-"), std::string::npos)
        << name;
  }
}

// With nothing in the folder, each platform's sounds are the ones the game
// makes, no more and no fewer: a DS hasn't the planets', whose notes are on
// the instrument it has already
TEST(SoundsFolderTest, AnEmptyFolderIsTheGamesOwnSounds) {
  for (const Platform platform : kPlatforms) {
    const Packed packed = Folder().packed(platform);
    std::set<std::string> own{"tap",   "refusal", "rattle", "softClack", "clack", "hardClack",
                              "flick", "ping",    "land",   "place",     "sweep", "note"};
    if (platform != Platform::Ds)
      own.insert({"drips", "flame", "glass", "plucks", "stones", "runUp"});
    EXPECT_EQ(namesIn(packed), own) << nameOf(platform);
    EXPECT_LE(packed.takes, packed.share);
    for (const PackedSound &sound : packed.sounds)
      EXPECT_FALSE(sound.moment);
  }
}

// On each platform it's the same sound: as long, as high and as loud, at
// that platform's rate and in its coding
TEST(SoundsFolderTest, AFileIsTheSameSoundOnEveryPlatform) {
  Folder folder;
  folder.addTone("dice-throw.wav", 700, 0.12);
  for (const Platform platform : kPlatforms) {
    const InUse inUse(folder.packed(platform));
    const GameSoundSamples::Rendered *file = GameSoundSamples::fileFor(SoundMoment::DiceThrow);
    ASSERT_NE(file, nullptr) << nameOf(platform);
    EXPECT_EQ(file->rate, platform == Platform::Ds        ? 12000u
                          : platform == Platform::ThreeDs ? 32728u
                                                          : 48000u);
    EXPECT_EQ(file->coding, platform == Platform::Ds ? GameSoundSamples::Coding::ImaAdpcm
                                                     : GameSoundSamples::Coding::Pcm16);
    EXPECT_NEAR(GameSoundSamples::seconds(*file), 0.12, 0.001);
    std::vector<std::int16_t> samples = GameSoundSamples::samples(*file);
    samples.resize(samples.size() * 9 / 10); // (before it fades)
    EXPECT_NEAR(strengthAt(700, samples, file->rate, 32767), 0.5, 0.03) << nameOf(platform);
    EXPECT_LT(strengthAt(1400, samples, file->rate, 32767), 0.03) << nameOf(platform);
  }
}

// Several moments share a made sound: a file for one leaves the others with
// it. Its moment plays it at the moment's loudness and priority, and at the
// pitch it was made at, not the one the table gives the made sound there
TEST(SoundsFolderTest, AFileIsForItsMomentAlone) {
  std::vector<PlaySound> before;
  {
    const InUse inUse(Folder().packed(Platform::Ds));
    for (std::size_t i = 0; i < kSoundMoments; ++i)
      before.push_back(playOf(static_cast<SoundMoment>(i)));
  }
  // (each that shares its made sound with others, at a pitch of its own)
  const auto shares = [](SoundMoment moment) {
    const SoundCue &cue = cueOf(moment);
    return playing(cue.sound) > 1 && cue.pitch != 1 && cue.pitchSpread == 0;
  };
  std::vector<SoundMoment> moments;
  for (std::size_t i = 0; i < kSoundMoments; ++i)
    if (const auto moment = static_cast<SoundMoment>(i);
        moment != SoundMoment::Fanfare && shares(moment))
      moments.push_back(moment);
  ASSERT_FALSE(moments.empty());
  for (const SoundMoment changed : moments) {
    Folder folder;
    const std::string file = fileNameOf(changed) + ".wav";
    folder.addTone(file, 700, 0.05);
    const InUse inUse(folder.packed(Platform::Ds));
    for (std::size_t i = 0; i < kSoundMoments; ++i) {
      const auto moment = static_cast<SoundMoment>(i);
      const PlaySound now = playOf(moment);
      EXPECT_EQ(now.name, moment == changed ? file : before[i].name) << fileNameOf(moment);
      EXPECT_FLOAT_EQ(now.settings.volume, before[i].settings.volume);
      EXPECT_EQ(now.settings.priority, before[i].settings.priority);
      EXPECT_FLOAT_EQ(now.settings.pitch, moment == changed ? 1 : before[i].settings.pitch);
    }
  }
}

// A planet's file plays once, where a DS had a figure of notes; one for the
// other platforms alone leaves the DS its notes
TEST(SoundsFolderTest, APlanetsFileInPlaceOfItsNotes) {
  const auto marksWith = [](const Folder &folder) {
    const InUse inUse(folder.packed(Platform::Ds));
    std::vector<SoundMark> marks;
    addMarks(marks, {.moment = SoundMoment::PlanetWater});
    return std::pair{marks.size(), playOf(SoundMoment::PlanetWater).name};
  };
  const std::size_t notes = cueOf(SoundMoment::PlanetWater).figure.notes.size();
  EXPECT_EQ(marksWith(Folder()), (std::pair{notes, std::string("note")}));
  Folder everywhere;
  everywhere.addTone("planet-water.wav", 700, 0.1);
  EXPECT_EQ(marksWith(everywhere), (std::pair{std::size_t{1}, std::string("planet-water.wav")}));
  Folder others;
  others.addTone("planet-water.desktop.wav", 700, 0.5);
  EXPECT_EQ(marksWith(others), (std::pair{notes, std::string("note")}));
  EXPECT_NE(soundNamed(others.packed(Platform::Desktop), "planet-water.wav"), nullptr);
}

// A platform's own version is that platform's alone
TEST(SoundsFolderTest, APlatformsOwnVersion) {
  Folder folder;
  folder.addTone("tap.wav", 700, 0.4);
  folder.addTone("tap.ds.wav", 500, 0.03);
  EXPECT_NEAR(soundNamed(folder.packed(Platform::Ds), "tap.wav")->seconds, 0.03, 0.001);
  EXPECT_NEAR(soundNamed(folder.packed(Platform::ThreeDs), "tap.wav")->seconds, 0.4, 0.001);
  EXPECT_NEAR(soundNamed(folder.packed(Platform::Desktop), "tap.wav")->seconds, 0.4, 0.001);
  // ...and the only one there is, where there's no other
  Folder dsOnly;
  dsOnly.addTone("tap.ds.wav", 500, 0.03);
  EXPECT_NE(soundNamed(dsOnly.packed(Platform::Ds), "tap.wav"), nullptr);
  EXPECT_EQ(soundNamed(dsOnly.packed(Platform::Desktop), "tap.wav"), nullptr);
  EXPECT_NE(soundNamed(dsOnly.packed(Platform::Desktop), "tap"), nullptr);
}

// A made sound goes when the last moment that plays it has a file, and only
// then; the dice's knocks' three takes with their one file (but for the one
// a die settling plays too)
TEST(SoundsFolderTest, AMadeSoundNothingPlaysIsntCarried) {
  const Packed before = Folder().packed(Platform::Ds);
  Folder knocks;
  knocks.addTone("dice-knock.wav", 700, 0.02);
  const Packed packed = knocks.packed(Platform::Ds);
  int gone = 0;
  for (const std::string_view take : cueOf(SoundMoment::DiceKnock).takes) {
    EXPECT_NE(soundNamed(before, take), nullptr);
    const bool played = playing(take) > 0; // (by another moment)
    EXPECT_EQ(soundNamed(packed, take) != nullptr, played) << take;
    gone += played ? 0 : 1;
  }
  EXPECT_GT(gone, 0);
  EXPECT_LT(packed.takes, before.takes); // (their memory back)

  std::vector<std::string> sharing; // (the moments that play "place")
  for (std::size_t i = 0; i < kSoundMoments; ++i)
    if (cueOf(static_cast<SoundMoment>(i)).sound == "place")
      sharing.push_back(fileNameOf(static_cast<SoundMoment>(i)));
  ASSERT_GT(sharing.size(), 1u);
  Folder folder;
  for (std::size_t i = 0; i < sharing.size(); ++i) {
    EXPECT_NE(soundNamed(folder.packed(Platform::Ds), "place"), nullptr);
    folder.addTone(sharing[i] + ".wav", 700, 0.01);
  }
  EXPECT_EQ(soundNamed(folder.packed(Platform::Ds), "place"), nullptr);
}

// A file at fewer samples a second than a DS plays at stays so there, where
// they're memory: how the README says to save a third
TEST(SoundsFolderTest, AFileAtALowerRateStaysSmallOnADs) {
  Folder folder;
  folder.addTone("tap.wav", 700, 0.12, 8000);
  const Packed ds = folder.packed(Platform::Ds), threeDs = folder.packed(Platform::ThreeDs);
  const PackedSound *small = soundNamed(ds, "tap.wav"), *full = soundNamed(threeDs, "tap.wav");
  ASSERT_TRUE(small && full);
  EXPECT_EQ(small->rate, 8000u);
  EXPECT_NEAR(small->seconds, 0.12, 0.001);
  EXPECT_NEAR(static_cast<double>(small->bytes.size()), 0.12 * 8000 / 2, 8);
  EXPECT_EQ(full->rate, 32728u);
}

// What a file takes of its platform's share: on a DS its 4 bits a sample; on a
// desktop as the mixer holds it; on a 3DS, with little memory and the program
// in it, its 16 bits there as well
TEST(SoundsFolderTest, WhatAFileTakes) {
  Folder folder;
  folder.addTone("tap.wav", 700, 0.1);
  const auto takenOn = [&](Platform platform) {
    const Packed packed = folder.packed(platform);
    const PackedSound *file = soundNamed(packed, "tap.wav");
    return file ? std::pair{file->takes, file->bytes.size()}
                : std::pair<std::size_t, std::size_t>{};
  };
  const auto [ds, dsBytes] = takenOn(Platform::Ds);
  EXPECT_EQ(ds, dsBytes + 76);
  const auto [threeDs, threeDsBytes] = takenOn(Platform::ThreeDs);
  EXPECT_EQ(threeDsBytes, 2u * 3273);
  EXPECT_EQ(threeDs, 3273u * (4 + 2) + 256);
  const auto [desktop, desktopBytes] = takenOn(Platform::Desktop);
  EXPECT_EQ(desktopBytes, 2u * 4800);
  EXPECT_EQ(desktop, 4800u * 4 + 256);
}

TEST(SoundsFolderTest, WhatsWrongWithAFileIsSaid) {
  const auto saidOf = [](const std::string &name, const std::vector<std::uint8_t> &bytes) {
    Folder folder;
    folder.add(name, bytes);
    return folder.problem();
  };
  const std::vector<std::uint8_t> good = Wav{.samples = tone(440, 0.1, 48000)}.bytes();
  const std::string unknown = saidOf("dice-trow.wav", good);
  EXPECT_TRUE(has(unknown, "dice-trow.wav: the game has nothing called \"dice-trow\"")) << unknown;
  EXPECT_TRUE(has(unknown, "is it dice-throw.wav?")) << unknown;
  for (const std::string &name : folderNames().sounds)
    EXPECT_TRUE(has(unknown, name)) << name;
  EXPECT_TRUE(has(saidOf("tap.wav", {1, 2, 3}), "tap.wav isn't a WAV file"));
  EXPECT_TRUE(has(saidOf("tap.wav", Wav{.samples = tone(440, 3, 8000), .rate = 8000}.bytes()),
                  "tap.wav is 3.0 s long, and a sound can be 2.0 s at most"));
  EXPECT_TRUE(has(saidOf("tap.wav", Wav{.samples = {}}.bytes()), "tap.wav holds no sound"));
  EXPECT_TRUE(has(saidOf("fanfare.wav", good), "fanfare is a tune"));
}

// A MIDI file plays as the tune it's named after, as long as it is, the
// others as they were: all of it elsewhere, and on a DS its notes' starts
TEST(SoundsFolderTest, AMidiFileIsItsTune) {
  std::vector<double> before;
  before.reserve(kTunes);
  for (std::size_t i = 0; i < kTunes; ++i)
    before.push_back(secondsOf(static_cast<Tune>(i)));
  Folder folder;
  folder.add("title.mid", midiOf({60}, 4)); // (on a DS each rings on into the next three)
  for (const Platform platform : kPlatforms) {
    const InUse inUse(folder.packed(platform));
    EXPECT_NEAR(secondsOf(Tune::Title), 2, 0.0011); // (past its last note's end)
    for (std::size_t i = 1; i < kTunes; ++i)
      EXPECT_DOUBLE_EQ(secondsOf(static_cast<Tune>(i)), before[i]);
    const auto sequence = sequenceOf(Tune::Title);
    EXPECT_DOUBLE_EQ(static_cast<double>(sequence->frames) / kTuneTicksPerSecond,
                     secondsOf(Tune::Title));
    ASSERT_EQ(sequence->events.size(), platform == Platform::Ds ? 4u : 8u);
    EXPECT_EQ(sequence->events[platform == Platform::Ds ? 1 : 2].frame, 500u); // (its second)
    // ...and it's what the game sends for the title
    GameSounds sounds;
    std::shared_ptr<const ScratchPadd::Audio::MidiSequence> sent;
    sounds.setSendTune([&](const auto &play) { sent = play ? play->sequence : nullptr; });
    sounds.setLevel({SoundLevel::kLoudest});
    sounds.playMusic(Tune::Title);
    ASSERT_TRUE(sent);
    EXPECT_EQ(sent->events.size(), sequence->events.size());
  }
}

// A tune's file can fade, turn down, go to one side, bend and change
// instrument: the game's own tune after it sounds as it always does, on the
// mixer's platforms (a DS plays only the notes' starts)
TEST(SoundsFolderTest, TheGamesOwnTuneAfterAFileIsAsItWas) {
  Folder folder;
  folder.add("title.mid",
             SoundTestFiles::Midi{
                 .tracks = {{0,    0xC0, 48,                               // (strings)
                             0,    0xB0, 7,    30,  0,    0xB0, 10,   0,   // quiet, to the left
                             0,    0xE0, 0,    0,   0,    0x90, 60,   100, // bent down, a note
                             0x83, 0x60, 0xB0, 11,  0,                     // faded to nothing
                             0,    0xB0, 64,   127, 0x83, 0x60, 0x80, 60,  0}}} // the pedal down
                 .bytes());
  namespace Audio = ScratchPadd::Audio;
  for (const auto &[platform, rate] : {std::pair{Platform::ThreeDs, SoundBudget::kThreeDsRate},
                                       std::pair{Platform::Desktop, SoundBudget::kDesktopRate}}) {
    const InUse inUse(folder.packed(platform));
    const auto played = [rate](const std::vector<Tune> &tunes) {
      Audio::OfflineOutput output(rate);
      Audio::Engine engine(output);
      std::string error;
      EXPECT_TRUE(engine.start(error)) << error;
      std::vector<float> heard(static_cast<std::size_t>(2 * rate) * 4); // (four seconds of each)
      for (const Tune tune : tunes) {
        EXPECT_TRUE(engine.playMidi(retimed(*sequenceOf(tune), kTuneTicksPerSecond, rate),
                                    {.volume = volumeOf(tune), .loop = loops(tune)}, error))
            << error;
        output.render(heard.data(), static_cast<std::uint32_t>(heard.size() / 2));
      }
      // (past the mixer's first block, where the level moves to the tune's)
      heard.erase(heard.begin(), heard.begin() + 2 * Audio::Mixer::kMaxBlock);
      return heard;
    };
    const std::vector<float> alone = played({Tune::Game});
    EXPECT_GT(std::ranges::max(alone), 0.01f);
    // (to a float's rounding: the notes are added up in another order)
    const std::vector<float> after = played({Tune::Title, Tune::Game});
    float apart = 0;
    for (std::size_t i = 0; i < alone.size(); ++i)
      apart = std::max(apart, std::abs(after[i] - alone[i]));
    EXPECT_LT(apart, 1e-6f) << nameOf(platform);
  }
}

// The win's, by its moment as the game plays it: once
TEST(SoundsFolderTest, TheFanfaresFile) {
  Folder folder;
  folder.add("fanfare.mid", midiOf({60, 64, 67, 72, 76, 79, 84, 88}));
  const InUse inUse(folder.packed(Platform::Ds));
  GameSounds sounds;
  std::optional<ScratchPadd::Audio::PlayMidiSequence> sent;
  sounds.setSendTune([&](const auto &play) { sent = play; });
  EXPECT_TRUE(sounds.play(SoundMoment::Fanfare, 0));
  ASSERT_TRUE(sent);
  EXPECT_EQ(sent->sequence->events.size(), 8u);
  EXPECT_FALSE(sent->settings.loop);
}

// What a DS can't play of a tune is said, with where; elsewhere it plays,
// and a version of the DS's own puts it right
TEST(SoundsFolderTest, MoreThanADsCanPlayIsSaid) {
  const auto saidOf = [](const std::string &name, const std::vector<std::uint8_t> &bytes) {
    Folder folder;
    folder.add(name, bytes);
    folder.packed(Platform::ThreeDs);
    folder.packed(Platform::Desktop);
    const std::string said = folder.problem(Platform::Ds);
    folder.add(name.substr(0, name.find('.')) + ".ds.mid", midiOf({60}));
    folder.packed(Platform::Ds);
    return said;
  };
  // (three every half second, each ringing a second and a half: nine at once,
  // from its first, as the round before's still ring)
  const std::string crowded = saidOf("game.mid", midiOf({60, 64, 67}, 8));
  EXPECT_TRUE(has(crowded, "game.mid has 9 notes ringing at once at 0:00 on the DS")) << crowded;
  EXPECT_TRUE(has(crowded, "and 5 can")) << crowded;
  EXPECT_TRUE(has(crowded, "give the DS its own (game.ds.mid)")) << crowded;
  const std::string high = saidOf("title.mid", midiOf({97}));
  EXPECT_TRUE(has(high, "title.mid goes up to key 97 at 0:00, and the DS's note only to 96"))
      << high;
  const std::string many = saidOf("title.mid", midiOf({60}, 1001));
  EXPECT_TRUE(has(many, "title.mid has 1,001 notes, and the DS has room for 1,000")) << many;
  // (one note, a tenth of a second long, round and round)
  const std::string shortLoop = saidOf(
      "title.mid", SoundTestFiles::Midi{.tracks = {{0, 0x90, 60, 100, 96, 0x80, 60, 0}}}.bytes());
  EXPECT_TRUE(has(shortLoop, "title.mid has 15 notes ringing at once at 0:00")) << shortLoop;
  // Each few enough, together too many
  Folder two;
  two.add("title.mid", midiOf({60}, 600));
  two.add("game.mid", midiOf({60}, 600));
  EXPECT_TRUE(has(two.problem(Platform::Ds), "together the tunes have 1,200 notes"));
  EXPECT_TRUE(has(two.problem(Platform::Ds), "or give the DS its own (title.ds.mid)"));
}

// A file that's the DS's own already isn't told to be made one
TEST(SoundsFolderTest, TheDssOwnIsntAskedForTwice) {
  const auto saidOf =
      [](const std::vector<std::pair<std::string, std::vector<std::uint8_t>>> &all) {
        Folder folder;
        for (const auto &[name, bytes] : all)
          folder.add(name, bytes);
        return folder.problem(Platform::Ds);
      };
  for (const auto &[keys, times] :
       {std::pair{std::vector<int>{60, 64, 67}, 8}, std::pair{std::vector<int>{97}, 1},
        std::pair{std::vector<int>{60}, 1001}}) {
    EXPECT_TRUE(has(saidOf({{"game.mid", midiOf(keys, times)}}), "its own (game.ds.mid)"));
    const std::string said = saidOf({{"game.ds.mid", midiOf(keys, times)}});
    EXPECT_FALSE(has(said, "its own")) << said;
  }
  const std::vector<std::uint8_t> many = midiOf({60}, 600);
  EXPECT_TRUE(has(saidOf({{"title.ds.mid", many}, {"game.mid", many}}), "its own (game.ds.mid)"));
  EXPECT_FALSE(has(saidOf({{"title.ds.mid", many}, {"game.ds.mid", many}}), "its own"));

  // Sounds: the largest that isn't the DS's own yet, if there is one
  const auto sound = [](double seconds) {
    return Wav{.samples = tone(700, seconds, 44100), .rate = 44100}.bytes();
  };
  const std::string both = saidOf({{"build.ds.wav", sound(0.9)}, {"banner.wav", sound(0.3)}});
  EXPECT_TRUE(has(both, "build.ds.wav 5,480 (0.90 s) and banner.wav")) << both;
  EXPECT_TRUE(
      has(both, "Make one shorter, or give the DS a smaller one of its own (banner.ds.wav)"))
      << both;
  const std::string one = saidOf({{"build.wav", sound(0.1)}, {"build.ds.wav", sound(0.9)}});
  EXPECT_TRUE(has(one, "Make one shorter: a tenth of a second is 600 bytes there")) << one;
}

TEST(SoundsFolderTest, WhatNoPlatformCanPlayIsSaid) {
  const auto saidOf = [](const std::vector<std::uint8_t> &bytes, Platform platform) {
    Folder folder;
    folder.add("title.mid", bytes);
    return folder.problem(platform);
  };
  for (const Platform platform : kPlatforms) {
    EXPECT_TRUE(has(saidOf({1, 2, 3}, platform), "title.mid isn't a MIDI file"));
    EXPECT_TRUE(has(saidOf(midiOf({60}, 1300), platform), "title.mid is"));
  }
  // (a note and its end, over and over, a twentieth of a second each)
  const auto events = [](int notes) {
    return SoundTestFiles::Midi{.tracks = {chords({60}, notes)}, .division = 4800}.bytes();
  };
  for (const Platform platform : {Platform::ThreeDs, Platform::Desktop}) {
    EXPECT_TRUE(has(saidOf(events(10001), platform),
                    "title.mid has 20,002 events, and a tune can have 20,000: make it shorter"));
    Folder most;
    most.add("title.mid", events(10000));
    most.packed(platform);
  }
  std::vector<int> keys;
  for (int key = 30; key < 79; ++key)
    keys.push_back(key);
  EXPECT_TRUE(has(saidOf(midiOf(keys), Platform::Desktop),
                  "title.mid holds 49 notes at once at 0:00, and the instrument plays 48"));
}

// Over a DS's share together: how far, what takes it, and what to do; the
// others have room
TEST(SoundsFolderTest, TooMuchTogetherIsSaid) {
  Folder folder;
  folder.addTone("banner.wav", 700, 0.3);
  folder.addTone("build.wav", 700, 0.5);
  const std::string said = folder.problem(Platform::Ds);
  EXPECT_TRUE(has(said, "together the sounds take")) << said;
  EXPECT_TRUE(has(said, "bytes on the DS, which has 24,576 for them")) << said;
  EXPECT_TRUE(has(said, "build.wav 3,080 (0.50 s) and banner.wav")) << said; // (the largest first)
  EXPECT_TRUE(has(said, "a smaller one of its own (build.ds.wav)")) << said;
  folder.packed(Platform::ThreeDs);
  folder.packed(Platform::Desktop);
  // ...and past a megabyte on a 3DS
  Folder big;
  for (const char *name : {"tap.3ds.wav", "no.3ds.wav", "build.3ds.wav"})
    big.addTone(name, 700, 1.9);
  EXPECT_TRUE(has(big.problem(Platform::ThreeDs), "bytes on the 3DS, which has 1,048,576"));
  big.packed(Platform::Ds);
}

// A source to compile: the sounds by name, a person's marked with its moment
TEST(SoundsFolderTest, ThePackAsSource) {
  Folder folder;
  folder.addTone("tap.wav", 700, 0.03);
  std::ostringstream out;
  writeSource(out, folder.packed(Platform::ThreeDs), "kThreeDs");
  EXPECT_TRUE(has(out.str(), "const Pack kThreeDs{"));
  EXPECT_TRUE(has(out.str(), ".name = \"tap.wav\""));
  EXPECT_TRUE(has(out.str(), ".coding = Coding::Pcm16"));
  EXPECT_TRUE(has(out.str(), ".moment = 0}"));
}
