#include "PackSounds.hpp"

#include <CosmicHex/Handheld/SoundBudget.hpp>
#include <ScratchPadd/Audio/ImaAdpcm.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>
#include <ScratchPadd/Audio/SoundFiles/CppSource.hpp>
#include <ScratchPadd/Audio/SoundFiles/Recording.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <numeric>
#include <utility>

namespace CosmicHex::SoundsFolder {

namespace {

namespace Audio = ScratchPadd::Audio;
namespace SoundFiles = ScratchPadd::Audio::SoundFiles;
namespace SoundBudget = Handheld::SoundBudget;
using Handheld::SoundMoment;
using Handheld::GameSoundSamples::Coding;

constexpr std::string_view kNote = "note"; // (the instrument's: its bytes the music's)

SoundMoment momentAt(std::size_t i) { return static_cast<SoundMoment>(i); }

// A platform's rate for its sounds, and its name and share in words
struct Kind {
  std::string_view name, words;
  std::uint32_t rate;
  std::size_t share;
};
constexpr std::array<Kind, 3> kKinds{{
    {"ds", "the DS", SoundBudget::kDsRate, SoundBudget::kDsBytes},
    {"3ds", "the 3DS", SoundBudget::kThreeDsRate, SoundBudget::kThreeDsBytes},
    {"desktop", "a desktop", SoundBudget::kDesktopRate, SoundBudget::kDesktopBytes},
}};
const Kind &kindOf(Platform platform) { return kKinds[static_cast<std::size_t>(platform)]; }

// 24576 as "24,576"
std::string withCommas(std::size_t number) {
  std::string digits = std::to_string(number);
  for (std::size_t at = digits.size(); at > 3; at -= 3)
    digits.insert(at - 3, ",");
  return digits;
}
std::string printed(const char *format, double value) {
  char text[48];
  std::snprintf(text, sizeof text, format, value);
  return text;
}

std::vector<std::uint8_t> bytesOfFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

std::vector<std::int16_t> sixteenBit(std::span<const float> samples) {
  std::vector<std::int16_t> out;
  out.reserve(samples.size());
  for (const float sample : samples)
    out.push_back(static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0f, 1.0f) * 32767)));
  return out;
}

// What a sound of `frames` takes as the mixer holds it
std::size_t mixedBytes(std::size_t frames) {
  return frames * SoundBudget::kMixedFrameBytes + SoundBudget::kMixerKeepsForASound;
}

// A made sound: the DS's own bytes everywhere (elsewhere it's made as it
// loads, and these say how long it is)
PackedSound madeSound(Platform platform, std::string_view name) {
  PackedSound sound{.name = std::string(name)};
  if (name == kNote) {
    const auto note = Audio::MadeSoundsImaAdpcm::note();
    sound.bytes.assign(note.begin(), note.end());
    sound.rate = Audio::MadeSoundsImaAdpcm::kRate;
    sound.instruments = true;
  } else {
    sound.rate = SoundBudget::kDsRate;
    sound.bytes = Audio::ImaAdpcm::forDs(sixteenBit(Audio::MadeSounds::made(name, sound.rate)));
  }
  sound.seconds = static_cast<double>(Audio::ImaAdpcm::dsFrames(sound.bytes.size())) / sound.rate;
  if (platform == Platform::Ds) {
    sound.takes =
        SoundBudget::dsKeepsFor(name.size()) + (sound.instruments ? 0 : sound.bytes.size());
  } else {
    const std::uint32_t rate = kindOf(platform).rate;
    sound.takes = mixedBytes(Audio::MadeSounds::made(name, rate).size());
  }
  return sound;
}

