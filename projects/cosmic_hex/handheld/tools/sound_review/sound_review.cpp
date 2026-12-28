// sound_review - Cosmic Hex's sounds reviewed: each moment's sound heard
// as each platform plays it (PlatformRenders: the DS's hardware, the 3DS's
// and a Mac's mixer) and measured (SoundAnalysis: its loudness, where its
// energy lies, how hard it starts, its coding noise), as it was before the
// gentler pass (BeforeSounds, kept here) and as the game makes it now
// (Versions); the dice the owner may pick (DiceVariants) beside the
// game's; how often each repeats in scripted games; and a typical turn of
// a game heard before and after, on each platform.
//
//   bazel run //projects/cosmic_hex/handheld:sound_review -- OUT_DIR [GAMES]
//
// Writes into OUT_DIR:
//   repetition.csv   each moment: how often a game plays it, in bursts,
//                    and how many its limit held back
//   knocks.csv       the dice's knocks: how hard they hit, the takes
//                    played, and how many a throw
//   banks.csv        each version's sounds: their bytes on the DS, and
//                    IMA-ADPCM's noise in each
//   moments.csv      each moment, version and platform: the measures
//   dice.csv         each version's dice sounds alone: the measures
//   montage.csv      a turn of a game, before and after, each platform
//   ab-strips/PLATFORM/NN-MOMENT.wav   each moment before, then after, at
//                    the same gain (their levels as they are)
//   dice/PLATFORM/VERSION-alone.wav    a soft, a firm and a hard knock,
//                    the dice shaken, the home die spun and settling
//   dice/PLATFORM/VERSION-throw.wav    a throw from a game, knocks and all
//   montage/PLATFORM-before.wav, montage/PLATFORM-after.wav
#include "PlatformRenders.hpp"
#include "SoundAnalysis.hpp"
#include "Versions.hpp"

#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/GameTunes.hpp>
#include <CosmicHex/Handheld/ScriptedGame.hpp>
#include <ScratchPadd/Audio/ImaAdpcm.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>
#include <ScratchPadd/Audio/MidiEvent.hpp>
#include <ScratchPadd/Audio/WavReader.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace CosmicHex::SoundReview;
using CosmicHex::Handheld::SoundMoment;
using ScratchPadd::Audio::MidiSequence;
using ScratchPadd::Audio::PlayMidiSequence;

// The listening level the files are brought to: the roll result before
// the gentler pass, its loudest 400 ms (the moments), a turn before it,
// whole (the montages), the game's dice throw now, whole (the dice)
constexpr double kMomentsLufs = -18, kMontageLufs = -20, kDiceLufs = -20;
constexpr double kMontageSeconds = 20, kMontageLead = 2;

std::string fileNameOf(SoundMoment moment) {
  std::string name(CosmicHex::Handheld::nameOf(moment));
  std::replace(name.begin(), name.end(), ' ', '-');
  char number[8];
  std::snprintf(number, sizeof number, "%02d-", static_cast<int>(moment));
  return number + name;
}

// A file to write (the tool stops if it can't be)
std::FILE *openForWriting(const std::filesystem::path &path) {
  // (string(): a path's own characters are wide on Windows)
  std::FILE *file = std::fopen(path.string().c_str(), "w");
  if (!file) {
    std::fprintf(stderr, "can't write %s\n", path.string().c_str());
    std::exit(1);
  }
  return file;
}

void writeWav(const std::filesystem::path &path, const Stereo &sound) {
  std::filesystem::create_directories(path.parent_path());
  std::vector<std::int16_t> samples(sound.samples.size());
  std::transform(sound.samples.begin(), sound.samples.end(), samples.begin(), [](float value) {
    return static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767));
  });
  const std::vector<std::uint8_t> wav = ScratchPadd::Audio::Wav::write16(samples, sound.rate, 2);
  std::ofstream(path, std::ios::binary)
      .write(reinterpret_cast<const char *>(wav.data()), static_cast<std::streamsize>(wav.size()));
}

double medianOf(std::vector<double> values) {
  if (values.empty())
    return 0;
  std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2),
                   values.end());
  return values[values.size() / 2];
}

// -------------------------------------------------------------- the games

// A scripted game's moments as it played them, its music's changes, and
// how many of each moment its limit held back
struct GameHeard {
  std::vector<Heard> heard;
  std::vector<TuneChange> tunes;
  std::array<std::size_t, CosmicHex::Handheld::kSoundMoments> heldBack{};
  double seconds = 0;
};

