// hear - how a sound or a tune will be heard in Cosmic Hex on each platform,
// before the game's built: a person's file made into what the build would
// make of it (PackSounds), played as the game plays its moment (GameSounds)
// through each platform's own code (sound_review's PlatformRenders), and
// written as a WAV file for each; with its length, its loudness beside the
// game's own sound's, what it takes, and what's left.
//
//   bazel run //projects/cosmic_hex/sounds:hear -- FILE [NAME]
//   bazel run //projects/cosmic_hex/sounds:hear
//
// FILE from anywhere, for the moment or the tune it's named after, or for
// NAME ("dice-throw", or "dice-throw.ds" for the DS's own); with no FILE,
// every one in the sounds folder. The WAV files go to .audio-samples in the
// repository, which git leaves out.
#include "../sound_review/PlatformRenders.hpp"
#include "../sound_review/SoundAnalysis.hpp"
#include "PackSounds.hpp"

#include <ScratchPadd/Audio/WavReader.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace CosmicHex;
using Handheld::GameSounds;
using Handheld::SoundMoment;
using Handheld::Tune;
using ScratchPadd::Audio::SoundFiles::FolderFile;
using SoundsFolder::Packed;
using SoundsFolder::Platform;
namespace Samples = Handheld::GameSoundSamples;

// (no more of a long tune than this)
constexpr double kMostHeard = 60;

std::filesystem::path fromEnvironment(const char *name) {
  const char *value = std::getenv(name);
  return value ? value : ".";
}

// What the game's told of its sounds: a platform's, packed, as the game sees
// a pack compiled in
class InUse {
public:
  explicit InUse(const Packed &packed) {
    for (const SoundsFolder::PackedSound &sound : packed.sounds)
      sounds_.push_back(
          {.name = sound.name,
           .bytes = sound.bytes,
           .rate = sound.rate,
           .instruments = sound.instruments,
           .coding = sound.coding,
           .moment = sound.moment ? static_cast<std::int8_t>(*sound.moment) : std::int8_t{-1}});
    for (const SoundsFolder::PackedTune &tune : packed.tunes)
      tunes_.push_back({.tune = tune.tune, .events = tune.events, .length = tune.length});
    pack_ = {.sounds = sounds_, .tunes = tunes_};
    Samples::use(pack_);
  }
  InUse(const InUse &) = delete;
  InUse &operator=(const InUse &) = delete;

private:
  std::vector<Samples::Rendered> sounds_;
  std::vector<Samples::TuneFile> tunes_;
  Samples::Pack pack_;
};

// How the game asks for a moment: once, or as its show does (your turn's two
// notes, a point's climb, a badge's pair; the dice's knocks from soft to hard;
// a planet's figure, where it's a few notes)
struct Ask {
  double at = 0;
  Handheld::SoundAsked asked;
};
std::vector<Ask> asksFor(SoundMoment moment) {
  using Handheld::pitchOfSteps;
  std::vector<Ask> asks;
  switch (moment) {
  case SoundMoment::YourTurn:
    for (const int steps : Handheld::kYourTurnSteps)
      asks.push_back({static_cast<double>(asks.size()) * Handheld::kYourTurnBeat,
                      {.pitch = pitchOfSteps(steps)}});
    return asks;
  case SoundMoment::Badge:
    for (const int steps : Handheld::kBadgeSteps)
      asks.push_back({static_cast<double>(asks.size()) * Handheld::kBadgeBeat,
                      {.pitch = pitchOfSteps(steps)}});
    return asks;
  case SoundMoment::Point:
    for (const int points : {1, 4, 8})
      asks.push_back({static_cast<double>(asks.size()) * 0.5,
                      {.pitch = pitchOfSteps(Handheld::pointSteps(points))}});
    return asks;
  case SoundMoment::DiceKnock:
    for (const float loudness : {0.2f, 0.5f, 1.0f})
      asks.push_back({static_cast<double>(asks.size()) * 0.4, {.loudness = loudness}});
    return asks;
  default:
    for (const Handheld::FigureNote &note : Handheld::figureOf(moment))
      asks.push_back({note.at, {.pitch = pitchOfSteps(note.steps)}});
    return asks.empty() ? std::vector<Ask>{{}} : asks;
  }
}

