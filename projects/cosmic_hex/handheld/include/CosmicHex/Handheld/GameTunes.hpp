// GameTunes.hpp - the game's music, made in code: short tunes for the
// instrument (AudioPadd's MIDI: on the DS its note, rendered when the
// program is built; on the 3DS the built-in instrument's vibraphone), as
// MIDI sequences. The title's and a game's loop, quietly, under the sounds
// (one note a beat or so over a bass note a bar: on the DS each note rings
// out on a hardware channel of its own, so they leave the sounds most of
// the sixteen). A game's is phrases that follow each other, and the final
// round has its own, faster; the win's fanfare plays once.
//
//   sendTo(audio, PlayMidiSequence{.name = std::string(nameOf(Tune::Title)),
//                                  .sequence = sequenceOf(Tune::Title),
//                                  .rate = kTuneTicksPerSecond, ...});
#pragma once

#include <ScratchPadd/Audio/MidiSequence.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace CosmicHex::Handheld {

enum class Tune : std::uint8_t { Title, Game, FinalRound, Fanfare };
inline constexpr std::size_t kTunes = 4;
std::string_view nameOf(Tune tune);

// A tune's sequence, its events timed in kTuneTicksPerSecond; whether it
// loops; its length; and how loud it plays, before the settings
inline constexpr std::uint32_t kTuneTicksPerSecond = 1000;
std::shared_ptr<const ScratchPadd::Audio::MidiSequence> sequenceOf(Tune tune);
bool loops(Tune tune);
double secondsOf(Tune tune);
float volumeOf(Tune tune);

} // namespace CosmicHex::Handheld