GameHeard playGame(std::uint64_t seed) {
  CosmicHex::Handheld::ScriptedGame game({.seed = seed});
  GameHeard out;
  // (each play as sent, beside the log: the log has the moment, the send
  // its sound, pan and the rest; a bot's turn as the shows show it)
  std::vector<Heard> sent;
  game.listen(
      [&](const ScratchPadd::Audio::PlaySound &play) {
        const auto &latest = game.shows().latest();
        sent.push_back({.at = game.seconds(),
                        .sound = play.name,
                        .settings = play.settings,
                        .bot = latest && latest->state.turn != 0});
      },
      [&](const std::optional<PlayMidiSequence> &play) {
        out.tunes.push_back({.at = game.seconds(), .play = play});
      });
  game.run();
  std::size_t next = 0;
  for (const auto &entry : game.sounds().entries()) {
    if (entry.moment == SoundMoment::Fanfare || next >= sent.size())
      continue;
    Heard heard = sent[next++];
    heard.moment = entry.moment;
    out.heard.push_back(heard);
  }
  for (std::size_t m = 0; m < out.heldBack.size(); ++m)
    out.heldBack[m] = game.sounds().heldBack(static_cast<SoundMoment>(m));
  out.seconds = game.seconds();
  std::fprintf(stderr, "game %llu: %.0f s, %zu sounds\n", static_cast<unsigned long long>(seed),
               out.seconds, out.heard.size());
  return out;
}

void writeRepetition(const std::filesystem::path &path, const std::vector<GameHeard> &games) {
  std::FILE *out = openForWriting(path);
  std::fprintf(out, "moment,per_game,per_minute,share_of_all,median_gap_s,within_1s_of_last,"
                    "median_volume,bots_share,held_back_per_game\n");
  double minutes = 0;
  std::size_t all = 0;
  for (const GameHeard &game : games) {
    minutes += game.seconds / 60;
    all += game.heard.size();
  }
  const auto perGame = [&](std::size_t count) {
    return static_cast<double>(count) / static_cast<double>(games.size());
  };
  for (std::size_t m = 0; m < CosmicHex::Handheld::kSoundMoments; ++m) {
    const auto moment = static_cast<SoundMoment>(m);
    std::vector<double> gaps, volumes;
    std::size_t count = 0, close = 0, bots = 0, heldBack = 0;
    for (const GameHeard &game : games) {
      heldBack += game.heldBack[m];
      double last = -1e9;
      for (const Heard &heard : game.heard) {
        if (heard.moment != moment)
          continue;
        ++count;
        bots += heard.bot ? 1 : 0;
        volumes.push_back(heard.settings.volume);
        if (last > -1e9)
          gaps.push_back(heard.at - last);
        close += heard.at - last < 1 ? 1 : 0;
        last = heard.at;
      }
    }
    std::fprintf(
        out, "%s,%.1f,%.2f,%.3f,%.2f,%.3f,%.3f,%.2f,%.1f\n",
        std::string(CosmicHex::Handheld::nameOf(moment)).c_str(), perGame(count),
        static_cast<double>(count) / minutes,
        static_cast<double>(count) / static_cast<double>(std::max<std::size_t>(1, all)),
        medianOf(gaps), count ? static_cast<double>(close) / static_cast<double>(count) : 0,
        medianOf(volumes), count ? static_cast<double>(bots) / static_cast<double>(count) : 0.0,
        perGame(heldBack));
  }
  std::fprintf(out, "all,%.1f,%.2f,1,,,,,\n", perGame(all), static_cast<double>(all) / minutes);
  std::fclose(out);
}