// One of them as the game plays it with `packed` there, through the
// platform's own code
SoundReview::Stereo heardAs(const Packed &packed, std::optional<SoundMoment> moment,
                            std::optional<Tune> tune) {
  const InUse inUse(packed);
  SoundReview::Score score;
  double now = 0;
  GameSounds sounds;
  sounds.setSettings(
      {.sounds = {Handheld::SoundLevel::kLoudest}, .music = {Handheld::SoundLevel::kLoudest}});
  sounds.setSend([&](const ScratchPadd::Audio::PlaySound &play) {
    score.plays.push_back({.at = now, .sound = play.name, .settings = play.settings});
  });
  sounds.setSendTune([&](const auto &play) { score.tunes.push_back({.at = now, .play = play}); });
  if (moment) {
    for (const Ask &ask : asksFor(*moment)) {
      now = ask.at;
      if (!sounds.play(*moment, now, ask.asked))
        continue; // (at its limit)
      const SoundReview::Play &play = score.plays.back();
      const Samples::Rendered *sound = Samples::find(play.sound);
      const double seconds = (sound ? Samples::seconds(*sound) : 0) / play.settings.pitch;
      score.seconds = std::max(score.seconds, now + seconds + 0.1);
    }
  } else if (tune) {
    if (*tune == Tune::Fanfare)
      sounds.play(SoundMoment::Fanfare, 0);
    else
      sounds.playMusic(tune);
    score.seconds = std::min(kMostHeard, Handheld::secondsOf(*tune) + SoundsFolder::kDsNoteSeconds);
  }
  constexpr std::array kAs{SoundReview::Platform::Ds, SoundReview::Platform::ThreeDs,
                           SoundReview::Platform::Mac};
  SoundReview::Bank bank;
  for (const SoundsFolder::PackedSound &sound : packed.sounds) {
    if (sound.moment)
      bank.files.push_back({.name = sound.name,
                            .bytes = sound.bytes,
                            .rate = sound.rate,
                            .imaAdpcm = sound.coding == Samples::Coding::ImaAdpcm});
    else if (!sound.instruments)
      bank.imaAdpcm.emplace(sound.name, sound.bytes);
  }
  return SoundReview::render(kAs[static_cast<std::size_t>(packed.platform)], bank, score);
}

bool writeWav(const std::filesystem::path &path, const SoundReview::Stereo &sound) {
  std::vector<std::int16_t> samples;
  samples.reserve(sound.samples.size());
  for (const float value : sound.samples)
    samples.push_back(
        static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767)));
  const auto wav = ScratchPadd::Audio::Wav::write16(samples, sound.rate, 2);
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char *>(wav.data()), static_cast<std::streamsize>(wav.size()));
  return static_cast<bool>(out);
}

// Every file the build would take from the folder (its BUILD says which)
std::vector<FolderFile> filesIn(const std::filesystem::path &folder) {
  std::vector<FolderFile> files;
  for (const auto &entry : std::filesystem::directory_iterator(folder)) {
    const std::string name = entry.path().filename().string();
    if (entry.is_regular_file() && !name.starts_with('.') && name != "BUILD" && name != "README.md")
      files.emplace_back(entry.path());
  }
  std::ranges::sort(files, {}, &FolderFile::name);
  return files;
}

} // namespace

