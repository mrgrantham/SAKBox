// main.cpp - the web's entry: a System the page owns -- a single main-thread
// FramePadd, driven off requestAnimationFrame through the same seam the desktops
// run inside start()'s blocking loop (startWorkers() once, pass() each rAF tick,
// stop() + shutdown() on close -- item 12, the collapse). It runs the full
// Scene::Renderer on a WebGL 2 context, the desktop's OpenGL backend's twin: the
// FramePadd opens the web's Display (a WebGL 2 context on the page's "canvas",
// scene/webgl/src/Window.cpp), builds the renderer -- which compiles its three
// shaders as GLSL ES 3.00 (scene/gl/src/GLBackend.hpp, the renderer shared with
// the desktop's OpenGL backend) -- and, each frame, draws: beginFrame (clears it
// to the environment's background, the camera seeing it) and the overlay's text,
// then endFrame (which, through the web's Display::present and
// WindowBackend::show, commits it to the canvas with emscripten_webgl_commit_
// frame). The frame count is exported so the smoke test can read it (it proves
// frames keep being drawn in the browser); a pixel read back proves a frame
// landed. Each frame also reads the DOM-driven pad (the input/src/PlatformWeb.
// cpp snapshot, written by the page's keydown / pointer handlers) and shows it,
// so a keydown on the page drives a button that lands in the scene -- the driven
// end the smoke asserts on (web_pad_active).
#include <MidiInputPadd.hpp>
#include <ScratchPadd/Audio/Engine.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/Output.hpp>
#include <ScratchPadd/DebugUi/DebugUi.hpp>
#include <ScratchPadd/Input/Devices.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>
#include <ScratchPadd/Network/Loop.hpp>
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

