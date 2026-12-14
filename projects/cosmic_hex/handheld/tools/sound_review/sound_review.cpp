// sound_review - Cosmic Hex's sounds reviewed: each moment's sound heard
// as each platform plays it (PlatformRenders: the DS's hardware, the 3DS's
// and a Mac's mixer, and a Mac's with each sound made as it loads) and measured (SoundAnalysis: its
// loudness, where its energy lies, how hard it starts, its coding noise),
// for the game's sounds as they are and each candidate direction
// (Directions, CandidateSounds); how often each repeats in scripted games;
// and a typical turn of a game heard in each direction, on each platform.
// Nothing here is the game's: it plays its own sounds, as they are.
//
//   bazel run //projects/cosmic_hex/handheld:sound_review -- OUT_DIR [GAMES]
//
// Writes into OUT_DIR:
//   repetition.csv   each moment: how often a game plays it, and in bursts
//   banks.csv        each direction's nine sounds: their bytes on the DS,
//                    and IMA-ADPCM's noise in each
//   moments.csv      each moment, direction and platform: the measures
//   instrument.csv   the music's note low and high, on each platform
//   montage.csv      a turn of a game, each direction and platform
//   ab/PLATFORM/NN-MOMENT-DIRECTION.wav, ab-strips/PLATFORM/NN-MOMENT.wav
//                    each moment's sound in each direction, matched in
//                    loudness to the current one (the strip: current, A, B)
//   instrument/PLATFORM-KEY.wav, montage/PLATFORM-DIRECTION.wav
#include "Directions.hpp"
#include "PlatformRenders.hpp"
#include "SearchedAdpcm.hpp"
#include "SoundAnalysis.hpp"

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
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace CosmicHex::SoundReview;
using CosmicHex::Handheld::SoundMoment;
using ScratchPadd::Audio::MidiEvent;
using ScratchPadd::Audio::MidiSequence;
using ScratchPadd::Audio::PlayMidiSequence;

constexpr Direction kComparedOneByOne[] = {Direction::Current, Direction::Gentle, Direction::Warm};