// The dice's knocks: how hard the physics says each hit (the loudness the
// game asked, 0 to 1), which take played, and how many knocked a throw
void writeKnocks(const std::filesystem::path &path, const std::vector<GameHeard> &games) {
  using namespace CosmicHex::Handheld;
  const float table = cueOf(SoundMoment::DiceKnock).volume * volumeOf(kSoundsAtFirst);
  std::vector<double> loudness, perThrow;
  std::map<std::string, std::size_t> takes;
  std::size_t knocks = 0, heldBack = 0;
  for (const GameHeard &game : games) {
    heldBack += game.heldBack[static_cast<std::size_t>(SoundMoment::DiceKnock)];
    int thisThrow = -1;
    for (const Heard &heard : game.heard) {
      if (heard.moment == SoundMoment::DiceThrow) {
        if (thisThrow >= 0)
          perThrow.push_back(thisThrow);
        thisThrow = 0;
      } else if (heard.moment == SoundMoment::DiceKnock) {
        // (quieter bots are off in the scripted games: the volume is the table's and the hit's)
        loudness.push_back(heard.settings.volume / table);
        ++takes[heard.sound];
        ++knocks;
        thisThrow += thisThrow >= 0 ? 1 : 0;
      }
    }
    if (thisThrow >= 0)
      perThrow.push_back(thisThrow);
  }
  std::sort(loudness.begin(), loudness.end());
  const auto quantile = [&](double q) {
    return loudness.empty() ? 0.0 : loudness[static_cast<std::size_t>(q * (loudness.size() - 1))];
  };
  std::FILE *out = openForWriting(path);
  std::fprintf(out, "measure,value\n");
  std::fprintf(out, "knocks_per_game,%.1f\n", static_cast<double>(knocks) / games.size());
  std::fprintf(out, "held_back_per_game,%.1f\n", static_cast<double>(heldBack) / games.size());
  std::fprintf(out, "knocks_per_throw_median,%.0f\n", medianOf(perThrow));
  std::fprintf(out, "knocks_per_throw_most,%.0f\n",
               perThrow.empty() ? 0.0 : *std::max_element(perThrow.begin(), perThrow.end()));
  for (const double q : {0.1, 0.25, 0.5, 0.75, 0.9})
    std::fprintf(out, "loudness_q%02.0f,%.3f\n", q * 100, quantile(q));
  for (const auto &[take, count] : takes)
    std::fprintf(out, "take_share_%s,%.3f\n", take.c_str(),
                 static_cast<double>(count) /
                     static_cast<double>(std::max<std::size_t>(1, knocks)));
  std::fclose(out);
}

// ------------------------------------------------------------ the samples

// (`all`: those a DS carries: a planet's own sound isn't)
void writeBanks(const std::filesystem::path &path, const std::vector<Bank> &banks) {
  std::FILE *out = openForWriting(path);
  std::fprintf(out, "version,sound,seconds,ds_bytes,adpcm_snr_db,adpcm_tail_snr_db\n");
  for (const Bank &bank : banks) {
    std::size_t carried = 0;
    for (const auto &[name, bytes] : bank.imaAdpcm) {
      if (bank.version == Version::Before || CosmicHex::Handheld::GameSoundSamples::find(name))
        carried += bytes.size();
      const std::vector<std::int16_t> &original = bank.pcm16.at(name);
      const CodingNoise noise = codingNoise(original, ScratchPadd::Audio::ImaAdpcm::fromDs(bytes));
      std::fprintf(out, "%s,%s,%.3f,%zu,%.1f,%.1f\n", std::string(keyOf(bank.version)).c_str(),
                   name.c_str(), static_cast<double>(original.size()) / kRate, bytes.size(),
                   noise.snrDb, noise.tailSnrDb);
    }
    std::fprintf(out, "%s,all,,%zu,,\n", std::string(keyOf(bank.version)).c_str(), carried);
  }
  std::fclose(out);
}

void writeMeasuresHeader(std::FILE *out, const char *first) {
  std::fprintf(out,
               "%s,version,platform,volume,pitch,lufs_m,lufs_i,peak_db,below500,to2k,to5k,"
               "above5k,above6k,centroid_hz,rise_ms,onset_step,dc,clipped\n",
               first);
}
void writeMeasures(std::FILE *out, const std::string &first, Version version, Platform platform,
                   float volume, float pitch, const Measures &m) {
  std::fprintf(
      out, "%s,%s,%s,%.3f,%.3f,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%.4f,%.0f,%.1f,%.3f,%.4f,%zu\n",
      first.c_str(), std::string(keyOf(version)).c_str(), std::string(nameOf(platform)).c_str(),
      volume, pitch, m.momentaryMaxLufs, m.integratedLufs, m.peakDb, m.bands.below500, m.bands.to2k,
      m.bands.to5k, m.bands.above5k, m.bands.above6k, m.bands.centroidHz, m.riseMs, m.onsetStep,
      m.dcOffset, m.clipped);
}