// A person's file for `moment`, or nothing, and why
std::optional<PackedSound> filesSound(Platform platform, SoundMoment moment,
                                      const std::filesystem::path &path, std::string &problem) {
  const auto recording = SoundFiles::readWav(bytesOfFile(path), kMostSoundSeconds, problem);
  if (!recording)
    return std::nullopt;
  PackedSound sound{.name = fileNameOf(moment) + ".wav", .moment = moment};
  if (platform == Platform::Ds) {
    // (its own rate if that's lower: there the rate is memory)
    sound.rate = std::min(recording->rate, SoundBudget::kDsRate);
    sound.bytes = Audio::ImaAdpcm::forDs(SoundFiles::madeReady(*recording, sound.rate));
    sound.takes = sound.bytes.size() + SoundBudget::dsKeepsFor(sound.name.size());
    sound.seconds = static_cast<double>(Audio::ImaAdpcm::dsFrames(sound.bytes.size())) / sound.rate;
  } else {
    sound.rate = kindOf(platform).rate;
    sound.coding = Coding::Pcm16;
    const std::vector<std::int16_t> samples = SoundFiles::madeReady(*recording, sound.rate);
    sound.bytes = SoundFiles::bytesOf(samples);
    sound.seconds = static_cast<double>(samples.size()) / sound.rate;
    sound.takes = mixedBytes(samples.size());
  }
  return sound;
}

// How far over its share a platform is, what takes it, and what to do
std::string overShare(const Packed &packed, const std::filesystem::path &folder) {
  const Kind &kind = kindOf(packed.platform);
  std::vector<const PackedSound *> files;
  std::size_t made = 0;
  for (const PackedSound &sound : packed.sounds)
    if (sound.moment)
      files.push_back(&sound);
    else
      made += sound.takes;
  std::ranges::sort(files, std::ranges::greater{}, &PackedSound::takes);
  std::vector<std::string> each;
  each.reserve(files.size());
  for (const PackedSound *file : files)
    each.push_back(file->name + " " + withCommas(file->takes) + " (" +
                   printed("%.2f", file->seconds) + " s)");
  std::string text =
      folder.generic_string() + ": together the sounds take " + withCommas(packed.takes) +
      " bytes on " + std::string(kind.words) + ", which has " + withCommas(packed.share) +
      " for them: " + withCommas(packed.takes - packed.share) + " too many. Of those, " +
      SoundFiles::listed(each) + "; the game's own sounds still in use " + withCommas(made);
  if (packed.platform == Platform::Ds)
    text += ", and the music's instrument " +
            withCommas(packed.takes - made -
                       std::accumulate(files.begin(), files.end(), std::size_t{0},
                                       [](std::size_t sum, const PackedSound *file) {
                                         return sum + file->takes;
                                       }));
  const std::string largest = files.empty() ? "" : files.front()->name;
  return text + ". Make one shorter, or give " + std::string(kind.words) +
         " a smaller one of its own (" + largest.substr(0, largest.find('.')) + "." +
         std::string(kind.name) + ".wav)" +
         (packed.platform == Platform::Ds
              ? ": a tenth of a second is 600 bytes there, or 400 in a file at 8,000 a second"
              : "");
}

} // namespace

std::string_view nameOf(Platform platform) { return kindOf(platform).name; }

std::optional<Platform> platformNamed(std::string_view name) {
  for (const Platform platform : kPlatforms)
    if (nameOf(platform) == name)
      return platform;
  return std::nullopt;
}

std::string fileNameOf(SoundMoment moment) {
  return SoundFiles::fileNameOf(Handheld::nameOf(moment));
}

SoundFiles::FolderNames folderNames() {
  SoundFiles::FolderNames names;
  for (std::size_t i = 0; i < Handheld::kSoundMoments; ++i)
    if (momentAt(i) != SoundMoment::Fanfare) // (a tune)
      names.sounds.push_back(fileNameOf(momentAt(i)));
  for (std::size_t i = 0; i < Handheld::kTunes; ++i)
    names.tunes.push_back(SoundFiles::fileNameOf(Handheld::nameOf(static_cast<Handheld::Tune>(i))));
  for (const Platform platform : kPlatforms)
    names.platforms.emplace_back(nameOf(platform));
  return names;
}

