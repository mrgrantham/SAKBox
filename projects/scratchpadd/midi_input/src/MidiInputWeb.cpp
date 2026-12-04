// The browser's MIDI in, in place of RtMidi. The desktops' RtMidiIn (Core MIDI
// on a Mac, ALSA on Linux) reads the OS's MIDI ports; the browser has no such
// thing -- it has the Web MIDI API's single onmidimessage stream. And, like the
// input layer's PlatformWeb.cpp, the DOM can't be reached from C (emsdk's WebIDL
// headers are experimental), so the bridge is the other way: the page's
// onmidimessage handler (wired from the HTML launcher) calls webMidiEvent, and
// this file decodes it to a MidiEvent and counts it. That count is the proof the
// web's MidiInputPadd runs.
//
// A system now runs on the web -- a FramePadd driven off requestAnimationFrame
// (demo/web/main.cpp), the same seam the desktops run inside start()'s blocking
// loop. But the bridge still counts directly, and doesn't forward onto a bus:
// the MidiInputPadd is a standalone counting port, not a worker in that system
// (its prepare() resolves AudioPadd, which the web has none). So the bridge
// decodes the message (MidiEvent::fromBytes, the same decode the native
// received() uses) and, when a port is open, counts it. active_ is the gate:
// rescan() opens the web's port and sets it, so a message that arrives before the
// port is open (or after finishing() clears it) isn't counted.
//
// A channel message -- a note on or off, a control change -- is three bytes
// (status + two data), which is the Web MIDI API's common case (sysex is already
// ignored natively). The bridge takes the three bytes by value -- the page's
// onmidimessage feeds them as event.data[0..2] -- not a heap pointer, so the JS
// side needs no heap to marshal into.
#if defined(__EMSCRIPTEN__)
#include <MidiInputPadd.hpp>

#include <emscripten.h>

// The one open Web MIDI port, and the count the bridge has received: the proof's
// observable. Defined here, not in the header, because a static member's
// definition must live in one translation unit.
MidiInputPadd *MidiInputPadd::active_ = nullptr;
std::atomic<int> MidiInputPadd::receivedCount_{0};

// The web's bridge: a received channel message's three bytes, decoded to a
// MidiEvent (MidiEvent::fromBytes, the same decode the native received() uses)
// and, when a port is open, counted. It's reached from the page's JavaScript
// (webMidiEvent, below) instead of an OS callback. A message that doesn't decode
// to a channel event (the bytes aren't a note, controller or other channel
// message) isn't counted -- the same guard the native received() has.
void MidiInputPadd::webFeed(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) {
  if (!active_) {
    return;
  }
  const std::uint8_t bytes[3] = {status, data1, data2};
  if (ScratchPadd::Audio::MidiEvent::fromBytes(bytes, 3)) {
    ++MidiInputPadd::receivedCount_;
  }
}

// The page's handler reaches this from JS. It's extern "C": C linkage gives a
// clean export name (Module._webMidiEvent) -- a C++ name would be mangled
// (__Z...) and the page couldn't call it. EMSCRIPTEN_KEEPALIVE keeps it from
// being dead-stripped. On the wasm ABI every arg is an i32, so the three bytes
// (a JS number each) map straight onto the parameters -- the same way the
// launcher's Module._webSetButton(button, down) call lands.
extern "C" {
EMSCRIPTEN_KEEPALIVE void webMidiEvent(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) {
  MidiInputPadd::webFeed(status, data1, data2);
}
} // extern "C"
#endif