const Bank &bankOf(const std::vector<Bank> &banks, Version version) {
  return banks[static_cast<std::size_t>(version)];
}

// The plays' end: each sound's length at its pitch (the instrument's note
// 1.5 s)
double endOf(const std::vector<Play> &plays, const Bank &bank) {
  double end = 0;
  for (const Play &play : plays) {
    const auto found = bank.pcm16.find(play.sound);
    const double length =
        found != bank.pcm16.end() ? static_cast<double>(found->second.size()) / kRate : 1.5;
    end = std::max(end, play.at + length / play.settings.pitch);
  }
  return end;
}

// -------------------------------------------------------------- moments

// A moment as the game typically plays it: its median loudness and pitch
// in the games (in the middle), or its table's if a game never played it
Heard typicalOf(SoundMoment moment, const std::vector<GameHeard> &games) {
  std::vector<Heard> all;
  for (const GameHeard &game : games)
    for (const Heard &heard : game.heard)
      if (heard.moment == moment)
        all.push_back(heard);
  if (all.empty()) {
    const auto &cue = CosmicHex::Handheld::cueOf(moment);
    const bool figure = !cue.figure.notes.empty();
    return {
        .moment = moment,
        .sound = std::string(figure ? CosmicHex::Handheld::kInstrumentsNote : cue.sound),
        .settings = {.volume = (figure ? cue.figure.volume : cue.volume) *
                               CosmicHex::Handheld::volumeOf(CosmicHex::Handheld::kSoundsAtFirst),
                     .pitch = cue.pitch,
                     .priority = cue.priority}};
  }
  std::nth_element(
      all.begin(), all.begin() + static_cast<std::ptrdiff_t>(all.size() / 2), all.end(),
      [](const Heard &a, const Heard &b) { return a.settings.volume < b.settings.volume; });
  Heard typical = all[all.size() / 2];
  typical.at = 0.02;
  typical.settings.pan = 0;
  return typical;
}

// What a version plays on a platform of what a game's moments sent: a
// planet's notes only on a DS, and only the game's own
std::vector<Play> playsOn(Platform platform, Version version, std::span<const Heard> heard) {
  if (platform == Platform::Ds && version != Version::Before)
    return playsOf(version, heard);
  return playsOf(version, asMade(heard));
}

// A moment's sound alone, as a version plays it on a platform: your turn's
// figure both its notes, and a planet's all of its own
Score scoreOf(Platform platform, Version version, const Heard &typical, const Bank &bank) {
  std::vector<Heard> heard{typical};
  if (typical.moment == SoundMoment::YourTurn) {
    heard.clear();
    for (std::size_t i = 0; i < CosmicHex::Handheld::kYourTurnSteps.size(); ++i) {
      Heard step = typical;
      step.at = 0.02 + static_cast<double>(i) * CosmicHex::Handheld::kYourTurnBeat;
      step.settings.pitch =
          CosmicHex::Handheld::cueOf(SoundMoment::YourTurn).pitch *
          CosmicHex::Handheld::pitchOfSteps(CosmicHex::Handheld::kYourTurnSteps[i]);
      heard.push_back(step);
    }
  }
  if (const auto figure = CosmicHex::Handheld::cueOf(typical.moment).figure.notes;
      !figure.empty()) {
    heard.clear();
    for (const CosmicHex::Handheld::FigureNote &note : figure) {
      Heard step = typical;
      step.at = 0.02 + note.at;
      step.settings.pitch = CosmicHex::Handheld::pitchOfSteps(note.steps);
      heard.push_back(step);
    }
  }
  Score score;
  score.plays = playsOn(platform, version, heard);
  score.seconds = endOf(score.plays, bank) + 0.25;
  return score;
}

// Sounds one after another, a gap of silence after each
Stereo joined(const std::vector<Stereo> &parts, double gapSeconds) {
  Stereo out{.rate = parts.front().rate};
  const auto gap = 2 * static_cast<std::size_t>(gapSeconds * out.rate);
  for (const Stereo &part : parts) {
    out.samples.insert(out.samples.end(), part.samples.begin(), part.samples.end());
    out.samples.insert(out.samples.end(), gap, 0.0f);
  }
  return out;
}

