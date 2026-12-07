// MidiPorts.hpp - the MIDI input ports MidiInputPadd listens on, one way per
// platform: RtMidi's on desktops (src/MidiPortsRtMidi.cpp: Core MIDI, ALSA,
// Windows MIDI) and the browser's Web MIDI on the web (src/MidiPortsWeb.cpp).
// The midi_input target builds the one for its platform.
#pragma once

#include <ScratchPadd/Audio/MidiEvent.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace spdlog {
class logger;
}

namespace ScratchPadd::MidiInput {

class MidiPorts {
public:
  // Each event a port receives, with the port's name, on the thread the port
  // calls back on (RtMidi's own; the page's on the web)
  using Received = std::function<void(const Audio::MidiEvent &event, const std::string &port)>;
  // Ports were plugged in or out, where the platform says so (the web's
  // page; on any thread): the owner calls rescan() on its own
  using Changed = std::function<void()>;
  // Which ports to listen on, by name
  using Filter = std::function<bool(const std::string &name)>;

  // How often to look for ports plugged in or out, where the platform
  // doesn't say (none on the web, whose page calls Changed instead)
  static std::optional<std::chrono::milliseconds> rescanInterval();

  // Problems are logged to `logger`
  MidiPorts(Received received, const Changed &changed, Filter filter, spdlog::logger &logger);
  // Closes every port, so none calls back after
  ~MidiPorts();
  MidiPorts(const MidiPorts &) = delete;
  MidiPorts &operator=(const MidiPorts &) = delete;

  // Opens the ports that have appeared and closes the ones that have gone.
  // True when the open ports changed, and on the first scan.
  bool rescan();
  // The open ports' names, with ", " between them ("" for none)
  std::string names() const;

private:
  struct Ports; // the platform's
  std::unique_ptr<Ports> ports_;
};

} // namespace ScratchPadd::MidiInput
