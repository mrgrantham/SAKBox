// main.cpp - ScratchPadd on the web: a system the page owns, driven off
// requestAnimationFrame (startWorkers() once, pass() each frame) because the
// page owns the main loop and start() would block it. Its FramePadd draws the
// scene and ImGui on a WebGL 2 canvas, and the C exports below report what ran
// so the smoke test (tools/web/smoke.js) can check it in a browser. It builds
// both ways (.bazelrc): --config=web, on the page's thread with no threads,
// and --config=proxy, on a worker with threads (PROXY_TO_PTHREAD), where
// MidiInputPadd gets a thread of its own.
#include <MidiInputPadd.hpp>
#include <ScratchPadd/Audio/Engine.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/Output.hpp>
#include <ScratchPadd/DebugUi/DebugUi.hpp>
#include <ScratchPadd/Input/Devices.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>
#include <ScratchPadd/Input/WebSnapshot.hpp>
#include <ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Scene.hpp>
#include <ScratchPadd/Storage/Files.hpp>
#include <ScratchPadd/Storage/Folders.hpp>
#include <ScratchPadd/SystemImplementation.hpp>

#include <GL/gl.h>
#include <emscripten.h>

#include "imgui.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

// The web's two builds: threads only with -pthread (Threads.hpp)
#if defined(__EMSCRIPTEN_PTHREADS__)
static_assert(ScratchPadd::kHasThreads, "--config=proxy has threads");
#else
static_assert(!ScratchPadd::kHasThreads, "--config=web has no threads");
#endif

namespace {

using ScratchPadd::Input::Kind;
using ScratchPadd::Input::readPlatformPad;
using ScratchPadd::Scene::Camera;
using ScratchPadd::Scene::Colour;
using ScratchPadd::Scene::Display;
using ScratchPadd::Scene::Environment;
using ScratchPadd::Scene::Renderer;

// What the page's frames use, made in FramePadd::starting(). The loop runs
// after main() returns, for as long as the page is open, so they're statics.
Renderer *g_renderer = nullptr;
Display *g_display = nullptr;
ScratchPadd::DebugUi::Ui *g_ui = nullptr;
ScratchPadd::Audio::Engine *g_engine = nullptr;
ScratchPadd::Audio::OfflineOutput *g_audio_output = nullptr;

// What the exports report (C names, Module._web_frame_count..., since
// Emscripten's build has no Module.ccall)
int g_frame = 0;

// Whether a frame landed: a pixel read back isn't black. Read in the frame,
// on the thread with the WebGL context (a worker's, in the proxy build).
int g_pixel_nonzero = 0;

// How many times the display has seen X pressed (keyPressed: once a press)
int g_x_presses = 0;

// Whether the page's keys hold a pad button this frame, and which
int g_pad_active = 0;
std::uint32_t g_pad_held = 0;

// Whether a file saved to the app's folder (Emscripten's in-memory file
// system) read back unchanged
int g_storage_ok = 0;

// How many MidiInput messages MidiListenerPadd has heard
int g_midi_messages = 0;

// Whether the on-screen keyboard finished, and what was typed on it
int g_onscreen_done = 0;
std::string g_onscreen_text;

// How many frames ImGui drew, and the last one's vertex count (> 0 once a
// window laid out)
int g_ui_frames = 0;
int g_ui_vertices = 0;
// How many times the window's button has been clicked, and where it is (its
// middle, in points from the canvas's top-left), for the smoke test to click
int g_ui_clicks = 0;
int g_ui_button_x = 0, g_ui_button_y = 0;

// One frame, in a desktop's order: the input, ImGui's frame, the scene and
// its overlay, ImGui's window over them, then the audio
void drawFrame() {
  g_display->pollEvents();
  if (g_display->keyPressed(ScratchPadd::Scene::keyFor('x')))
    ++g_x_presses;
  if (g_ui)
    g_ui->newFrame();

  Camera camera;
  Environment environment;
  environment.background = Colour::fromUnit(0.1f, 0.2f, 0.8f);
  g_renderer->beginFrame(camera, environment);

  const ScratchPadd::Input::Gamepad pad = readPlatformPad();
  g_pad_active = (pad.kind != Kind::None) ? 1 : 0;
  g_pad_held = pad.held;
  g_renderer->overlay().text(10, 10, "WebGL 2", {});
  char padLine[64];
  std::snprintf(padLine, sizeof(padLine), "pad active=%d  held=%u", g_pad_active, g_pad_held);
  g_renderer->overlay().text(10, 32, padLine, {});

  if (g_ui) {
    ImGui::SetNextWindowPos(ImVec2(10, 60), ImGuiCond_Always);
    ImGui::Begin("ScratchPadd web", nullptr, ImGuiWindowFlags_NoMove);
    ImGui::Text("on the web");
    if (ImGui::Button("Click"))
      ++g_ui_clicks;
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    g_ui_button_x = static_cast<int>((min.x + max.x) / 2);
    g_ui_button_y = static_cast<int>((min.y + max.y) / 2);
    ImGui::End();
  }

  g_renderer->endFrame();

  if (!g_pixel_nonzero) {
    GLubyte px[4] = {0, 0, 0, 0};
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    g_pixel_nonzero = (px[0] || px[1] || px[2]) ? 1 : 0;
  }

  // (ImGui rendered in endFrame, through the Display's drawLast)
  if (g_ui) {
    g_ui_vertices = ImGui::GetDrawData() ? ImGui::GetDrawData()->TotalVtxCount : 0;
    ++g_ui_frames;
  }
  ++g_frame;

  // The web has no sound device yet: a block is mixed each frame and dropped
  if (g_audio_output) {
    static std::vector<float> audioBuffer(2 * 256);
    g_audio_output->render(audioBuffer.data(), 256);
    g_engine->update();
  }
}

// A frame's job. Each one queues the next, which runs on the next pass(), so
// the page draws one frame each requestAnimationFrame.
struct FrameJob {};

// Sets up what the frames use (once, in starting()), then draws a frame for
// each FrameJob
class FramePadd : public ScratchPadd::Base {
public:
  FramePadd(ScratchPadd::System *system) : Base(system) {
    receive<FrameJob>([this](const FrameJob &) {
      drawFrame();
      sendIncludeSender(FrameJob{}); // the next frame, on the next pass()
    });
  }

