#pragma once

#include <ScratchPadd/Audio/Messages.hpp>
#include <ScratchPadd/Base.hpp>
#include <ScratchPadd/MidiInput/MidiInput.hpp>

// RtMidi is Core MIDI / ALSA / Windows MIDI, none of which the browser has, so
// it's the native path only. The web's MIDI in is a Web MIDI bridge instead
// (SCRATCHPADD_WEB_MIDI, in MidiInputWeb.cpp): one synthetic port fed from the
// page's onmidimessage. Without that define the padd compiles for the web with
// no ports and reports, once, that MIDI is unavailable, instead of listening.
#if !defined(__EMSCRIPTEN__)
#include <rtmidi/RtMidi.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// MIDI from keyboards and controllers (desktops, with RtMidi: Core MIDI on
// macOS, ALSA on Linux, Windows MIDI). Listens on every MIDI input port,
// and opens new ones within a second of their being plugged in. Each event
// is broadcast as a MidiInput message and, with the playThrough control on
// (the default), played on AudioPadd's instrument.
//
// RtMidi calls back on its own thread; the callback only queues the event
// for this padd's thread.
class MidiInputPadd : public ScratchPadd::Base {
public:
  // Which MIDI input ports to listen on, by name: every one, unless set
  // otherwise before the system starts. (MIDI ports are shared by every
  // program on the machine; tests listen only to their own.)
  using PortFilter = std::function<bool(const std::string &name)>;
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

  // Looks for ports plugged in or out
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    return std::chrono::seconds(1);
  }
  void starting() override { rescan(); }
  void repeat() override { rescan(); }
  void finishing() override {
#if !defined(__EMSCRIPTEN__) || defined(SCRATCHPADD_WEB_MIDI)
    ports_.clear(); // stops their callbacks
#endif
  }

#if defined(SCRATCHPADD_WEB_MIDI)
  // The web's bridge entry: a received Web MIDI channel message -- three bytes,
  // status + two data -- decoded to a MidiEvent (MidiEvent::fromBytes, the same
  // decode the native received() uses) and, when a port is open, counted. It's
  // reached from the page's JavaScript (MidiInputWeb.cpp's webMidiEvent, an
  // EMSCRIPTEN_KEEPALIVE export) instead of an OS callback. active_ is the gate:
  // set when the web's rescan() opens the port, it's what webFeed checks. There's
  // one Web MIDI stream at a time (the browser's single onmidimessage), so a
  // single static suffices.
  static void webFeed(std::uint8_t status, std::uint8_t data1, std::uint8_t data2);

  // How many events the web bridge has received: the proof's observable, read by
  // the web export. The native path has no bridge, so no count.
  static int receivedCount() { return receivedCount_.load(); }
#endif

private:
#if defined(SCRATCHPADD_WEB_MIDI)
  // The web's MIDI in, in place of RtMidi: a single synthetic port -- the
  // browser's one Web MIDI onmidimessage stream -- that the bridge feeds. Its
  // surface (openPort / closePort / isPortOpen) mirrors RtMidiIn's, so the
  // padd's rescan / finishing are the native shape with a WebMidiIn instead of
  // an RtMidiIn.
  class WebMidiIn {
   public:
    // Opens the port, registering `userData` (the padd) as the bridge's target
    // -- the message the bridge feeds reaches it.
    void openPort(std::size_t, void *userData) {
      userData_ = userData;
      open_ = true;
    }
    bool closePort() {
      open_ = false;
      return true;
    }
    bool isPortOpen() const { return open_; }

   private:
    void *userData_ = nullptr;
    bool open_ = false;
  };

  struct Port {
    std::string name;
    std::unique_ptr<WebMidiIn> in;
  };

  // The web's rescan(): one synthetic port (the browser's Web MIDI), opened and
  // registered with this padd as the bridge's target. The page's onmidimessage
  // (through webMidiEvent) feeds it. There's no "listening..." here -- the port
  // is the bridge, always present.
  void rescan() {
    // Open the web MIDI port and mark this padd active -- the active_ gates the
    // web bridge (webFeed). The native arm also reports the open port to a
    // controlling padd through the bus; the web has no bus, so reporting is
    // skipped here (a setControl would drag in the bus's send ->
    // assertOnPaddThread -> throw, which the web can't link).
    ports_.clear();
    auto port = std::make_unique<Port>();
    port->name = "web-midi";
    port->in = std::make_unique<WebMidiIn>();
    port->in->openPort(0, this);
    ports_.push_back(std::move(port));
    active_ = this;
  }