namespace {

using ScratchPadd::Input::Kind;
using ScratchPadd::Input::readPlatformPad;
using ScratchPadd::Network::Loop;
using ScratchPadd::Scene::Camera;
using ScratchPadd::Scene::Colour;
using ScratchPadd::Scene::Display;
using ScratchPadd::Scene::Environment;
using ScratchPadd::Scene::Renderer;

// How many frames the main loop has drawn. The smoke test reads it as a raw C
// export (Emscripten 7.0.1 has no Module.ccall, so the JS side calls the
// exported function directly). C linkage gives a clean export name
// (Module._web_frame_count); a C++ name would be mangled (__Z15web_frame_countv).
int g_frame = 0;

// The renderer the loop draws with. It is reached from the loop's tick, which
// Emscripten drives *after* main returns, so the renderer outlives main: a page
// lives until it's closed, and static gives the renderer that lifetime without a
// heap to manage. main binds it; drawFrame draws through it.
Renderer *g_renderer = nullptr;

// The web's network loop the main loop pumps each frame: the web-hostile Loop
// (a std::thread that blocks in poll() on the desktops) runs on the web through
// its cooperative pump (network/src/LoopWeb.cpp's pumpOnce + src/SocketsWeb.cpp's
// proxy surface) -- no thread, no blocking poll. main() starts it and pumps a
// first pass (the proxy isn't up on a smoke run, so it polls nothing and finds no
// peers, as a desktop's loop before its first connection); g_net_started records
// the start, and each frame drawFrame() pumps it -- the page's frame loop owning
// the sockets, the model's point. web_net_started reports it; the loop outlives
// main (a page lives until it's closed), so static gives it that lifetime.
Loop *g_loop = nullptr;
int g_net_started = 0;

// Whether a pad is active this frame, and the buttons the DOM has held: the
// "driven end" of the smoke. The page's keydown / pointer handlers write the
// snapshot (input/src/PlatformWeb.cpp's webSet* setters, reached by name because
// they're extern "C"), and each frame the renderer reads it back as a Gamepad
// (readPlatformPad) and shows it in the overlay. web_pad_active is the C export
// the smoke asserts on: a keydown on the page drives a button, and it lands.
int g_pad_active = 0;
std::uint32_t g_pad_held = 0;

// Whether the app's storage round-tripped this run: a file saved to the web's
// folder (Emscripten's MEMFS, Folders::forApp's __EMSCRIPTEN__ root) and read
// back matched. The cheapest un-stub: the file API (saveFile / loadFile) is plain
// C stdio that Emscripten's FS backs, so the padd runs on the web. web_storage_
// roundtrip is the C export the smoke asserts on.
int g_storage_ok = 0;

// The web's audio engine: the web-hostile DeviceOutput (miniaudio's ma_device
// playback, the desktops) is replaced by the header-only OfflineOutput, driven
// off the page's main loop -- each frame renders a block, as the audio padd's
// offline output does -- so the audio core the padd is built on runs on the web.
// main() starts the engine, loads and plays a synth note (as the padd's starting
// does with its preview note), and each frame drawFrame() renders a block and
// updates the engine; web_audio_frames reads the mixer's frame count, so the
// proof is "audio rendered on the web", not just "the engine exists". The engine
// and output outlive main (a page lives until it's closed), so static gives them
// that lifetime.
ScratchPadd::Audio::Engine *g_engine = nullptr;
ScratchPadd::Audio::OfflineOutput *g_audio_output = nullptr;

// The web's own input, proven on the web (item 8b): the on-screen keyboard's
// result. main() types "Jo" on it -- a touch on J then O, then Done -- and
// g_onscreen_done / g_onscreen_text hold it; web_onscreen / web_onscreen_text
// report it.
int g_onscreen_done = 0;
std::string g_onscreen_text;

// The web's UI, proven on the web (item 9): the ImGui-without-GLFW backend
// (debug_ui's :ui_web, src/ImGuiWeb.cpp -- imgui's opengl3 renderer on the
// page's WebGL 2 context, GLFW's platform half dropped). main() starts a Ui on
// the display, and each frame drawFrame() draws a window over the scene through
// it -- the same path a desktop's DisplayPadd uses to draw its panels over the
// scene. g_ui_frames counts the frames the UI rendered; g_ui_vertices is the
// last frame's vertex count -- a window that laid out produced > 0 (a 0x0
// display would clip it to none). web_ui_frames / web_ui_vertices report them,
// so the proof is "a window rendered on the web", not a stub. The Ui outlives
// main (a page lives until it's closed), so static gives it that lifetime.
ScratchPadd::DebugUi::Ui *g_ui = nullptr;
int g_ui_frames = 0;
int g_ui_vertices = 0;

// One frame: clear to the environment's background and draw the overlay's text,
// then commit it to the canvas. The loop's tick calls this; the renderer's
// endFrame presents it through the web's window (scene/webgl/src/Window.cpp,
// emscripten_webgl_commit_frame).
void drawFrame() {
  // The UI's frame, started first: the web's ImGui (item 9), begun before its
  // window and before the scene, the desktop's order (display.pollEvents, then
  // ui.newFrame, then the windows). The renderer's endFrame presents it over the
  // scene -- Display::present runs the Ui's drawLast last, after the scene.
  if (g_ui)
    g_ui->newFrame();

  Camera camera;
  Environment environment;
  environment.background = Colour::fromUnit(0.1f, 0.2f, 0.8f);
  g_renderer->beginFrame(camera, environment);

  // Read the DOM-driven pad this frame and show it: the input the page drove is
  // observable in the scene, not just that frames draw. The chain is page
  // handler -> webSetButton -> the snapshot -> readPlatformPad() -> here.
  const ScratchPadd::Input::Gamepad pad = readPlatformPad();
  g_pad_active = (pad.kind != Kind::None) ? 1 : 0;
  g_pad_held = pad.held;
  g_renderer->overlay().text(10, 10, "WebGL 2", {});
  char padLine[64];
  std::snprintf(padLine, sizeof(padLine), "pad active=%d  held=%u", g_pad_active, g_pad_held);
  g_renderer->overlay().text(10, 32, padLine, {});

  // A window, drawn over the scene, the same path a desktop's DisplayPadd uses
  // for its panels. A small one -- enough that ImGui lays it out (the web's
  // newFrame set the display size, so it isn't clipped to nothing) and the
  // renderer's endFrame, through Display::present's drawLast, renders it into the
  // scene's WebGL 2 context before the frame commits.
  if (g_ui) {
    ImGui::Begin("ScratchPadd web", nullptr, ImGuiWindowFlags_NoMove);
    ImGui::Text("on the web");
    ImGui::End();
  }

  g_renderer->endFrame();

  // Capture what the UI just rendered: the frame's draw data, built by the window
  // above and finalized by ImGui::Render (run in the Ui's drawLast, in present),
  // so its vertex count is this frame's -- a window that laid out produced > 0.
  if (g_ui) {
    g_ui_vertices = ImGui::GetDrawData() ? ImGui::GetDrawData()->TotalVtxCount : 0;
    ++g_ui_frames;
  }
  ++g_frame;

  // Pump the web's network loop each frame: the cooperative model -- the page's
  // frame loop owns the sockets, so the loop runs with no thread and without a
  // blocking poll (pumpOnce, a single non-blocking pass).
  if (g_loop)
    g_loop->pumpOnce();

  // Render the web's audio each frame: the offline output's job on the web (the
  // desktops and the 3DS play through a device; the web mixes into a buffer, as
  // the padd's OfflineOutput does), so the mixer's frame count climbs and
  // web_audio_frames reports it. The engine's update() collects the voices that
  // finished, as the padd's repeat() does -- the page's frame loop owning the
  // audio work, the cooperative model.
  if (g_audio_output) {
    static std::vector<float> audioBuffer(2 * 256);
    g_audio_output->render(audioBuffer.data(), 256);
    g_engine->update();
  }
}

// The job that keeps the web's main-thread loop going: a frame. The page's
// requestAnimationFrame drives it -- loopTick() calls pass(), and each frame's
// handler re-queues itself with sendIncludeSender, so the loop runs forever, the
// web's model. A job that re-queues itself runs on the NEXT pass() (takeAll
// swaps the live queue out before the work runs), so it's one frame per rAF.
struct FrameJob {};

// The web's one-and-only main-thread padd. Its starting() -- run once, by
// startWorkers() -- does the one-shots main used to do (build the page-lifetime
// statics, the storage round-trip, the MIDI bridge, the network loop, the audio
// engine, the on-screen keyboard) and then queues the first FrameJob; each
// FrameJob handler draws a frame (the free drawFrame, the UI over the scene, the
// loop and the audio pumped) and re-queues itself. This is the web's loop: the
// system the page owns, driven off requestAnimationFrame instead of the blocking
// start() the desktops run -- startWorkers() then pass() each tick, then stop()
// and shutdown() on close, the driven path Driven_test proves the seam runs.
class FramePadd : public ScratchPadd::Base {
public:
  FramePadd(ScratchPadd::System *system) : Base(system) {
    receive<FrameJob>([this](const FrameJob &) {
      drawFrame();
      sendIncludeSender(FrameJob{}); // the next frame, on the next pass()
    });
  }