bool isDice(SoundMoment moment) {
  return moment == SoundMoment::DiceThrow || moment == SoundMoment::DiceKnock ||
         moment == SoundMoment::DieSpin || moment == SoundMoment::DieSettle;
}

// Each moment (all but the fanfare: a tune, the same) before and after on
// each platform, measured; a strip of the two at the same gain (the
// platform's: the roll's result before at kMomentsLufs); the dice's moments
// measured with the other dice too. The platforms' gains, for the dice.
std::map<Platform, double> reviewMoments(const std::filesystem::path &outDir,
                                         const std::vector<Bank> &banks,
                                         const std::vector<GameHeard> &games) {
  std::FILE *csv = openForWriting((outDir / "moments.csv"));
  writeMeasuresHeader(csv, "moment");
  std::map<Platform, double> platformGain; // (dB)
  for (const Platform platform : kPlatforms) {
    const Bank &before = bankOf(banks, Version::Before);
    const Heard ping = typicalOf(SoundMoment::RollResult, games);
    platformGain[platform] =
        kMomentsLufs - momentaryMaxLufs(render(platform, before,
                                               scoreOf(platform, Version::Before, ping, before)));
  }
  for (std::size_t m = 0; m < CosmicHex::Handheld::kSoundMoments; ++m) {
    const auto moment = static_cast<SoundMoment>(m);
    if (moment == SoundMoment::Fanfare)
      continue;
    const Heard typical = typicalOf(moment, games);
    for (const Platform platform : kPlatforms) {
      std::vector<Stereo> strip;
      for (const Version version : kVersions) {
        if (!isDice(moment) && (version == Version::TableDice || version == Version::WoodenDice))
          continue;
        const Bank &bank = bankOf(banks, version);
        const Score score = scoreOf(platform, version, typical, bank);
        Stereo heard = render(platform, bank, score);
        writeMeasures(csv, fileNameOf(moment), version, platform,
                      score.plays.front().settings.volume, score.plays.front().settings.pitch,
                      measure(heard));
        if (version == Version::Before || version == Version::Game) {
          scale(heard, platformGain[platform]);
          strip.push_back(std::move(heard));
        }
      }
      writeWav(outDir / "ab-strips" / nameOf(platform) / (fileNameOf(moment) + ".wav"),
               joined(strip, 0.5));
    }
  }
  std::fclose(csv);
  return platformGain;
}

// ------------------------------------------------------------- the dice

// A moment as the game sends it at a loudness (0 to 1), its take for it
Heard asSent(SoundMoment moment, double at, float loudness, std::string sound) {
  using namespace CosmicHex::Handheld;
  const SoundCue &cue = cueOf(moment);
  return {.at = at,
          .moment = moment,
          .sound = std::move(sound),
          .settings = {.volume = cue.volume * loudness * volumeOf(kSoundsAtFirst),
                       .pitch = cue.pitch,
                       .priority = cue.priority}};
}

// The dice's sounds alone: a soft, a firm and a hard knock (as the physics'
// softest, middling and hardest hits), the dice shaken and thrown, the
// home die spun and settling
std::vector<Heard> diceAlone() {
  return {asSent(SoundMoment::DiceKnock, 0.05, 0.2f, "softClack"),
          asSent(SoundMoment::DiceKnock, 0.55, 0.5f, "clack"),
          asSent(SoundMoment::DiceKnock, 1.05, 0.9f, "hardClack"),
          asSent(SoundMoment::DiceThrow, 1.65, 1, "rattle"),
          asSent(SoundMoment::DieSpin, 2.35, 1, "rattle"),
          asSent(SoundMoment::DieSettle, 2.85, 1, "softClack")};
}

// A throw from a game: the throw, its knocks and its result, the throw
// with the median count of knocks among the game's
std::vector<Heard> aThrow(const GameHeard &game) {
  std::vector<std::vector<Heard>> throws;
  for (const Heard &heard : game.heard) {
    if (heard.moment == SoundMoment::DiceThrow)
      throws.push_back({heard});
    else if (!throws.empty() &&
             (heard.moment == SoundMoment::DiceKnock || heard.moment == SoundMoment::RollResult) &&
             heard.at - throws.back().front().at < 4)
      throws.back().push_back(heard);
  }
  if (throws.empty())
    return {};
  std::sort(throws.begin(), throws.end(),
            [](const auto &a, const auto &b) { return a.size() < b.size(); });
  std::vector<Heard> chosen = throws[throws.size() / 2];
  const double from = chosen.front().at - 0.1;
  for (Heard &heard : chosen)
    heard.at -= from;
  return chosen;
}

