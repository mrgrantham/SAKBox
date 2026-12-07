# ScratchPadd on the web

ScratchPadd's demo runs in a browser: compiled to WebAssembly with Emscripten, drawing with WebGL 2. This page is what's true now; how it got here (the investigation, the plan and its corrections) is in [web-scratchpad-history.md](web-scratchpad-history.md), and the choices made are in [the decisions](../decisions.md).

## What runs

The web demo ([`projects/scratchpadd/demo/web/main.cpp`](../../projects/scratchpadd/demo/web/main.cpp)) is a `System` the page owns:

- **The loop:** the page calls `startWorkers()` once and `pass()` each `requestAnimationFrame`, as `start()` would block the page's loop ([Lifecycle](../../projects/scratchpadd/README.md#lifecycle)). Padds run on the page's thread (`Runs::OnMainThread`).
- **The scene:** `scene/webgl`, the OpenGL backend's renderer on a WebGL 2 context ([`scene/DESIGN.md`](../../projects/scratchpadd/scene/DESIGN.md) lists what WebGL 2 lacks).
- **ImGui:** the debug UI's windows over the scene, with the page's mouse and keys.
- **Input:** the page's key and pointer events, through the input's web snapshot (`:web_input`): the pad, the Display's keys, presses and cursor.
- **MIDI:** `MidiInputPadd` with the web's port; the page hands it messages (`webMidiEvent`) and they go out on the bus.
- **Storage:** files saved and loaded in Emscripten's in-memory file system.
- **Audio:** the engine mixing on an `OfflineOutput` (not played).

## How to build and check it

```bash
bazel build //projects/scratchpadd/demo:web-wasm --config=web
bazel run //tools/web:serve --config=web     # serves it; open the URL it prints
bazel test //tools/web:web_smoke --config=web --test_env=...   # see tools/web/README.md
```

- **`--config=web`** builds the web's programs; without it they're skipped. Code that differs on the web selects on `@platforms//os:emscripten`.
- **emsdk comes from the Bazel Central Registry,** downloaded the first time a web program is built.
- **The smoke test** loads the demo in a headless Chromium (Playwright) and checks frames, a pixel, input, a key pressed once, a click in ImGui, storage, audio, MIDI on the bus and the on-screen keyboard ([`tools/web`](../../tools/web/README.md)).

## Open questions

- **Sound:** a WebAudio output where the 3DS has its `NdspOutput` would make the mix heard.
- **Threads:** the default build has none, so every padd must run on the page's thread; `--config=proxy` (pthreads, the canvas on a worker) is set up in `.bazelrc`, but no check builds or runs it.
- **Gamepads:** the browser's Gamepad API isn't read, so the pad is only keys.
- **The canvas:** no HiDPI and no resizing.
- **The network:** none, as on a DS; a WebSocket proxy would be the way.
- **Files:** gone when the page closes; Emscripten's IndexedDB file system would keep them.
