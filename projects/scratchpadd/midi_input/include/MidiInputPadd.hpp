#pragma once

#include <ScratchPadd/Audio/Messages.hpp>
#include <ScratchPadd/Base.hpp>
#include <ScratchPadd/MidiInput/MidiInput.hpp>
#include <ScratchPadd/MidiInput/MidiPorts.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <string>

// MIDI from keyboards and controllers: RtMidi's ports on desktops (Core MIDI
// on macOS, ALSA on Linux, Windows MIDI), opening new ones within a second of
// their being plugged in, and the browser's Web MIDI on the web, opening as
// the page says a device was plugged in (MidiPorts.hpp). Each event is
// broadcast as a MidiInput message and, with the playThrough control on (the
// default), played on AudioPadd's instrument.
//
// The ports call back on their own thread; the callback only queues the event
// for this padd's thread.
class MidiInputPadd : public ScratchPadd::Base {
public:
  // Which MIDI input ports to listen on, by name: every one, unless set
  // otherwise before the system starts. (MIDI ports are shared by every
  // program on the machine; tests listen only to their own.)
  using PortFilter = ScratchPadd::MidiInput::MidiPorts::Filter;
  static PortFilter &portFilter() {
    static PortFilter filter = [](const std::string &) { return true; };
    return filter;
  }

  MidiInputPadd(ScratchPadd::System *system) : Base(system) {}

  std::string name() override { return __CLASS_NAME__; }

  ScratchPadd::ControlValueMap generateControls() override {
    return {{"playThrough", ScratchPadd::ControlType::Boolean(true)},
            {"ports", ScratchPadd::ControlType::String("none")}};
  }

  void prepare() override { audio_ = addressOf("AudioPadd"); }

  // Looks for ports plugged in or out, where they can be
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    if (const auto interval = ScratchPadd::MidiInput::MidiPorts::rescanInterval())
      return *interval;
    return std::nullopt;
  }
  void starting() override {
    ports_ = std::make_unique<ScratchPadd::MidiInput::MidiPorts>(
        [this](const ScratchPadd::Audio::MidiEvent &event, const std::string &port) {
          push([this, event, port] { forward(event, port); });
        },
        [this] { push([this] { rescan(); }); }, portFilter(), logger());
    rescan();
  }
  void repeat() override { rescan(); }
  void finishing() override { ports_.reset(); } // stops their callbacks

private:
  void rescan() {
    if (!ports_->rescan())
      return;
    const std::string names = ports_->names();
    logger().info("{}: listening on {}", paddName(), names.empty() ? "no ports" : names);
    setControl("ports", ScratchPadd::ControlType::String(names.empty() ? "none" : names));
  }

  void forward(const ScratchPadd::Audio::MidiEvent &event, const std::string &port) {
    send(ScratchPadd::MidiInput::MidiInput{.event = event, .port = port});
    if (audio_ && control<ScratchPadd::ControlType::Boolean>("playThrough").value) {
      sendTo(audio_, ScratchPadd::Audio::PlayMidiEvent{.event = event});
    }
  }

  ScratchPadd::PaddAddress audio_;
  std::unique_ptr<ScratchPadd::MidiInput::MidiPorts> ports_;
};
