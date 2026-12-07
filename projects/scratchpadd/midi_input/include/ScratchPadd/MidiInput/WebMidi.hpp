// WebMidi.hpp - the browser's MIDI in (src/MidiPortsWeb.cpp). The page calls
// the webMidiInputs and webMidiEvent exports, which call these.
#pragma once

#include <cstdint>

namespace ScratchPadd::MidiInput {

// How many MIDI inputs the page has connected, on each one plugged in or out:
// the web port opens while there's one, at MidiInputPadd's next rescan(),
// which this asks for
void setWebMidiInputs(int connected);

// A channel message from the page (status and two data bytes), for the open
// web port's MidiInputPadd. Dropped while no port is open, or if it isn't a
// channel message.
void receiveWebMidi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2);

} // namespace ScratchPadd::MidiInput
