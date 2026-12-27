#include <CosmicHex/Handheld/GameSoundSamples.hpp>

#include <ScratchPadd/Audio/ImaAdpcm.hpp>

namespace CosmicHex::Handheld::GameSoundSamples {

namespace {
#if defined(__NDS__)
const Pack *inUse = &Packs::kDs;
#elif defined(__3DS__)
const Pack *inUse = &Packs::kThreeDs;
#else
const Pack *inUse = &Packs::kDesktop;
#endif
} // namespace

const Pack &pack() { return *inUse; }
void use(const Pack &pack) { inUse = &pack; }

std::span<const Rendered> all() { return inUse->sounds; }

const Rendered *find(std::string_view name) {
  for (const Rendered &sound : all())
    if (sound.name == name)
      return &sound;
  return nullptr;
}

const Rendered *fileFor(SoundMoment moment) {
  for (const Rendered &sound : all())
    if (sound.moment == static_cast<int>(moment))
      return &sound;
  return nullptr;
}

const TuneFile *fileFor(Tune tune) {
  for (const TuneFile &file : inUse->tunes)
    if (file.tune == tune)
      return &file;
  return nullptr;
}

std::vector<std::int16_t> samples(const Rendered &sound) {
  if (sound.coding == Coding::ImaAdpcm)
    return ScratchPadd::Audio::ImaAdpcm::fromDs(sound.bytes);
  std::vector<std::int16_t> out(sound.bytes.size() / 2);
  for (std::size_t i = 0; i < out.size(); ++i)
    out[i] = static_cast<std::int16_t>(sound.bytes[2 * i] | (sound.bytes[2 * i + 1] << 8));
  return out;
}

double seconds(const Rendered &sound) {
  const std::size_t frames = sound.coding == Coding::ImaAdpcm
                                 ? ScratchPadd::Audio::ImaAdpcm::dsFrames(sound.bytes.size())
                                 : sound.bytes.size() / 2;
  return static_cast<double>(frames) / sound.rate;
}

std::size_t bytes() {
  std::size_t all = 0;
  for (const Rendered &sound : GameSoundSamples::all())
    if (!sound.instruments)
      all += sound.bytes.size();
  return all;
}

} // namespace CosmicHex::Handheld::GameSoundSamples