  void starting() override {
    // (static: the frames run after main() returns, for the page's life)
    static Display display(640, 480, "ScratchPadd web", true);
    if (!display.isOpen()) {
      printf("web: no WebGL 2 context on 'canvas'\n");
      return;
    }
    static Renderer renderer(display); // compiles its shaders as GLSL ES 3.00
    g_renderer = &renderer;
    g_display = &display;

    static ScratchPadd::DebugUi::Ui ui(display);
    g_ui = &ui;

    // A file saved and read back (in memory: it's gone when the page closes)
    {
      using namespace ScratchPadd::Storage;
      const Folders folders = Folders::forApp();
      const std::uint8_t bytes[] = {'h', 'e', 'l', 'l', 'o'};
      std::string error;
      if (saveFile(folders.files + "demo.txt", {bytes, std::size(bytes)}, error)) {
        const std::optional<Bytes> loaded = loadFile(folders.files + "demo.txt");
        g_storage_ok = loaded && loaded->size() == std::size(bytes) &&
                       std::equal(loaded->begin(), loaded->end(), bytes);
      }
    }

    // The audio engine on an OfflineOutput (no sound device on the web yet),
    // playing a note that drawFrame() mixes
    static ScratchPadd::Audio::OfflineOutput audioOutput(48000);
    static ScratchPadd::Audio::Engine audioEngine(audioOutput);
    g_audio_output = &audioOutput;
    g_engine = &audioEngine;
    std::string audioError;
    if (audioEngine.start(audioError)) {
      const std::uint32_t rate = audioEngine.sampleRate();
      const std::vector<float> note = ScratchPadd::Audio::MadeSounds::note(rate);
      audioEngine.loadSamples("preview", note.data(), note.size(), rate, 1);
      audioEngine.play("preview");
    }

    // "Jo" typed on the on-screen keyboard (touches at its keys' middles on a
    // DS's screen; the first letter comes out a capital), then Done
    {
      ScratchPadd::OnScreenKeyboard keyboard;
      keyboard.touch(175, 87, 0.0); // J: row 1, column 6
      keyboard.touch(211, 57, 0.0); // O: row 0, column 8
      keyboard.press(ScratchPadd::OnScreenKeyboard::Key::Done, 0.0);
      g_onscreen_done = keyboard.outcome() == ScratchPadd::OnScreenKeyboard::Outcome::Done;
      g_onscreen_text = keyboard.text();
    }

    sendIncludeSender(FrameJob{}); // the first frame
  }

