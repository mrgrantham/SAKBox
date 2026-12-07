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
// Where the open port's messages go (there's one port, as the page has one
// stream); null while none is open
std::atomic<const MidiPorts::Received *> openPort{nullptr};
// Who to tell when inputs are plugged in or out; null while no MidiPorts is
// listening
std::atomic<const MidiPorts::Changed *> changedPorts{nullptr};
} // namespace

// The page says when inputs come and go: nothing to look for
std::optional<std::chrono::milliseconds> MidiPorts::rescanInterval() { return std::nullopt; }

MidiPorts::MidiPorts(Received received, Changed changed, Filter filter, spdlog::logger &)
    : ports_(std::make_unique<Ports>(Ports{.received = std::move(received),
                                           .changed = std::move(changed),
                                           .filter = std::move(filter)})) {
  changedPorts = &ports_->changed;
}

MidiPorts::~MidiPorts() {
  const Changed *changed = &ports_->changed;
  changedPorts.compare_exchange_strong(changed, nullptr);
  const Received *received = &ports_->received;
  openPort.compare_exchange_strong(received, nullptr);
}

bool MidiPorts::rescan() {
  const bool open = inputsConnected > 0 && ports_->filter(kPortName);
  if (ports_->scanned && open == ports_->open)
    return false;
  ports_->scanned = true;
  ports_->open = open;
  const Received *mine = &ports_->received;
  if (open)
    openPort = mine;
  else
    openPort.compare_exchange_strong(mine, nullptr);
  return true;
}

std::string MidiPorts::names() const { return ports_->open ? kPortName : ""; }

void setWebMidiInputs(int connected) {
  inputsConnected = connected;
  if (const MidiPorts::Changed *changed = changedPorts)
    (*changed)();
}

void receiveWebMidi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) {
  const MidiPorts::Received *received = openPort;
  const std::uint8_t bytes[3] = {status, data1, data2};
  if (!received)
    return;
  if (const auto event = Audio::MidiEvent::fromBytes(bytes, 3))
    (*received)(*event, kPortName);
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