  void starting() override {
    // The display and the renderer the loop draws with: a page lives until it is
    // closed, and Emscripten drives the loop off requestAnimationFrame, after the
    // system's startWorkers returns -- so static gives them that lifetime, the
    // renderer's ending before the display's.
    static Display display(640, 480, "ScratchPadd web", true);
    if (!display.isOpen()) {
      printf("web: no WebGL 2 context on 'canvas'\n");
      return;
    }
    static Renderer renderer(display);  // compiles its shaders as GLSL ES 3.00
    g_renderer = &renderer;

    // The web's UI, proven on the web (item 9): a Ui -- Dear ImGui on the scene's
    // display, drawn over it, the same path a desktop's DisplayPadd uses to draw
    // its panels -- running on the web through the ImGui-without-GLFW backend
    // (:ui_web, src/ImGuiWeb.cpp). Started after the renderer is bound, so the
    // first frame's window draws over the first scene. It outlives the system, so
    // static gives it that lifetime; its own ~Ui tears down the backend when the
    // page closes.
    static ScratchPadd::DebugUi::Ui ui(display);
    g_ui = &ui;

    // The app's storage round-trip, proven on the web: save a file to the web's
    // folder (Emscripten's MEMFS, Folders::forApp's __EMSCRIPTEN__ root) and read
    // it back, checking the bytes come back unchanged. The file API is plain C
    // stdio that Emscripten's FS backs, so the padd's saveFile / loadFile run on
    // the web -- the cheapest un-stub. Done once here (before the first frame) so
    // the result is set before it draws; web_storage_roundtrip reports it.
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

    // The web's MIDI in, proven on the web: a single synthetic Web MIDI port the
    // bridge (midi_input/src/MidiInputWeb.cpp's webMidiEvent) feeds. It's opened
    // here (before the first frame, so the bridge's active_ gate is set before the
    // smoke feeds a message). The web-hostile MidiInputPadd -- RtMidi on the
    // desktops, a Web MIDI bridge on the web -- is the un-stub: the bridge decodes
    // a message the smoke dispatches and counts it, which web_midi_received
    // reports. The bridge is a standalone counting port -- it's not in the system
    // (its prepare() resolves AudioPadd, which the web has none) and never
    // forwards onto a bus; the count is the observable. The padd outlives the
    // system (a page lives until it's closed, and the bridge fires off the page's
    // loop, after startWorkers returns), so static gives it that lifetime; its
    // system is null, which the web's rescan guards.
    static MidiInputPadd midi(nullptr);
    midi.starting();  // opens the web's port (rescan), setting the bridge's active_

    // The web's network loop, proven on the web: the web-hostile Loop -- a
    // std::thread that blocks in poll() on the desktops -- runs on the web through
    // its cooperative pump, with no thread and no blocking poll (the proxy isn't up
    // on a smoke run, so a pass polls nothing and finds no peers, as a desktop's
    // loop before its first connection). Started and pumped here (before the first
    // frame, so the result is set before it), then pumped each frame by drawFrame
    // (the page's frame loop owns the sockets). web_net_started reports it. The
    // loop outlives the system, so static gives it that lifetime.
    static Loop loop(false);  // no wake socket: the web's loop has none (the frame loop is the wake)
    g_loop = &loop;
    std::string error;
    if (loop.start(error)) {
      loop.pumpOnce();
      g_net_started = 1;
    }

    // The web's audio, proven on the web: the web-hostile DeviceOutput (miniaudio's
    // ma_device playback on the desktops) is replaced by the header-only
    // OfflineOutput (driven off the page's main loop), so the audio core -- the
    // engine the audio padd is built on -- runs on the web. starting() starts it,
    // loads and plays a synth note (as the padd's starting does with its preview
    // note), then each frame drawFrame() renders a block and updates the engine;
    // web_audio_frames reads the mixer's frame count, so the proof is "audio
    // rendered on the web", not a stub. The engine and output outlive the system,
    // so static gives them that lifetime.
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

    // The web's own input, proven on the web: the on-screen keyboard (item 8b),
    // a touch screen's QWERTY the desktops never had -- the input a touch screen
    // feeds, driven here directly so the proof needs no page. It is not
    // web-hostile -- it draws on the scene's CPU-side Canvas / Buttons, which
    // already build for the web -- so the proof is that the web's OWN input, not
    // just the desktop's, runs un-stubbed. Type "Jo" on it: a touch on J then O
    // (the first letter a capital, the next lowercase, as its ctor leaves Shift on
    // for a name's first letter), then Done; the padd's own outcome and text are
    // the observables. The touch's (x, y) are the middles of its keys on a DS's
    // screen -- the very ones its own test drives with.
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

// The system the page owns: a FramePadd driven off requestAnimationFrame, the
// web's model -- no blocking start(). main() builds and starts it (startWorkers,
// start()'s first half), loopTick() drives it each frame (pass, start()'s loop
// body), and web_close tears it down (stop + shutdown, start()'s teardown). It's
// a file-scope global, not main's local, because the page's loop (rAF) and
// web_close reach it after main returns; native's kSystem is main's local because
// its loop runs inside start(), on the same thread that built it. It is
// g_system -- not system -- because the C stdlib's system(const char*) is in
// scope here and would make a bare name ambiguous.
std::unique_ptr<ScratchPadd::System> g_system;

// The page's frame: one tick of the system's main-thread loop, in place of the
// blocking wait start() runs on the desktops. requestAnimationFrame drives it --
// a frame rate of 0 makes Emscripten use the browser's compositor, the smooth
// path -- forever, so the loop keeps running after main returns.
void loopTick() {
  if (g_system)
    g_system->pass();
}

} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE int web_frame_count() { return g_frame; }

// Whether a pad is active now (a button the DOM has held, this frame). The smoke
// dispatches a keydown on the page and asserts this goes to 1: the input the
// page drove reached the scene.
extern "C" EMSCRIPTEN_KEEPALIVE int web_pad_active() { return g_pad_active; }

// Whether a frame landed: read back one pixel of the default framebuffer and
// report whether it's non-black. The renderer's endFrame keeps the drawing
// buffer (preserveDrawingBuffer, scene/webgl/src/Window.cpp), so the last
// committed frame is readable under the headless SwiftShader the smoke test runs
// on (no dependence on the browser's compositing). The smoke test asserts this
// is non-zero, i.e. a frame drew.
extern "C" EMSCRIPTEN_KEEPALIVE int web_pixel_nonzero() {
  GLubyte px[4] = {0, 0, 0, 0};
  glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
  return (px[0] || px[1] || px[2]) ? 1 : 0;
}

// Whether the app's storage round-tripped: a file saved to the web's folder
// (Emscripten's MEMFS, Folders::forApp's __EMSCRIPTEN__ root) and read back
// matched. The cheapest un-stub -- the file API (saveFile / loadFile) is plain C
// stdio that Emscripten's FS backs, so the padd's own saveFile / loadFile run on
// the web. main() runs it once before the loop; the smoke asserts this is 1, so
// the proof is "the padd wrote and read a file in the browser", not just that
// frames draw.
extern "C" EMSCRIPTEN_KEEPALIVE int web_storage_roundtrip() { return g_storage_ok; }

// How many events the web's MIDI bridge has received. The web-hostile MidiInput
// Padd (RtMidi on the desktops) runs on the web through its onmidimessage bridge
// (midi_input/src/MidiInputWeb.cpp): main() opens the web's port, the smoke
// feeds a synthetic note-on (Module._webMidiEvent), and this reports it -- the
// proof the padd, not a stub, runs.
extern "C" EMSCRIPTEN_KEEPALIVE int web_midi_received() {
  return MidiInputPadd::receivedCount();
}

// Whether the web's network loop started and pumped on the web: the web-hostile
// Loop (a std::thread that blocks in poll() on the desktops) ran on the web
// through its cooperative pump -- no thread, no blocking poll -- so the proof the
// network padd, not a stub, runs. main() starts and pumps it; web_net_started
// reports that.
extern "C" EMSCRIPTEN_KEEPALIVE int web_net_started() { return g_net_started; }

// How many frames the web's audio engine has mixed. The web-hostile DeviceOutput
// (miniaudio's ma_device playback on the desktops) is replaced by the header-only
// OfflineOutput, driven off the page's main loop, so the audio core -- the engine
// the audio padd is built on -- runs on the web. main() starts it and plays a
// synth note; each frame drawFrame() renders a block, and this reads the mixer's
// frame count, so the proof is "audio rendered on the web", not a stub.
extern "C" EMSCRIPTEN_KEEPALIVE std::uint32_t web_audio_frames() {
  return g_engine ? g_engine->stats().frames.load() : 0;
}

// The web's keyboard and cursor, proven on the web (item 8a): the desktop's
// keyboard / mouse on the web arrive through the DOM, not GLFW -- the page's
// keydown / pointer handlers write the held state into the input's snapshot
// (webSetKey / webSetMouse, input/src/PlatformWeb.cpp), and readPlatformKeyboard
// / readPlatformMouseButtonDown give the web's Display them back. This reads the
// keys the page drove, so a keydown on the page drives a key the smoke asserts
// on -- the input the page drove reached the scene, un-stubbed.
extern "C" EMSCRIPTEN_KEEPALIVE int web_keyboard() {
  const ScratchPadd::Input::Keyboard keys = ScratchPadd::Input::readPlatformKeyboard();
  for (const std::uint64_t word : keys.down)
    if (word)
      return 1;
  return 0;
}

// The web's own input, proven on the web (item 8b): the on-screen keyboard's
// outcome. The on-screen keyboard -- a touch screen's QWERTY the desktops never
// had -- is not web-hostile: it draws on the scene's CPU-side Canvas / Buttons,
// which already build for the web. So the proof is that the web's OWN input, not
// just the desktop's, runs un-stubbed: main() types "Jo" on it -- a touch on J
// then O, the first letter a capital and the next lowercase, as its ctor leaves
// Shift on for a name's first letter, then Done -- and this reports its outcome
// was Done, the padd, not a stub, ran on the web.
extern "C" EMSCRIPTEN_KEEPALIVE int web_onscreen() { return g_onscreen_done; }

// The text the on-screen keyboard's proof typed (item 8b): "Jo" -- the first
// letter a capital, the next lowercase. The smoke asserts it, so the proof is
// that the web's own input ran and produced its text, not a stub.
extern "C" EMSCRIPTEN_KEEPALIVE const char *web_onscreen_text() {
  return std::data(g_onscreen_text);
}

// The same text, read byte by byte -- the web's read path. Emscripten's build
// restricts its exported runtime methods (UTF8ToString / HEAPU8 are not
// attached to Module, and reading the const char* through one of them would
// abort), but its integer-returning C exports are not restricted, so the smoke
// polls this accessor (0 at the end) and decodes the bytes itself -- the test
// owns its own decoding, the build stays minimal.
extern "C" EMSCRIPTEN_KEEPALIVE int web_onscreen_byte(int i) {
  if (i < 0 || static_cast<std::size_t>(i) >= g_onscreen_text.size())
    return 0;
  return static_cast<unsigned char>(g_onscreen_text[static_cast<std::size_t>(i)]);
}

// The web's UI, proven on the web (item 9): how many frames the UI has rendered
// over the scene, and the last frame's vertex count -- a window that laid out
// produced > 0 (a 0x0 display would clip it to none). The web-hostile piece here
// is GLFW: ImGui's platform backend on the desktops, which the web drops,
// driving the same imgui opengl3 renderer -- the scene's WebGL 2 context --
// without it (:ui_web, src/ImGuiWeb.cpp). main() starts a Ui and drawFrame draws
// a window each frame; the smoke asserts these climb, so the proof is "a window
// rendered on the web", not a stub.
extern "C" EMSCRIPTEN_KEEPALIVE int web_ui_frames() { return g_ui_frames; }
extern "C" EMSCRIPTEN_KEEPALIVE int web_ui_vertices() { return g_ui_vertices; }

// Tear the system the page owns down: start()'s teardown half. stop() marks the
// intent to stop (it would let a blocking loop return; on the web there's no
// blocking loop -- requestAnimationFrame drives it -- so it's the flag a desktop
// sets from its signal handler) and shutdown() does the work: it stops every
// padd (the FramePadd's on_ goes false, so its re-queued frame is discarded, not
// drawn), finishes and cleans up. The smoke closes the page instead of calling
// this; the stop()+shutdown() path off a platform loop is what Driven_test
// proves -- the driven seam startWorkers() / pass() / stop() + shutdown().
extern "C" EMSCRIPTEN_KEEPALIVE void web_close() {
  if (g_system) {
    g_system->stop();
    g_system->shutdown();
  }
}

int main() {
  // Build the system the page owns and start its workers -- startWorkers(), start's
  // first half, the platform-driven half the desktops also call. It prepares and
  // starts every worker, then runs the one main-thread padd's starting() -- the
  // FramePadd's, which builds the page-lifetime statics, runs the storage
  // round-trip, opens the MIDI bridge, starts and pumps the network loop, starts
  // the audio engine and plays a note, types "Jo" on the on-screen keyboard, and
  // queues the first FrameJob. The rest of start() -- the blocking wait -- can't
  // run on the web: the page owns the main loop, so the drain runs off it instead
  // of blocking in it.
  g_system = ScratchPadd::SystemBuilder<FramePadd>();
  g_system->instantiate();
  g_system->startWorkers();

  // The main loop: one tick per rAF. A frame rate of 0 makes Emscripten drive it
  // off requestAnimationFrame (the browser's compositor) -- the smooth path, and
  // why the page's JavaScript can poll between frames -- forever, so it keeps
  // running after main returns. loopTick is the drain: the one FramePadd draws a
  // frame and re-queues itself, one frame per tick, the seam the desktops run
  // inside start()'s blocking loop.
  emscripten_set_main_loop(loopTick, 0, 1);
  return 0;
}
