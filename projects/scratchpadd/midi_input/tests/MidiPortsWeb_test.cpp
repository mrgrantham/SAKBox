// MidiInputPadd with the web's port (src/MidiPortsWeb.cpp), on a desktop:
// the port opens when the page says a MIDI input was plugged in
// (setWebMidiInputs, what the webMidiInputs export calls) and closes when it's
// unplugged, and a message the page hands it (receiveWebMidi, what the
// webMidiEvent export calls) is broadcast as MidiInput and played on
// AudioPadd's instrument, as a keyboard's is through RtMidi.
#include <MidiInputPadd.hpp>
#include <ScratchPadd/MidiInput/WebMidi.hpp>
#include <ScratchPadd/ScratchPadd.hpp>

#include <gtest/gtest.h>
#include <spdlog/logger.h>

#include <atomic>
#include <chrono>
#include <optional>
#include <string>
#include <thread>
#include <vector>

using ScratchPadd::Audio::MidiEvent;
using ScratchPadd::Audio::PlayMidiEvent;
using ScratchPadd::MidiInput::MidiInput;
using ScratchPadd::MidiInput::receiveWebMidi;
using ScratchPadd::MidiInput::setWebMidiInputs;

namespace {

// Keeps the MidiInput messages it hears. On the main thread, so the test,
// which drives the system, reads them on the same thread.
class ListenerPadd : public ScratchPadd::Base {
public:
  ListenerPadd(ScratchPadd::System *system) : Base(system) {
    receive<MidiInput>([this](const MidiInput &input) { heard.push_back(input); });
  }
  std::string name() override { return "ListenerPadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::vector<MidiInput> heard;
};

// Stands in for AudioPadd (found by its name): keeps what it's asked to play
class InstrumentPadd : public ScratchPadd::Base {
public:
  InstrumentPadd(ScratchPadd::System *system) : Base(system) {
    receive<PlayMidiEvent>([this](const PlayMidiEvent &play) { played.push_back(play.event); });
  }
  std::string name() override { return "AudioPadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::vector<MidiEvent> played;
};

// Drives the system until `done` or five seconds have passed
template <typename System, typename Done> bool passUntil(System &system, Done done) {
  const auto giveUpAt = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!done()) {
    if (std::chrono::steady_clock::now() > giveUpAt)
      return false;
    system.pass();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

} // namespace

// No input plugged in, nothing is heard; once the page says one is, a note
// from the page reaches listeners, with the web's port, and the instrument
// (a message that isn't a channel message is dropped); once it's unplugged,
// nothing is heard again
TEST(MidiPortsWebTest, APluggedInDevicesMessagesReachTheBus) {
  ScratchPadd::SystemImplementation<MidiInputPadd, ListenerPadd, InstrumentPadd> system;
  system.instantiate();
  receiveWebMidi(0x90, 60, 100); // no port open yet: dropped
  system.startWorkers();
  auto &listener = *std::get<std::unique_ptr<ListenerPadd>>(system.workers());
  auto &instrument = *std::get<std::unique_ptr<InstrumentPadd>>(system.workers());
  auto &midi = *std::get<std::unique_ptr<MidiInputPadd>>(system.workers());
  // MidiInputPadd makes its port in its starting(), on its own thread
  ASSERT_TRUE(passUntil(system, [&] { return midi.isRunning(); }));
  // Its rescan() has run once the padd has no work left
  const auto rescanned = [&] { return midi.pendingWorkCount() == 0; };

  receiveWebMidi(0x90, 60, 100); // no input plugged in: dropped
  ASSERT_TRUE(passUntil(system, rescanned));

  setWebMidiInputs(1); // a keyboard plugged in: MidiInputPadd rescans
  ASSERT_TRUE(passUntil(system, rescanned));
  receiveWebMidi(0xF8, 0, 0); // a clock tick: not a channel message
  receiveWebMidi(0x91, 64, 90);
  ASSERT_TRUE(
      passUntil(system, [&] { return !listener.heard.empty() && !instrument.played.empty(); }));
  ASSERT_EQ(listener.heard.size(), 1u);
  EXPECT_EQ(listener.heard[0].event.status, 0x91);
  EXPECT_EQ(listener.heard[0].event.data1, 64);
  EXPECT_EQ(listener.heard[0].event.data2, 90);
  EXPECT_EQ(listener.heard[0].port, "web-midi");
  ASSERT_EQ(instrument.played.size(), 1u);
  EXPECT_EQ(instrument.played[0].data1, 64);

  setWebMidiInputs(0); // unplugged: the port closes
  ASSERT_TRUE(passUntil(system, rescanned));
  receiveWebMidi(0x90, 60, 100);
  ASSERT_TRUE(passUntil(system, rescanned));
  for (int i = 0; i < 10; i++)
    system.pass();
  EXPECT_EQ(listener.heard.size(), 1u);

  setWebMidiInputs(1);
  ASSERT_TRUE(passUntil(system, rescanned));
  system.shutdown();
  setWebMidiInputs(0);

  receiveWebMidi(0x90, 60, 100); // the port closed with the padd: dropped
  EXPECT_EQ(listener.heard.size(), 1u);
}

// A port closed on its padd's thread in the middle of a message the page
// hands it, on the browser's: closing waits for the message, so none comes
// to a port that's gone
TEST(MidiPortsWebTest, ClosingWaitsForAMessageBeingHandedOver) {
  using ScratchPadd::MidiInput::MidiPorts;
  spdlog::logger logger("test");
  std::atomic<bool> handingOver{false}, closed{false}, closedMeanwhile{false};
  std::optional<MidiPorts> ports;
  ports.emplace(
      [&](const MidiEvent &, const std::string &) {
        handingOver = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        closedMeanwhile = closed.load();
      },
      [] {}, [](const std::string &) { return true; }, logger);
  setWebMidiInputs(1);
  ASSERT_TRUE(ports->rescan());
  std::thread browser([] { receiveWebMidi(0x90, 60, 100); });
  while (!handingOver)
    std::this_thread::yield();
  ports.reset();
  closed = true;
  browser.join();
  setWebMidiInputs(0);
  EXPECT_FALSE(closedMeanwhile);
}
