// SoundsMemory.hpp - the main memory the DS's AudioPadd keeps for the game's
// sounds, counted: every sound loaded as the app loads them (ScreenPadd::
// prepare: LoadSoundImaAdpcm each) into what the padd plays them with
// (HardwareChannelsPlayer), and the instrument's note played, the bytes
// and blocks still allocated for them after. The samples aren't in it:
// they're compiled in and played from there. The same count on a DS (the
// -bench build shows it: CosmicHexBench.hpp) and on a computer
// (GameSoundsMemory_test), whose pointers and library's sizes aren't a
// DS's. Needs the counting allocator linked, and nothing else allocating
// meanwhile.
//
//   const SoundsMemory::Kept kept = SoundsMemory::count();
#pragma once

#include <AudioPadd/HardwareChannelsPlayer.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <ScratchPadd/MemoryStats.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace CosmicHex::Handheld::SoundsMemory {

struct Kept {
  int sounds = 0;          // loaded, each by its name
  std::int64_t bytes = 0;  // as the allocator gave them
  std::int64_t blocks = 0; // (allocations)
};

// Channels that play nothing, and keep nothing
class SilentChannels : public ScratchPadd::Audio::SoundChannels {
public:
  void enable() override {}
  void disable() override {}
  void flush(const void *, std::size_t) override {}
  int play(const Sample &) override { return 0; }
  void kill(int) override {}
  void set(int, std::uint8_t, std::uint8_t, std::uint16_t) override {}
};

inline Kept count() {
  namespace Audio = ScratchPadd::Audio;
  SilentChannels channels;
  Audio::HardwareChannelsPlayer player(channels, {});
  Kept kept;
  ScratchPadd::MemoryStats::Reader reader;
  // (in use is counted from the first reader there ever was: what's since
  // this one's)
  const std::int64_t before = reader.take().all.inUse;
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
    if (player
            .load(Audio::LoadSoundImaAdpcm{
                .name = std::string(sound.name), .bytes = sound.bytes, .rate = sound.rate})
            .empty())
      ++kept.sounds;
  player.midi(Audio::MidiEvent::noteOn(0, 60, 100), std::chrono::steady_clock::now());
  const auto counts = reader.take().all;
  kept.bytes = counts.inUse - before;
  kept.blocks =
      static_cast<std::int64_t>(counts.allocations) - static_cast<std::int64_t>(counts.frees);
  return kept;
}

} // namespace CosmicHex::Handheld::SoundsMemory
