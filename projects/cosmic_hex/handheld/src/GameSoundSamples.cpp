#include <CosmicHex/Handheld/GameSoundSamples.hpp>

#include <ScratchPadd/Audio/ImaAdpcm.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>

#include <array>

// The rendered sounds, compiled in (BUILD: embed_file)
namespace CosmicHex::Handheld::GameSoundSamples::Bytes {
extern const unsigned char kTap[], kRefusal[], kRattle[], kSoftClack[], kClack[], kHardClack[],
    kFlick[], kPing[], kLand[], kPlace[], kSweep[];
extern const std::size_t kTapSize, kRefusalSize, kRattleSize, kSoftClackSize, kClackSize,
    kHardClackSize, kFlickSize, kPingSize, kLandSize, kPlaceSize, kSweepSize;
} // namespace CosmicHex::Handheld::GameSoundSamples::Bytes

namespace CosmicHex::Handheld::GameSoundSamples {

namespace {
const std::array<Rendered, 12> &rendered() {
  static const std::array<Rendered, 12> kSounds{{
      {"tap", {Bytes::kTap, Bytes::kTapSize}},
      {"refusal", {Bytes::kRefusal, Bytes::kRefusalSize}},
      {"rattle", {Bytes::kRattle, Bytes::kRattleSize}},
      {"softClack", {Bytes::kSoftClack, Bytes::kSoftClackSize}},
      {"clack", {Bytes::kClack, Bytes::kClackSize}},
      {"hardClack", {Bytes::kHardClack, Bytes::kHardClackSize}},
      {"flick", {Bytes::kFlick, Bytes::kFlickSize}},
      {"ping", {Bytes::kPing, Bytes::kPingSize}},
      {"land", {Bytes::kLand, Bytes::kLandSize}},
      {"place", {Bytes::kPlace, Bytes::kPlaceSize}},
      {"sweep", {Bytes::kSweep, Bytes::kSweepSize}},
      {.name = "note",
       .bytes = ScratchPadd::Audio::MadeSoundsImaAdpcm::note(),
       .rate = ScratchPadd::Audio::MadeSoundsImaAdpcm::kRate,
       .instruments = true},
  }};
  return kSounds;
}
} // namespace

std::span<const Rendered> all() { return rendered(); }

const Rendered *find(std::string_view name) {
  for (const Rendered &sound : rendered())
    if (sound.name == name)
      return &sound;
  return nullptr;
}

std::vector<std::int16_t> samples(const Rendered &sound) {
  return ScratchPadd::Audio::ImaAdpcm::fromDs(sound.bytes);
}

double seconds(const Rendered &sound) {
  return static_cast<double>(ScratchPadd::Audio::ImaAdpcm::dsFrames(sound.bytes.size())) /
         sound.rate;
}

std::size_t bytes() {
  std::size_t all = 0;
  for (const Rendered &sound : rendered())
    if (!sound.instruments)
      all += sound.bytes.size();
  return all;
}

} // namespace CosmicHex::Handheld::GameSoundSamples