int main(int argc, char **argv) {
  const std::filesystem::path repository = fromEnvironment("BUILD_WORKSPACE_DIRECTORY");
  const std::filesystem::path folder = repository / "projects" / "cosmic_hex" / "sounds";
  const std::filesystem::path out = repository / ".audio-samples" / "cosmic_hex";
  std::vector<FolderFile> files = filesIn(folder);
  std::string tried; // (the name of the one being tried, and where it is)
  std::filesystem::path path;
  if (argc > 1) {
    path = fromEnvironment("BUILD_WORKING_DIRECTORY") / argv[1];
    if (!std::filesystem::is_regular_file(path)) {
      std::fprintf(stderr, "there's no file %s\n", path.string().c_str());
      return EXIT_FAILURE;
    }
    FolderFile file(path);
    if (argc > 2)
      file.name = argv[2] + path.extension().string();
    ScratchPadd::Audio::SoundFiles::putAmong(files, file);
    tried = file.name.substr(0, file.name.find('.'));
  } else if (files.empty()) {
    std::printf("There are no sounds in %s: the game plays its own. Its README says how to add "
                "one.\n",
                folder.string().c_str());
    return EXIT_SUCCESS;
  }

  std::filesystem::create_directories(out);
  std::set<std::string> said;
  std::vector<std::string> written;
  bool wrong = false;
  for (const Platform platform : SoundsFolder::kPlatforms) {
    std::vector<std::string> problems, none;
    const Packed packed = SoundsFolder::pack(platform, files, problems);
    const Packed made = SoundsFolder::pack(platform, {}, none);
    for (const std::string &problem : problems) {
      wrong = true;
      if (said.insert(problem).second)
        std::printf("%s\n\n", problem.c_str());
    }
    std::printf("%s\n", std::string(nameOf(platform)).c_str());
    // (the folder may have this platform's own, or the only one for it)
    const auto played = ScratchPadd::Audio::SoundFiles::filesFor(SoundsFolder::folderNames(),
                                                                 nameOf(platform), files, none);
    for (const auto *kind : {&played.sounds, &played.tunes})
      if (const auto one = kind->find(tried); one != kind->end() && one->second != path)
        std::printf("  plays the folder's own %s, not the file you're trying\n",
                    one->second.filename().string().c_str());
    const auto hear = [&](const std::string &name, std::optional<SoundMoment> moment,
                          std::optional<Tune> tune, const std::string &takes) {
      const SoundReview::Stereo heard = heardAs(packed, moment, tune);
      const double loud = SoundReview::momentaryMaxLufs(heard);
      const double beside = loud - SoundReview::momentaryMaxLufs(heardAs(made, moment, tune));
      const auto path = out / (name + "-" + std::string(nameOf(platform)) + ".wav");
      std::printf("  %-12s %s, %.1f LUFS: %.1f dB %s than the game's own\n", name.c_str(),
                  takes.c_str(), loud, std::abs(beside), beside < 0 ? "softer" : "louder");
      if (writeWav(path, heard))
        written.push_back(path.string());
      else
        std::printf("  can't write %s\n", path.string().c_str());
    };
    for (const SoundsFolder::PackedSound &sound : packed.sounds) {
      const std::string name = sound.moment ? SoundsFolder::fileNameOf(*sound.moment) : "";
      if (name.empty() || (!tried.empty() && name != tried))
        continue;
      char takes[80];
      std::snprintf(takes, sizeof takes, "%.2f s at %u a second, %zu bytes", sound.seconds,
                    static_cast<unsigned>(sound.rate), sound.takes);
      hear(name, sound.moment, std::nullopt, takes);
    }
    for (const SoundsFolder::PackedTune &tune : packed.tunes) {
      const std::string name = SoundsFolder::fileNameOf(tune.tune);
      if (!tried.empty() && name != tried)
        continue;
      char takes[80];
      std::snprintf(takes, sizeof takes, "%.1f s, %zu %s", tune.length / 1000.0, tune.events.size(),
                    platform == Platform::Ds ? "notes" : "events");
      hear(name, std::nullopt, tune.tune, takes);
    }
    if (packed.takes <= packed.share)
      std::printf("  %zu of its %zu bytes for sounds are left\n", packed.share - packed.takes,
                  packed.share);
    std::printf("\n");
  }
  std::printf("As the game plays them with Sounds and Music at 5. To listen, on a Mac:\n");
  for (const std::string &path : written)
    std::printf("  afplay '%s'\n", path.c_str());
  return wrong ? EXIT_FAILURE : EXIT_SUCCESS;
}
