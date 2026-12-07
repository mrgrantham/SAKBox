// MidiInputPadd's port on the web: the browser's Web MIDI, one stream. The
// DOM can't be reached from C, so the page's onmidimessage handler calls the
// webMidiEvent export below with each message's three bytes. Only a channel
// message (a note, a controller...) is passed on, as RtMidi's ports pass on.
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
  Filter filter;
  bool open = false;
  bool scanned = false;
};

namespace {
// Where the open port's messages go (there's one port, as the page has one
// stream); null while none is open
std::atomic<const MidiPorts::Received *> openPort{nullptr};
} // namespace

// The one port is always there: nothing to look for
std::optional<std::chrono::milliseconds> MidiPorts::rescanInterval() { return std::nullopt; }

MidiPorts::MidiPorts(Received received, Filter filter, spdlog::logger &)
    : ports_(std::make_unique<Ports>(
          Ports{.received = std::move(received), .filter = std::move(filter)})) {}

MidiPorts::~MidiPorts() {
  const Received *mine = &ports_->received;
  openPort.compare_exchange_strong(mine, nullptr);
}

bool MidiPorts::rescan() {
  if (ports_->scanned)
    return false;
  ports_->scanned = true;
  ports_->open = ports_->filter(kPortName);
  if (ports_->open)
    openPort = &ports_->received;
  return true;
}

std::string MidiPorts::names() const { return ports_->open ? kPortName : ""; }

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
// A C name (Module._webMidiEvent), so the page can call it
extern "C" EMSCRIPTEN_KEEPALIVE void webMidiEvent(int status, int data1, int data2) {
  ScratchPadd::MidiInput::receiveWebMidi(static_cast<std::uint8_t>(status),
                                         static_cast<std::uint8_t>(data1),
                                         static_cast<std::uint8_t>(data2));
}
#endif