Packed pack(Platform platform, std::span<const ScratchPadd::Audio::SoundFiles::FolderFile> files,
            std::vector<std::string> &problems) {
  Packed packed{.platform = platform, .share = kindOf(platform).share};
  const SoundFiles::FolderFiles found =
      SoundFiles::filesFor(folderNames(), nameOf(platform), files, problems);
  const auto wrong = [&](const std::filesystem::path &path, const std::string &why) {
    problems.push_back(path.generic_string() + " " + why);
  };
  const auto addMade = [&](std::string_view name) {
    if (std::ranges::find(packed.sounds, name, &PackedSound::name) == packed.sounds.end())
      packed.sounds.push_back(madeSound(platform, name));
  };
  for (std::size_t i = 0; i < Handheld::kSoundMoments; ++i) {
    const SoundMoment moment = momentAt(i);
    if (moment == SoundMoment::Fanfare)
      continue;
    if (const auto file = found.sounds.find(fileNameOf(moment)); file != found.sounds.end()) {
      std::string problem;
      if (auto sound = filesSound(platform, moment, file->second, problem))
        packed.sounds.push_back(std::move(*sound));
      else
        wrong(file->second, problem);
      continue;
    }
    // (the made sound it plays, or its takes)
    const Handheld::SoundCue &cue = Handheld::cueOf(moment);
    if (cue.takes.empty())
      addMade(cue.sound);
    for (const std::string_view take : cue.takes)
      addMade(take);
  }
  for (const auto &[name, path] : found.tunes)
    wrong(path, "is a tune: only sounds can be put here yet");
  const std::filesystem::path folder = files.empty() ? "" : files.front().path.parent_path();

  if (platform == Platform::Ds)
    packed.takes = Audio::MadeSoundsImaAdpcm::note().size() +
                   Audio::MadeSoundsImaAdpcm::knock().size() + SoundBudget::kDsKeepsForAVoice;
  for (const PackedSound &sound : packed.sounds)
    packed.takes += sound.takes;
  if (packed.takes > packed.share)
    problems.push_back(overShare(packed, folder));
  return packed;
}

void writeSource(std::ostream &out, const Packed &packed, std::string_view symbol) {
  out << "// Cosmic Hex's sounds on " << kindOf(packed.platform).words
      << ", written by pack_sounds\n// from projects/cosmic_hex/sounds as the game is built: don't "
         "edit.\n"
         "#include <CosmicHex/Handheld/GameSoundSamples.hpp>\n\n"
         "#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>\n\n"
         "namespace CosmicHex::Handheld::GameSoundSamples {\n\nnamespace {\n\n";
  const auto numbered = [](std::string_view name, std::size_t i) {
    return std::string(name) + std::to_string(i);
  };
  for (std::size_t i = 0; i < packed.sounds.size(); ++i)
    if (!packed.sounds[i].instruments)
      SoundFiles::writeBytes(out, numbered("kBytes", i), packed.sounds[i].bytes);
  out << "\nconst Rendered kSounds[] = {\n";
  for (std::size_t i = 0; i < packed.sounds.size(); ++i) {
    const PackedSound &sound = packed.sounds[i];
    out << "    {.name = " << SoundFiles::quoted(sound.name) << ",\n     .bytes = "
        << (sound.instruments ? "ScratchPadd::Audio::MadeSoundsImaAdpcm::note()"
                              : numbered("kBytes", i))
        << ",\n     .rate = " << sound.rate;
    if (sound.instruments)
      out << ",\n     .instruments = true";
    if (sound.coding == Coding::Pcm16)
      out << ",\n     .coding = Coding::Pcm16";
    if (sound.moment)
      out << ",\n     .moment = " << static_cast<int>(*sound.moment);
    out << "},\n";
  }
  out << "};\n";
  out << "\n} // namespace\n\nnamespace Packs {\nconst Pack " << symbol
      << "{.sounds = kSounds};\n} // namespace Packs\n\n} // namespace "
         "CosmicHex::Handheld::GameSoundSamples\n";
}

} // namespace CosmicHex::SoundsFolder