  std::string name() override { return "FramePadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
};

// Counts the MidiInput messages on the bus, for the smoke test
class MidiListenerPadd : public ScratchPadd::Base {
public:
  MidiListenerPadd(ScratchPadd::System *system) : Base(system) {
    receive<ScratchPadd::MidiInput::MidiInput>(
        [](const ScratchPadd::MidiInput::MidiInput &) { ++g_midi_messages; });
  }
  std::string name() override { return "MidiListenerPadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
};

// The system the page owns, reached by the loop and web_close() after main()
// returns. (Not `system`, which would clash with the C library's system().)
std::unique_ptr<ScratchPadd::System> g_system;

// One tick of the main-thread padds' loop, each requestAnimationFrame
void loopTick() {
  if (g_system)
    g_system->pass();
}

} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE int web_frame_count() { return g_frame; }

// Whether the page's keys hold a pad button
extern "C" EMSCRIPTEN_KEEPALIVE int web_pad_active() { return g_pad_active; }

extern "C" EMSCRIPTEN_KEEPALIVE int web_pixel_nonzero() { return g_pixel_nonzero; }

// Whether this build has threads (--config=proxy) or not (--config=web)
extern "C" EMSCRIPTEN_KEEPALIVE int web_has_threads() { return ScratchPadd::kHasThreads; }

extern "C" EMSCRIPTEN_KEEPALIVE int web_storage_roundtrip() { return g_storage_ok; }

// How many MidiInput messages the page's MIDI has sent on the bus
extern "C" EMSCRIPTEN_KEEPALIVE int web_midi_messages() { return g_midi_messages; }

// How many frames the audio engine has mixed
extern "C" EMSCRIPTEN_KEEPALIVE std::uint32_t web_audio_frames() {
  return g_engine ? g_engine->stats().frames.load() : 0;
}

// Whether any key is down on the page
extern "C" EMSCRIPTEN_KEEPALIVE int web_keyboard() {
  const ScratchPadd::Input::Keyboard keys = ScratchPadd::Input::webSnapshot().keyboard();
  for (const std::uint64_t word : keys.down)
    if (word)
      return 1;
  return 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE int web_onscreen() { return g_onscreen_done; }
extern "C" EMSCRIPTEN_KEEPALIVE const char *web_onscreen_text() {
  return std::data(g_onscreen_text);
}

// The same text a byte at a time (0 past its end): the build doesn't export
// UTF8ToString or the heap, so the smoke test reads it this way
extern "C" EMSCRIPTEN_KEEPALIVE int web_onscreen_byte(int i) {
  if (i < 0 || static_cast<std::size_t>(i) >= g_onscreen_text.size())
    return 0;
  return static_cast<unsigned char>(g_onscreen_text[static_cast<std::size_t>(i)]);
}

extern "C" EMSCRIPTEN_KEEPALIVE int web_ui_frames() { return g_ui_frames; }
extern "C" EMSCRIPTEN_KEEPALIVE int web_ui_vertices() { return g_ui_vertices; }
extern "C" EMSCRIPTEN_KEEPALIVE int web_ui_clicks() { return g_ui_clicks; }
extern "C" EMSCRIPTEN_KEEPALIVE int web_ui_button_x() { return g_ui_button_x; }
extern "C" EMSCRIPTEN_KEEPALIVE int web_ui_button_y() { return g_ui_button_y; }

// How many times the display has seen X pressed: once for each press,
// however long the key is held
extern "C" EMSCRIPTEN_KEEPALIVE int web_x_presses() { return g_x_presses; }

// Shuts the system down, for a page that wants to close it (the smoke test
// just closes the page)
extern "C" EMSCRIPTEN_KEEPALIVE void web_close() {
  if (g_system)
    g_system->shutdown();
}

int main() {
  g_system = ScratchPadd::SystemBuilder<FramePadd, MidiInputPadd, MidiListenerPadd>();
  g_system->instantiate();
  g_system->startWorkers();

  // A frame rate of 0: requestAnimationFrame's, which runs on after main()
  // returns
  emscripten_set_main_loop(loopTick, 0, 1);
  return 0;
}