// The dice's sounds before and in each of the dice versions, alone and in
// a throw, on each platform: each version's at the gain that brings its
// throw to kDiceLufs (matched: what differs is how they sound, not how
// loud; the levels are moments.csv's); and each alone measured
void reviewDice(const std::filesystem::path &outDir, const std::vector<Bank> &banks,
                const GameHeard &game) {
  std::FILE *csv = openForWriting((outDir / "dice.csv"));
  writeMeasuresHeader(csv, "sound");
  const std::vector<Heard> alone = diceAlone(), thrown = aThrow(game);
  std::FILE *list = openForWriting((outDir / "dice-throw.txt"));
  for (const Heard &heard : thrown)
    std::fprintf(list, "%6.3f s  %-11s %-9s volume %.3f\n", heard.at,
                 std::string(CosmicHex::Handheld::nameOf(heard.moment)).c_str(),
                 heard.sound.c_str(), static_cast<double>(heard.settings.volume));
  std::fclose(list);
  constexpr Version kHeard[] = {Version::Before, Version::Game, Version::TableDice,
                                Version::WoodenDice};
  for (const Platform platform : kPlatforms) {
    const auto scoreFor = [&](Version version, const std::vector<Heard> &heard) {
      Score score{.plays = playsOf(version, heard)};
      score.seconds = endOf(score.plays, bankOf(banks, version)) + 0.4;
      return score;
    };
    for (const Version version : kHeard) {
      const Bank &bank = bankOf(banks, version);
      const double gain =
          kDiceLufs - integratedLufs(render(platform, bank, scoreFor(version, thrown)));
      for (std::size_t i = 0; i < alone.size(); ++i) {
        Heard first = alone[i];
        first.at = 0.02;
        const Score score = scoreFor(version, {first});
        writeMeasures(csv, std::to_string(i) + "-" + first.sound, version, platform,
                      score.plays.front().settings.volume, score.plays.front().settings.pitch,
                      measure(render(platform, bank, score)));
      }
      for (const auto &[what, heard] : {std::pair{"alone", &alone}, std::pair{"throw", &thrown}}) {
        Stereo sound = render(platform, bank, scoreFor(version, *heard));
        scale(sound, gain);
        writeWav(outDir / "dice" / nameOf(platform) /
                     (std::string(diceKeyOf(version)) + "-" + what + ".wav"),
                 sound);
      }
    }
  }
  std::fclose(csv);
}

// ------------------------------------------------------------ a montage

// A tune from `offset` seconds in, `length` seconds of it (round again if
// it loops), its settings (program, controllers) kept at its start
std::shared_ptr<const MidiSequence> tuneFrom(const PlayMidiSequence &play, double offset,
                                             double length) {
  using ScratchPadd::Audio::MidiEvent;
  const MidiSequence &tune = *play.sequence;
  const auto from = static_cast<std::int64_t>(offset * play.rate);
  const auto frames = static_cast<std::int64_t>(length * play.rate);
  auto out = std::make_shared<MidiSequence>();
  for (const auto &timed : tune.events)
    if (timed.event.kind() != MidiEvent::NoteOn && timed.event.kind() != MidiEvent::NoteOff &&
        static_cast<std::int64_t>(timed.frame) <= from)
      out->events.push_back({0, timed.event});
  for (std::int64_t round = 0; tune.frames > 0; ++round) {
    const std::int64_t start = round * tune.frames - from;
    if (start >= frames || (round > 0 && !play.settings.loop))
      break;
    for (const auto &timed : tune.events) {
      const std::int64_t at = start + timed.frame;
      if (at >= 0 && at < frames)
        out->events.push_back({static_cast<std::uint32_t>(at), timed.event});
    }
  }
  out->frames = static_cast<std::uint32_t>(frames);
  return out;
}

