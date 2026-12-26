// MidiInputPadd's port on the web: the browser's Web MIDI, one stream. The
// DOM can't be reached from C, so the page (tools/web/launcher.html) calls
// the exports below: webMidiInputs with how many MIDI inputs are connected,
// on each one plugged in or out (Web MIDI's statechange), and webMidiEvent
// with each message's three bytes. The port is open while an input is
// connected. Only a channel message (a note, a controller...) is passed on,
// as RtMidi's ports pass on.
#include <ScratchPadd/MidiInput/MidiPorts.hpp>
#include <ScratchPadd/MidiInput/WebMidi.hpp>

#include <atomic>
#include <mutex>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

namespace ScratchPadd::MidiInput {

namespace {
constexpr const char *kPortName = "web-midi";
} // namespace

struct MidiPorts::Ports {
  Received received;
  Changed changed;
  Filter filter;
  bool open = false;
  bool scanned = false;
};

namespace {
// How many MIDI inputs the page has connected
std::atomic<int> inputsConnected{0};
// Held while the page calls a port, on the browser's own thread, and as one
// opens or closes, on its padd's in the build with threads: none goes in
// the middle of a call
std::mutex portsLock;
// Where the open port's messages go (there's one port, as the page has one
// stream); null while none is open
const MidiPorts::Received *openPort = nullptr;
// Who to tell when inputs are plugged in or out; null while no MidiPorts is
// listening
const MidiPorts::Changed *changedPorts = nullptr;
} // namespace

// The page says when inputs come and go: nothing to look for
std::optional<std::chrono::milliseconds> MidiPorts::rescanInterval() { return std::nullopt; }

MidiPorts::MidiPorts(Received received, const Changed &changed, Filter filter, spdlog::logger &)
    : ports_(std::make_unique<Ports>(Ports{
          .received = std::move(received), .changed = changed, .filter = std::move(filter)})) {
  const std::lock_guard lock(portsLock);
  changedPorts = &ports_->changed;
}

MidiPorts::~MidiPorts() {
  const std::lock_guard lock(portsLock);
  if (changedPorts == &ports_->changed)
    changedPorts = nullptr;
  if (openPort == &ports_->received)
    openPort = nullptr;
}

bool MidiPorts::rescan() {
  const bool open = inputsConnected > 0 && ports_->filter(kPortName);
  if (ports_->scanned && open == ports_->open)
    return false;
  ports_->scanned = true;
  ports_->open = open;
  const std::lock_guard lock(portsLock);
  if (open)
    openPort = &ports_->received;
  else if (openPort == &ports_->received)
    openPort = nullptr;
  return true;
}

std::string MidiPorts::names() const { return ports_->open ? kPortName : ""; }

void setWebMidiInputs(int connected) {
  inputsConnected = connected;
  const std::lock_guard lock(portsLock);
  if (changedPorts)
    (*changedPorts)();
}

void receiveWebMidi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) {
  const std::uint8_t bytes[3] = {status, data1, data2};
  const std::lock_guard lock(portsLock);
  if (!openPort)
    return;
  if (const auto event = Audio::MidiEvent::fromBytes(bytes, 3))
    (*openPort)(*event, kPortName);
}

} // namespace ScratchPadd::MidiInput

#if defined(__EMSCRIPTEN__)
// C names (Module._webMidiInputs, Module._webMidiEvent), so the page can call
// them
extern "C" EMSCRIPTEN_KEEPALIVE void webMidiInputs(int connected) {
  ScratchPadd::MidiInput::setWebMidiInputs(connected);
}
extern "C" EMSCRIPTEN_KEEPALIVE void webMidiEvent(int status, int data1, int data2) {
  ScratchPadd::MidiInput::receiveWebMidi(static_cast<std::uint8_t>(status),
                                         static_cast<std::uint8_t>(data1),
                                         static_cast<std::uint8_t>(data2));
}
#endif
