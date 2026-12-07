// MidiInputPadd with the web's port (src/MidiPortsWeb.cpp), on a desktop: a
// message the page hands it (receiveWebMidi, what the webMidiEvent export
// calls) is broadcast as MidiInput and played on AudioPadd's instrument, as
// a keyboard's is through RtMidi.
#include <MidiInputPadd.hpp>
#include <ScratchPadd/MidiInput/WebMidi.hpp>
#include <ScratchPadd/ScratchPadd.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <thread>
#include <vector>

using ScratchPadd::Audio::MidiEvent;
using ScratchPadd::Audio::PlayMidiEvent;
using ScratchPadd::MidiInput::MidiInput;
using ScratchPadd::MidiInput::receiveWebMidi;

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

// A note from the page reaches listeners, with the web's port, and the
// instrument; a message that isn't a channel message is dropped
TEST(MidiPortsWebTest, ThePagesMessagesReachTheBus) {
  ScratchPadd::SystemImplementation<MidiInputPadd, ListenerPadd, InstrumentPadd> system;
  system.instantiate();
  receiveWebMidi(0x90, 60, 100); // no port open yet: dropped
  system.startWorkers();
  auto &listener = *std::get<std::unique_ptr<ListenerPadd>>(system.workers());
  auto &instrument = *std::get<std::unique_ptr<InstrumentPadd>>(system.workers());
  auto &midi = *std::get<std::unique_ptr<MidiInputPadd>>(system.workers());
  // MidiInputPadd opens the port in its starting(), on its own thread
  ASSERT_TRUE(passUntil(system, [&] { return midi.isRunning(); }));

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
  system.shutdown();

  receiveWebMidi(0x90, 60, 100); // the port closed with the padd: dropped
  EXPECT_EQ(listener.heard.size(), 1u);
}
