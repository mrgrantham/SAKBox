#pragma once

#include <ScratchPadd/Audio/MidiEvent.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ScratchPadd::Audio {

// A piece of MIDI ready to play: its events, timed in frames at the
// engine's rate, in order
struct MidiSequence {
  struct Timed {
    std::uint32_t frame;
    MidiEvent event;
  };
  std::vector<Timed> events;
  std::uint32_t frames = 0; // its length: past the last event
};

// `sequence`, its frames counted at `from` a second, counted at `to`
inline std::shared_ptr<const MidiSequence> retimed(const MidiSequence &sequence, std::uint32_t from,
                                                   std::uint32_t to) {
  const auto at = [&](std::uint32_t frame) {
    return static_cast<std::uint32_t>(static_cast<std::uint64_t>(frame) * to / from);
  };
  auto out = std::make_shared<MidiSequence>();
  out->events.reserve(sequence.events.size());
  for (const MidiSequence::Timed &timed : sequence.events)
    out->events.push_back({.frame = at(timed.frame), .event = timed.event});
  out->frames = at(sequence.frames);
  return out;
}

// Reads a standard MIDI file (.mid) as a sequence at `sampleRate`, or
// nothing, with the reason in `error`
std::shared_ptr<const MidiSequence> readMidiFile(const std::string &path, std::uint32_t sampleRate,
                                                 std::string &error);
// The same, from a MIDI file's bytes
std::shared_ptr<const MidiSequence> readMidi(const void *data, std::size_t size,
                                             std::uint32_t sampleRate, std::string &error);

} // namespace ScratchPadd::Audio
