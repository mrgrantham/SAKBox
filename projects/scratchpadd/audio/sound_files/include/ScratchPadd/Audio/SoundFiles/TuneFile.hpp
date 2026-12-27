#pragma once

// A person's MIDI file, read for a program to carry as a tune (SoundFolder.hpp),
// on the build machine only; and what a console has to play it with: how many
// of its notes ring at once.
//
// Not the engine's readMidi, which plays files as they are: that drops a rest
// at a file's end, so a tune made to loop comes round early, and gives no
// reason for a file it can't read. This one's told what's wrong in words, to
// follow the file's name, and trusts none of the file's sizes.
//
//   std::string problem;
//   if (const auto tune = readTune(bytes, 1000, 600, problem))
//     const Crowd most = mostRinging(*tune, 1500, true); // (each a second and a half)

#include <ScratchPadd/Audio/MidiSequence.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ScratchPadd::Audio::SoundFiles {

// A tune's events in time order, and its whole length (to its tracks' ends,
// a rest there kept), both in ticks
struct Tune {
  std::vector<MidiSequence::Timed> events;
  std::uint32_t length = 0;
};

// A MIDI file's bytes (its tracks together, or one), its times in
// `ticksPerSecond`, up to `mostSeconds` long; or nothing, and why
std::optional<Tune> readTune(std::span<const std::uint8_t> file, std::uint32_t ticksPerSecond,
                             double mostSeconds, std::string &problem);

// Whether an event starts a note (a note on with no velocity ends one)
bool startsNote(const MidiEvent &event);

// Only the notes' starts: all a DS plays, whose notes ring out by themselves
std::vector<MidiSequence::Timed> startsOf(const Tune &tune);

// The most notes at once, and when (in ticks) it first comes to that
struct Crowd {
  int notes = 0;
  std::uint32_t at = 0;
};
// Each ringing for `ringTicks` from its start, whenever it's let go
// (`loops`: those of every time round before too)
Crowd mostRinging(const Tune &tune, std::uint32_t ringTicks, bool loops);
// Each held from its start to its end
Crowd mostHeld(const Tune &tune);

} // namespace ScratchPadd::Audio::SoundFiles