// The window of a game with the most kinds of moment in it: around one of
// your turns (its figure kMontageLead in), among the first twenty
double montageStart(const GameHeard &game) {
  double best = 0;
  std::size_t bestKinds = 0, turns = 0;
  for (const Heard &turn : game.heard) {
    if (turn.moment != SoundMoment::YourTurn || ++turns > 20)
      continue;
    const double from = turn.at - kMontageLead;
    std::vector<bool> kinds(CosmicHex::Handheld::kSoundMoments);
    for (const Heard &heard : game.heard)
      if (heard.at >= from && heard.at < from + kMontageSeconds)
        kinds[static_cast<std::size_t>(heard.moment)] = true;
    const auto count = static_cast<std::size_t>(std::count(kinds.begin(), kinds.end(), true));
    if (count > bestKinds) {
      bestKinds = count;
      best = from;
    }
  }
  return best;
}

Score montageOf(Platform platform, Version version, const GameHeard &game, double from) {
  Score score{.seconds = kMontageSeconds};
  for (Play &play : playsOn(platform, version, game.heard))
    if (play.at >= from && play.at < from + kMontageSeconds) {
      play.at -= from;
      score.plays.push_back(std::move(play));
    }
  const TuneChange *playing = nullptr;
  for (const TuneChange &change : game.tunes) {
    if (change.at <= from)
      playing = &change;
    else if (change.at < from + kMontageSeconds)
      score.tunes.push_back({.at = change.at - from, .play = change.play});
  }
  if (playing && playing->play) {
    PlayMidiSequence play = *playing->play;
    play.sequence = tuneFrom(play, from - playing->at, kMontageSeconds);
    play.settings.loop = false;
    score.tunes.insert(score.tunes.begin(), {.at = 0, .play = play});
  }
  return score;
}

// A turn before and after, on each platform, both at one gain (the turn
// before at kMontageLufs): the levels as they are
void reviewMontage(const std::filesystem::path &outDir, const std::vector<Bank> &banks,
                   const GameHeard &game) {
  const double from = montageStart(game);
  std::FILE *list = openForWriting((outDir / "montage-moments.txt"));
  for (const Heard &heard : game.heard)
    if (heard.at >= from && heard.at < from + kMontageSeconds)
      std::fprintf(list, "%6.2f s  %-12s %-10s %s\n", heard.at - from,
                   std::string(CosmicHex::Handheld::nameOf(heard.moment)).c_str(),
                   heard.sound.c_str(), heard.bot ? "a bot's turn" : "yours");
  std::fclose(list);
  std::FILE *csv = openForWriting((outDir / "montage.csv"));
  std::fprintf(csv, "# a turn from %.1f s to %.1f s of the game\n", from, from + kMontageSeconds);
  writeMeasuresHeader(csv, "window");
  for (const Platform platform : kPlatforms) {
    std::vector<Stereo> heard;
    for (const Version version : {Version::Before, Version::Game}) {
      heard.push_back(
          render(platform, bankOf(banks, version), montageOf(platform, version, game, from)));
      writeMeasures(csv, "turn", version, platform, 1, 1, measure(heard.back()));
    }
    const double gain = kMontageLufs - integratedLufs(heard.front());
    for (std::size_t i = 0; i < heard.size(); ++i) {
      scale(heard[i], gain);
      writeWav(outDir / "montage" /
                   (std::string(nameOf(platform)) + "-" + (i == 0 ? "before" : "after") + ".wav"),
               heard[i]);
    }
  }
  std::fclose(csv);
}

} // namespace

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s OUT_DIR [GAMES]\n", argv[0]);
    return 1;
  }
  // (the game's own sounds, whatever's in the sounds folder)
  CosmicHex::Handheld::GameSoundSamples::use(CosmicHex::Handheld::GameSoundSamples::Packs::kMade);
  const std::filesystem::path outDir = argv[1];
  const auto gameCount = argc > 2 ? std::strtol(argv[2], nullptr, 10) : 3L;
  std::filesystem::create_directories(outDir);

  std::vector<GameHeard> games;
  for (long seed = 1; seed <= gameCount; ++seed)
    games.push_back(playGame(static_cast<std::uint64_t>(seed)));
  writeRepetition(outDir / "repetition.csv", games);
  writeKnocks(outDir / "knocks.csv", games);

  std::vector<Bank> banks;
  for (const Version version : kVersions)
    banks.push_back(makeBank(version));
  writeBanks(outDir / "banks.csv", banks);

  reviewMoments(outDir, banks, games);
  reviewDice(outDir, banks, games.front());
  reviewMontage(outDir, banks, games.front());
  std::fprintf(stderr, "written to %s\n", outDir.string().c_str());
  return 0;
}
