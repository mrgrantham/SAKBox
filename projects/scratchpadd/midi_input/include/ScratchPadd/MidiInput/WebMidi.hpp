// WebMidi.hpp - the browser's MIDI in (src/MidiPortsWeb.cpp). The page's
// onmidimessage handler calls the webMidiEvent export, which calls this.
#pragma once

#include <cstdint>

namespace ScratchPadd::MidiInput {

// A channel message from the page (status and two data bytes), for the open
// web port's MidiInputPadd. Dropped while no port is open, or if it isn't a
// channel message.
void receiveWebMidi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2);

} // namespace ScratchPadd::MidiInput
