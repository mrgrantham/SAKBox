// MidiInputPadd's ports on desktops, with RtMidi: every input port the
// filter lets through, each with an RtMidiIn of its own
#include <ScratchPadd/MidiInput/MidiPorts.hpp>

#include <rtmidi/RtMidi.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <map>
#include <vector>

namespace ScratchPadd::MidiInput {

struct MidiPorts::Ports {
  struct Port {
    Ports *ports;
    std::string name;
    std::unique_ptr<RtMidiIn> in;
  };

  Received received;
  Filter filter;
  spdlog::logger &logger;
  std::unique_ptr<RtMidiIn> lister; // lists the ports
  std::map<std::string, std::unique_ptr<Port>> open;
  bool scanned = false;
  bool reportedNoMidi = false;

  // Opens port `name`, looked up again by the RtMidiIn that opens it (ports
  // can come and go since the list was made, moving the others' numbers)
  bool openPort(const std::string &name) {
    try {
      auto port = std::make_unique<Port>(Port{.ports = this, .name = name, .in = nullptr});
      port->in = std::make_unique<RtMidiIn>();
      for (unsigned int i = 0; i < port->in->getPortCount(); ++i) {
        if (port->in->getPortName(i) == name) {
          port->in->setCallback(&Ports::receivedOn, port.get());
          port->in->ignoreTypes(/*sysex=*/true, /*time=*/true, /*sense=*/true);
          port->in->openPort(i, "ScratchPadd");
          // Errors from now on are logged, not thrown: closing a port that
          // was unplugged fails on Windows, in RtMidiIn's destructor
          port->in->setErrorCallback(&Ports::errorOn, port.get());
          open.emplace(name, std::move(port));
          return true;
        }
      }
      return false; // gone already
    } catch (const RtMidiError &error) {
      logger.warn("{}: can't open {}: {}", logger.name(), name, error.getMessage());
      return false;
    }
  }

  // RtMidi's thread: an event arrived on `data`'s port
  static void receivedOn(double, std::vector<unsigned char> *bytes, void *data) {
    const auto *port = static_cast<Port *>(data);
    if (const auto event = Audio::MidiEvent::fromBytes(bytes->data(), bytes->size()))
      port->ports->received(*event, port->name);
  }

  // An open port's error (on RtMidi's thread, or this one as it closes)
  static void errorOn(RtMidiError::Type, const std::string &message, void *data) {
    const auto *port = static_cast<Port *>(data);
    port->ports->logger.warn("{}: {}: {}", port->ports->logger.name(), port->name, message);
  }
};

std::optional<std::chrono::milliseconds> MidiPorts::rescanInterval() {
  return std::chrono::seconds(1);
}

MidiPorts::MidiPorts(Received received, const Changed &, Filter filter, spdlog::logger &logger)
    : ports_(std::make_unique<Ports>(
          Ports{.received = std::move(received), .filter = std::move(filter), .logger = logger})) {}

MidiPorts::~MidiPorts() = default;

bool MidiPorts::rescan() {
  Ports &ports = *ports_;
  std::vector<std::string> names;
  try {
    if (!ports.lister)
      ports.lister = std::make_unique<RtMidiIn>();
    for (unsigned int i = 0; i < ports.lister->getPortCount(); ++i) {
      std::string name = ports.lister->getPortName(i);
      if (ports.filter(name))
        names.push_back(std::move(name));
    }
  } catch (const RtMidiError &error) {
    if (!ports.reportedNoMidi) {
      ports.logger.warn("{}: no MIDI input on this machine: {}", ports.logger.name(),
                        error.getMessage());
      ports.reportedNoMidi = true;
    }
    return false;
  }
  const bool firstScan = !ports.scanned;
  ports.scanned = true;
  const auto closed = std::erase_if(ports.open, [&](const auto &entry) {
    return std::find(names.begin(), names.end(), entry.first) == names.end();
  });
  bool opened = false;
  for (const std::string &name : names) {
    // (A port that has no name yet is still being set up: next time)
    if (!name.empty() && !ports.open.contains(name))
      opened = ports.openPort(name) || opened;
  }
  return firstScan || closed > 0 || opened;
}

std::string MidiPorts::names() const {
  std::string list;
  for (const auto &[name, port] : ports_->open)
    list += (list.empty() ? "" : ", ") + name;
  return list;
}

} // namespace ScratchPadd::MidiInput