#elif !defined(__EMSCRIPTEN__)
  struct Port {
    MidiInputPadd *padd;
    std::string name;
    std::unique_ptr<RtMidiIn> in;
  };

  // Opens ports that have appeared and closes ones that have gone
  void rescan() {
    std::vector<std::string> names;
    try {
      if (!lister_) {
        lister_ = std::make_unique<RtMidiIn>();
      }
      for (unsigned int i = 0; i < lister_->getPortCount(); ++i) {
        std::string name = lister_->getPortName(i);
        if (portFilter()(name)) {
          names.push_back(std::move(name));
        }
      }
    } catch (const RtMidiError &error) {
      if (!reportedNoMidi_) {
        logger().warn("{}: no MIDI input on this machine: {}", paddName(), error.getMessage());
        reportedNoMidi_ = true;
      }
      return;
    }
    const bool firstScan = !scanned_;
    scanned_ = true;
    const auto closed = std::erase_if(ports_, [&](const auto &entry) {
      return std::find(names.begin(), names.end(), entry.first) == names.end();
    });
    bool opened = false;
    for (const std::string &name : names) {
      // (A port that has no name yet is still being set up: next time)
      if (!name.empty() && !ports_.contains(name)) {
        opened = open(name) || opened;
      }
    }
    if (firstScan || closed > 0 || opened) {
      std::string list;
      for (const auto &[name, port] : ports_) {
        list += (list.empty() ? "" : ", ") + name;
      }
      logger().info("{}: listening on {}", paddName(), list.empty() ? "no ports" : list);
      setControl("ports", ScratchPadd::ControlType::String(list.empty() ? "none" : list));
    }
  }

  // Opens port `name`, looked up again by the RtMidiIn that opens it (ports
  // can come and go since the list was made, moving the others' numbers)
  bool open(const std::string &name) {
    try {
      auto port = std::make_unique<Port>(Port{.padd = this, .name = name, .in = nullptr});
      port->in = std::make_unique<RtMidiIn>();
      for (unsigned int i = 0; i < port->in->getPortCount(); ++i) {
        if (port->in->getPortName(i) == name) {
          port->in->setCallback(&MidiInputPadd::received, port.get());
          port->in->ignoreTypes(/*sysex=*/true, /*time=*/true, /*sense=*/true);
          port->in->openPort(i, "ScratchPadd");
          // Errors from now on are logged, not thrown: closing a port that
          // was unplugged fails on Windows, in RtMidiIn's destructor
          port->in->setErrorCallback(&MidiInputPadd::portError, port.get());
          ports_.emplace(name, std::move(port));
          return true;
        }
      }
      return false; // gone already
    } catch (const RtMidiError &error) {
      logger().warn("{}: can't open {}: {}", paddName(), name, error.getMessage());
      return false;
    }
  }

  // RtMidi's thread: queue the event for the padd's
  static void received(double, std::vector<unsigned char> *bytes, void *data) {
    auto *port = static_cast<Port *>(data);
    if (const auto event = ScratchPadd::Audio::MidiEvent::fromBytes(bytes->data(), bytes->size())) {
      port->padd->push(
          [padd = port->padd, event = *event, name = port->name] { padd->forward(event, name); });
    }
  }

  // An open port's error (on RtMidi's thread, or the padd's as it closes)
  static void portError(RtMidiError::Type, const std::string &message, void *data) {
    auto *port = static_cast<Port *>(data);
    port->padd->logger().warn("{}: {}: {}", port->padd->paddName(), port->name, message);
  }
#else
  // The web's rescan(): no RtMidi, so there are no ports to open. It reports,
  // once, that MIDI is unavailable (Web MIDI is future work, see the doc), so
  // the padd's tab doesn't sit on "listening..." forever.
  void rescan() {
    if (!reportedNoMidi_) {
      logger().warn("{}: no MIDI input on the web (Web MIDI is future work)", paddName());
      reportedNoMidi_ = true;
      setControl("ports", ScratchPadd::ControlType::String("none"));
    }
  }
#endif

  void forward(const ScratchPadd::Audio::MidiEvent &event, const std::string &port) {
    send(ScratchPadd::MidiInput::MidiInput{.event = event, .port = port});
    if (audio_ && control<ScratchPadd::ControlType::Boolean>("playThrough").value) {
      sendTo(audio_, ScratchPadd::Audio::PlayMidiEvent{.event = event});
    }
  }

  ScratchPadd::PaddAddress audio_;
#if defined(SCRATCHPADD_WEB_MIDI)
  // The one open port (the browser's single Web MIDI stream), and the padd the
  // bridge feeds it to: active_ (set when the web's rescan() opens the port,
  // the gate webFeed checks) and receivedCount_ (the proof's observable).
  std::vector<std::unique_ptr<Port>> ports_;
  static MidiInputPadd *active_;
  static std::atomic<int> receivedCount_;
#elif !defined(__EMSCRIPTEN__)
  std::unique_ptr<RtMidiIn> lister_; // lists the ports
  std::map<std::string, std::unique_ptr<Port>> ports_;
  bool scanned_ = false;
#endif
  // The native path's and the web's no-MIDI stub's "reported once" guard. The
  // web's bridge arm has a port always, so it never needs it.
#if !defined(SCRATCHPADD_WEB_MIDI)
  bool reportedNoMidi_ = false;
#endif
};
