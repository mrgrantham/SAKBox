#include <CosmicHex/Handheld/GameSoundSamples.hpp>

#include <array>
#include <cstring>

// The rendered sounds, compiled in (BUILD: embed_file)
namespace CosmicHex::Handheld::GameSoundSamples::Bytes {
extern const unsigned char kTap[], kRefusal[], kRattle[], kClack[], kFlick[], kPing[];
extern const std::size_t kTapSize, kRefusalSize, kRattleSize, kClackSize, kFlickSize, kPingSize;
} // namespace CosmicHex::Handheld::GameSoundSamples::Bytes

namespace CosmicHex::Handheld::GameSoundSamples {

namespace {
const std::array<Rendered, 6> &rendered() {
  static const std::array<Rendered, 6> kSounds{{
      {"tap", {Bytes::kTap, Bytes::kTapSize}},
      {"refusal", {Bytes::kRefusal, Bytes::kRefusalSize}},
      {"rattle", {Bytes::kRattle, Bytes::kRattleSize}},
      {"clack", {Bytes::kClack, Bytes::kClackSize}},
      {"flick", {Bytes::kFlick, Bytes::kFlickSize}},
      {"ping", {Bytes::kPing, Bytes::kPingSize}},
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
  std::vector<std::int16_t> result(sound.bytes.size() / sizeof(std::int16_t));
  std::memcpy(result.data(), sound.bytes.data(), result.size() * sizeof(std::int16_t));
  return result;
}

double seconds(const Rendered &sound) {
  const std::size_t samples = sound.bytes.size() / sizeof(std::int16_t);
  return static_cast<double>(samples) / kRate;
}

std::size_t bytes() {
  std::size_t all = 0;
  for (const Rendered &sound : rendered())
    all += sound.bytes.size();
  return all;
}

} // namespace CosmicHex::Handheld::GameSoundSamples