// The listening level the files are brought to: the current roll result's
// loudest 400 ms (the moments), a turn's whole loudness (the montages)
constexpr double kMomentsLufs = -18, kMontageLufs = -20, kMostPeakDb = -1;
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
  std::FILE *file = std::fopen(path.c_str(), "w");
  if (!file) {
    std::fprintf(stderr, "can't write %s\n", path.c_str());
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

// -------------------------------------------------------------- the games

// A scripted game's moments as it played them, and its music's changes
struct GameHeard {
  std::vector<Heard> heard;
  std::vector<TuneChange> tunes;
  double seconds = 0;
};

GameHeard playGame(std::uint64_t seed) {
  CosmicHex::Handheld::ScriptedGame game({.seed = seed});
  GameHeard out;
  // (each play as sent, beside the log: the log has the moment, the send
  // its pan and the rest; a bot's turn as the shows show it)
  std::vector<Heard> sent;
  game.listen(
      [&](const ScratchPadd::Audio::PlaySound &play) {
        const auto &latest = game.shows().latest();
        sent.push_back({.at = game.seconds(),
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
  out.seconds = game.seconds();
  std::fprintf(stderr, "game %llu: %.0f s, %zu sounds\n", static_cast<unsigned long long>(seed),
               out.seconds, out.heard.size());
  return out;
}

void writeRepetition(const std::filesystem::path &path, const std::vector<GameHeard> &games) {
  std::FILE *out = openForWriting(path);
  std::fprintf(out, "moment,per_game,per_minute,share_of_all,median_gap_s,within_1s_of_last,"
                    "median_volume,bots_share\n");
  double minutes = 0;
  std::size_t all = 0;
  for (const GameHeard &game : games) {
    minutes += game.seconds / 60;
    all += game.heard.size();
  }
  for (std::size_t m = 0; m < CosmicHex::Handheld::kSoundMoments; ++m) {
    const auto moment = static_cast<SoundMoment>(m);
    std::vector<double> gaps;
    std::vector<float> volumes;
    std::size_t count = 0, close = 0, bots = 0;
    for (const GameHeard &game : games) {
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
    const auto median = [](auto values) {
      if (values.empty())
        return 0.0;
      std::nth_element(values.begin(),
                       values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2),
                       values.end());
      return static_cast<double>(values[values.size() / 2]);
    };
    std::fprintf(
        out, "%s,%.1f,%.2f,%.3f,%.2f,%.3f,%.3f,%.2f\n",
        std::string(CosmicHex::Handheld::nameOf(moment)).c_str(),
        static_cast<double>(count) / static_cast<double>(games.size()),
        static_cast<double>(count) / minutes,
        static_cast<double>(count) / static_cast<double>(std::max<std::size_t>(1, all)),
        median(gaps), count ? static_cast<double>(close) / static_cast<double>(count) : 0.0,
        median(volumes), count ? static_cast<double>(bots) / static_cast<double>(count) : 0.0);
  }
  std::fprintf(out, "all,%.1f,%.2f,1,,,,\n",
               static_cast<double>(all) / static_cast<double>(games.size()),
               static_cast<double>(all) / minutes);
  std::fclose(out);
}

// ------------------------------------------------------------ the samples

void writeBanks(const std::filesystem::path &path, const std::vector<Bank> &banks) {
  std::FILE *out = openForWriting(path);
  std::fprintf(out, "direction,coding,sound,seconds,ds_bytes,adpcm_snr_db,adpcm_tail_snr_db,"
                    "pcm8_snr_db,pcm8_tail_snr_db\n");
  for (const Bank &bank : banks) {
    const char *coding = bank.coding == Coding::Searched ? "searched" : "as-built";
    for (const auto &[name, bytes] : bank.imaAdpcm) {
      const std::vector<std::int16_t> &original = bank.pcm16.at(name);
      const CodingNoise noise = codingNoise(original, ScratchPadd::Audio::ImaAdpcm::fromDs(bytes));
      // (the same samples as 8-bit, as the DS's Pcm8 plays them: twice
      // IMA-ADPCM's bytes)
      std::vector<std::int16_t> eightBit(original.size());
      std::transform(original.begin(), original.end(), eightBit.begin(), [](std::int16_t value) {
        return static_cast<std::int16_t>(std::clamp(std::lround(value / 256.0), -128L, 127L) * 256);
      });
      const CodingNoise pcm8 = codingNoise(original, eightBit);
      std::fprintf(out, "%s,%s,%s,%.3f,%zu,%.1f,%.1f,%.1f,%.1f\n",
                   std::string(keyOf(bank.direction)).c_str(), coding, name.c_str(),
                   static_cast<double>(original.size()) / kRate, bytes.size(), noise.snrDb,
                   noise.tailSnrDb, pcm8.snrDb, pcm8.tailSnrDb);
    }
    std::fprintf(out, "%s,%s,all,,%zu,,,,\n", std::string(keyOf(bank.direction)).c_str(), coding,
                 bank.bytes());
  }
  // (the instrument's note, the music's: coded as built, at its own rate)
  std::vector<std::int16_t> note;
  for (const float sample :
       ScratchPadd::Audio::MadeSounds::note(ScratchPadd::Audio::MadeSoundsImaAdpcm::kRate))
    note.push_back(static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0f, 1.0f) * 32767)));
  const auto noteBytes = ScratchPadd::Audio::MadeSoundsImaAdpcm::note();
  const CodingNoise noteNoise = codingNoise(note, ScratchPadd::Audio::ImaAdpcm::fromDs(noteBytes));
  const CodingNoise searched =
      codingNoise(note, ScratchPadd::Audio::ImaAdpcm::fromDs(SearchedAdpcm::forDs(note, 8)));
  std::fprintf(out, "instrument,as-built,note,%.3f,%zu,%.1f,%.1f,,\n",
               static_cast<double>(note.size()) / ScratchPadd::Audio::MadeSoundsImaAdpcm::kRate,
               noteBytes.size(), noteNoise.snrDb, noteNoise.tailSnrDb);
  std::fprintf(out, "instrument,searched,note,,,%.1f,%.1f,,\n", searched.snrDb, searched.tailSnrDb);
  std::fclose(out);
}

void writeMeasuresHeader(std::FILE *out, const char *first) {
  std::fprintf(out,
               "%s,direction,platform,volume,pitch,lufs_m,lufs_i,peak_db,below500,to2k,to5k,"
               "above5k,above6k,centroid_hz,rise_ms,onset_step,dc,clipped\n",
               first);
}
void writeMeasures(std::FILE *out, const std::string &first, Direction direction, Platform platform,
                   float volume, float pitch, const Measures &m) {
  std::fprintf(
      out, "%s,%s,%s,%.3f,%.3f,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%.4f,%.0f,%.1f,%.3f,%.4f,%zu\n",
      first.c_str(), std::string(keyOf(direction)).c_str(), std::string(nameOf(platform)).c_str(),
      volume, pitch, m.momentaryMaxLufs, m.integratedLufs, m.peakDb, m.bands.below500, m.bands.to2k,
      m.bands.to5k, m.bands.above5k, m.bands.above6k, m.bands.centroidHz, m.riseMs, m.onsetStep,
      m.dcOffset, m.clipped);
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
    return {.moment = moment,
            .settings = {.volume = cue.volume * CosmicHex::Handheld::volumeOf(
                                                    CosmicHex::Handheld::kSoundsAtFirst),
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

// A moment's sound alone, as a direction plays it: your turn's figure both
// its notes; the fanfare its tune
Score scoreOf(Direction direction, const Heard &typical, const Bank &bank) {
  Score score;
  if (typical.moment == SoundMoment::Fanfare) {
    using namespace CosmicHex::Handheld;
    score.tunes.push_back(
        {.at = 0.02,
         .play = PlayMidiSequence{
             .name = "fanfare",
             .sequence = sequenceOf(Tune::Fanfare),
             .rate = kTuneTicksPerSecond,
             .settings = {.volume = volumeOf(kSoundsAtFirst) * volumeOf(Tune::Fanfare)}}});
    score.seconds = secondsOf(Tune::Fanfare) + 1.6;
    return score;
  }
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
  score.plays = playsOf(direction, heard);
  double end = 0;
  for (const Play &play : score.plays) {
    const auto found = bank.pcm16.find(play.sound);
    const double length = found != bank.pcm16.end()
                              ? static_cast<double>(found->second.size()) / kRate
                              : 1.5; // (the instrument's note)
    end = std::max(end, play.at + length / play.settings.pitch);
  }
  score.seconds = end + 0.25;
  return score;
}

// Silence of `seconds` at a rate, and sounds one after another
Stereo joined(const std::vector<Stereo> &parts, double gapSeconds) {
  Stereo out{.rate = parts.front().rate};
  const auto gap = 2 * static_cast<std::size_t>(gapSeconds * out.rate);
  for (const Stereo &part : parts) {
    out.samples.insert(out.samples.end(), part.samples.begin(), part.samples.end());
    out.samples.insert(out.samples.end(), gap, 0.0f);
  }
  return out;
}

void reviewMoments(const std::filesystem::path &outDir, const std::vector<Bank> &banks,
                   const std::vector<GameHeard> &games) {
  std::FILE *csv = openForWriting((outDir / "moments.csv"));
  writeMeasuresHeader(csv, "moment");
  std::map<Platform, double> platformGain; // (dB: the current roll result to kMomentsLufs)
  for (const Platform platform : kPlatforms) {
    const Heard ping = typicalOf(SoundMoment::RollResult, games);
    const Stereo heard = render(platform, banks[0], scoreOf(Direction::Current, ping, banks[0]));
    platformGain[platform] = kMomentsLufs - momentaryMaxLufs(heard);
  }
  for (std::size_t m = 0; m < CosmicHex::Handheld::kSoundMoments; ++m) {
    const auto moment = static_cast<SoundMoment>(m);
    const Heard typical = typicalOf(moment, games);
    for (const Platform platform : kPlatforms) {
      std::vector<Stereo> strip;
      double currentLufs = 0;
      for (const Direction direction : kComparedOneByOne) {
        if (moment == SoundMoment::Fanfare && direction != Direction::Current)
          continue; // (the tune on the instrument: the same in each)
        const Bank &bank = banks[static_cast<std::size_t>(direction)];
        const Score score = scoreOf(direction, typical, bank);
        Stereo heard = render(platform, bank, score);
        const Measures measures = measure(heard);
        const Play *first = score.plays.empty() ? nullptr : &score.plays.front();
        writeMeasures(csv, fileNameOf(moment), direction, platform,
                      first ? first->settings.volume : 1, first ? first->settings.pitch : 1,
                      measures);
        // (matched to the current one, all at the platform's listening level)
        if (direction == Direction::Current)
          currentLufs = measures.momentaryMaxLufs;
        scale(heard, platformGain[platform] + currentLufs - measures.momentaryMaxLufs);
        writeWav(outDir / "ab" / nameOf(platform) /
                     (fileNameOf(moment) + "-" + std::string(keyOf(direction)) + ".wav"),
                 heard);
        strip.push_back(std::move(heard));
      }
      if (strip.size() > 1)
        writeWav(outDir / "ab-strips" / nameOf(platform) / (fileNameOf(moment) + ".wav"),
                 joined(strip, 0.5));
    }
  }
  std::fclose(csv);
}

// The music's note alone, low (a bass note) and high (the melody's
// highest), on each platform: the DS plays its one sample at each note's
// pitch
void reviewInstrument(const std::filesystem::path &outDir, const Bank &bank) {
  std::FILE *csv = openForWriting((outDir / "instrument.csv"));
  writeMeasuresHeader(csv, "key");
  for (const int key : {41, 50, 72, 82}) {
    auto sequence = std::make_shared<MidiSequence>();
    sequence->events = {{0, MidiEvent::programChange(0, 11)},
                        {0, MidiEvent::noteOn(0, key, 70)},
                        {1500, MidiEvent::noteOff(0, key)}};
    sequence->frames = 1600;
    Score score{.tunes = {{.at = 0.02,
                           .play = PlayMidiSequence{.name = "note",
                                                    .sequence = sequence,
                                                    .rate = 1000,
                                                    .settings = {.volume = 0.5f}}}},
                .seconds = 1.8};
    for (const Platform platform : kPlatforms) {
      Stereo heard = render(platform, bank, score);
      const Measures measures = measure(heard);
      writeMeasures(csv, std::to_string(key), Direction::Current, platform, 0.5f, 1, measures);
      scale(heard, -20 - measures.momentaryMaxLufs);
      writeWav(outDir / "instrument" /
                   (std::string(nameOf(platform)) + "-key" + std::to_string(key) + ".wav"),
               heard);
    }
  }
  std::fclose(csv);
}

// ------------------------------------------------------------ a montage

// A tune from `offset` seconds in, `length` seconds of it (round again if
// it loops), its settings (program, controllers) kept at its start
std::shared_ptr<const MidiSequence> tuneFrom(const PlayMidiSequence &play, double offset,
                                             double length) {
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

Score montageOf(Direction direction, const GameHeard &game, double from) {
  Score score{.seconds = kMontageSeconds};
  for (Play &play : playsOf(direction, game.heard))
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

void reviewMontage(const std::filesystem::path &outDir, const std::vector<Bank> &banks,
                   const GameHeard &game) {
  const double from = montageStart(game);
  // (what the turn holds: each moment, when, and whose turn)
  std::FILE *list = openForWriting((outDir / "montage-moments.txt"));
  for (const Heard &heard : game.heard)
    if (heard.at >= from && heard.at < from + kMontageSeconds)
      std::fprintf(list, "%6.2f s  %-12s %s\n", heard.at - from,
                   std::string(CosmicHex::Handheld::nameOf(heard.moment)).c_str(),
                   heard.bot ? "a bot's turn" : "yours");
  for (const Direction direction : kDirections)
    std::fprintf(list, "%s: %zu plays in the turn\n", std::string(keyOf(direction)).c_str(),
                 montageOf(direction, game, from).plays.size());
  std::fclose(list);
  std::FILE *csv = openForWriting((outDir / "montage.csv"));
  std::fprintf(csv, "# a turn from %.1f s to %.1f s of the game\n", from, from + kMontageSeconds);
  writeMeasuresHeader(csv, "plays_in_game");
  for (const Platform platform : kPlatforms) {
    std::vector<Stereo> heard;
    std::vector<Measures> measures;
    for (const Direction direction : kDirections) {
      const Bank &bank = banks[static_cast<std::size_t>(direction)];
      heard.push_back(render(platform, bank, montageOf(direction, game, from)));
      measures.push_back(measure(heard.back()));
      writeMeasures(csv, std::to_string(playsOf(direction, game.heard).size()), direction, platform,
                    1, 1, measures.back());
    }
    // (each matched to the current one's whole loudness, at the listening
    // level, unless that would take its peak past kMostPeakDb)
    const double level = kMontageLufs - measures.front().integratedLufs;
    for (std::size_t d = 0; d < heard.size(); ++d) {
      const double gain =
          std::min(level + measures.front().integratedLufs - measures[d].integratedLufs,
                   kMostPeakDb - measures[d].peakDb);
      scale(heard[d], gain);
      writeWav(
          outDir / "montage" /
              (std::string(nameOf(platform)) + "-" + std::string(keyOf(kDirections[d])) + ".wav"),
          heard[d]);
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
  const std::filesystem::path outDir = argv[1];
  const auto gameCount = argc > 2 ? std::strtol(argv[2], nullptr, 10) : 3L;
  std::filesystem::create_directories(outDir);

  std::vector<GameHeard> games;
  for (long seed = 1; seed <= gameCount; ++seed)
    games.push_back(playGame(static_cast<std::uint64_t>(seed)));
  writeRepetition(outDir / "repetition.csv", games);

  std::vector<Bank> banks;
  for (const Direction direction : kDirections)
    banks.push_back(makeBank(direction));
  std::vector<Bank> coded = banks;
  for (const Direction direction : kDirections)
    coded.push_back(makeBank(direction, Coding::Searched));
  writeBanks(outDir / "banks.csv", coded);

  reviewMoments(outDir, banks, games);
  reviewInstrument(outDir, banks[0]);
  reviewMontage(outDir, banks, games.front());
  std::fprintf(stderr, "written to %s\n", outDir.c_str());
  return 0;
}
