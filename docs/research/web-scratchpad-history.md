# A browser build of the ScratchPadd demos: the investigation

> **History.** This is how the web build was investigated, planned and built, kept as it was written, with its corrections and plan steps. What's true now is in [web-scratchpad.md](web-scratchpad.md), and the decisions that came out of it are in [the decisions](../decisions.md).

> **Changed since this was written (2026-12-06), see [the decisions](../decisions.md):** emsdk comes from the Bazel Central Registry, not a local path; the web's `select`s use `@platforms//os:emscripten` (the platform `wasm_cc_binary` builds for) in place of `--define=web=1` and `//tools/web:web`; and the web takes the DS's no-network loop again, so `LoopWeb.cpp`, `SocketsWeb.cpp` and `Loop::pumpOnce` are gone.

A WebAssembly target for the ScratchPadd demos (`//projects/scratchpadd/demo`), so the
editable scratchpad, the scene and the padds run in a browser tab. The toolchain is
Emscripten; the scene gains a **WebGL backend**; threads run as **Emscripten pthreads
(Web Workers)**; the build is wired with **emsdk + a Bazel `cc_toolchain`**; a
**Playwright + bundled-Chromium** smoke test drives the page. First a design, to review
together, before anything is built.

The agreed direction (from the review):

- **Scope** — the full `//projects/scratchpadd/demo` app, as one WebAssembly target.
- **Scene** — a new **WebGL** backend, a *native* one like the scene layer's Metal and
  Vulkan phases (not the desktop GL backend compiled to wasm).
- **Threads** — **Emscripten pthreads** over Web Workers, *not* the single-thread
  `SCRATCHPADD_NO_THREADS` build.
- **Toolchain** — **emsdk** wired into Bazel as a `cc_toolchain`.
- **Smoke test** — **Playwright** with a **bundled Chromium** tab.
- **Native check** — a new target *and* the existing `//projects/scratchpadd/demo`.
- **Branch** — `feat/scratchpadd-web` (off `main`), tools installed locally.

## What's already in the repo

Most of the work is *wiring along a path that already exists*; two pieces are genuinely
new (the Emscripten toolchain and the WebGL backend).

- **The demo** — `projects/scratchpadd/demo/src/main.cpp` builds a
  `SystemBuilder<AboutPadd, ..., DisplayPadd, StoryPadd, AudioPadd, MidiInputPadd, ...>`.
  It is a `cc_binary` with a `macos_application`; its deps are `audio`, `network`,
  `storage`, `basis`, `debug_ui`, `midi_input`, plus `:demo_padds`.
- **The scene's backend model** — `scene/DESIGN.md`: a backend is chosen *at build
  time*, no virtual calls on the draw state; the order is OpenGL → (DS) → Metal →
  Vulkan → 3DS, and `scene/desktop/BUILD` selects one by a `backend` flag
  (`auto|metal|opengl|vulkan`). A WebGL backend is "another backend" in this mold.
- **The GL backend** — `scene/gl/src/Window.cpp`: GLFW 3.3 core, 4× MSAA,
  `glewInit()`, `glfwSwapBuffers()`, `glReadPixels()`. These are the hooks a WebGL
  backend replaces.
- **Input** — `input/BUILD` picks a `Platform*.cpp` by a `select` on
  `@platforms//os` (Windows/Linux/Mac), and `Reader::Reader() : source_(readPlatformPad)`
  is the single indirection point. A `PlatformWeb.cpp` slots in here.
- **The editable scratchpad** — `on_screen_keyboard/OnScreenKeyboard.hpp` is the closest
  thing to an on-screen editor already: `touch(x, y, now)`, `press(Key::Confirm/Back,
  now)`, `outcome() == Done`, `text()`, on a `Buttons::Panel`. On the web it is fed
  from the canvas' click/touch coords and the DOM keyboard.
- **Audio** — `audio/device/src/DeviceOutput.cpp` runs miniaudio's `ma_device` on its
  own audio thread. The audio *core* is web-safe (only `thread_local` + an
  `atomic`); only the *device* layer is platform-specific, and it slots in like a
  console backend does.
- **The target template** — `tools/devkitpro/defs.bzl` is the repo's model for "a new
  platform app target": a pinned toolchain image (by digest) plus a `*_app` rule that
  stages a `:sources` filegroup and "runs" via an emulator. `tools/web/` mirrors it.
- **Capability gating** — `ExpectedCapabilities.hpp` reads a comma list from
  `SAKBOX_EXPECT` and makes a *missing expected* capability fail loudly. A web build
  adds its entry here.

## The toolchain: Emscripten

Emscripten is the obvious choice: the repo already has an Emscripten precedent
(`projects/examples/imgui_sdl2/src/main.cpp` + its `README.md`, with
`#ifdef __EMSCRIPTEN__`, `emscripten_mainloop_stub.h`'s `EMSCRIPTEN_MAINLOOP_BEGIN/END`,
embedded fonts, the filesystem disabled, and a README covering install / serve /
`emrun`); it gives us pthreads, WebGL, and file packaging out of the box; and its
bundled clang is new enough for C++26.

| Concern | Emscripten | Why it fits |
| --- | --- | --- |
| C++26 | Emscripten 7.0.1 (`emsdk` `latest`; LLVM 24 trunk — the 7.0.0 release of 11/06/26 shipped LLVM 23.1.3) accepts `-std=c++26` (rolling alias `-std=c++2c`) | The repo's C++26 compiles; we keep `-std=c++26` and verify the features actually used |
| Threads | **pthreads over Web Workers** + `SharedArrayBuffer` | The user's choice; `#ifdef __EMSCRIPTEN_PTHREADS__` |
| Graphics | **WebGL** via the OpenGL-ES idiom | A new backend, like Metal/Vulkan |
| Files | MEMFS / `--embed-file` / `--preload-file` | Shaders and assets in the bundle or a `.data` sidecar |
| Main loop | `emscripten_set_main_loop` / the main-loop stub | `DisplayPadd` already queues the next frame and waits for the refresh |

## Design

### The WebGL backend — "another backend", in the OpenGL-ES idiom

A new `//projects/scratchpadd/scene/webgl` backend, selected like the desktop
`metal`/`vulkan` ones. Emscripten offers three GL modes; for a *new* backend the
**WebGL-friendly subset of OpenGL ES 2.0/3.0** is the right target (Emscripten's
default, "highly recommended for new code"): each GL ES command maps almost directly to
WebGL 1/2, no emulation. So the WebGL backend speaks the **GL-ES idiom the existing GL
backend already uses** — it is *not* "the desktop GL backend compiled to wasm," and it is
*not* the legacy-GL emulation mode. The flags:

- **WebGL 2 only** (settled) — `-sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2`, no WebGL 1
  fallback, to save code size.
- *Not* `-sFULL_ES3` / `-sLEGACY_GL_EMULATION` — those are the emulation modes for
  existing desktop-GL codebases; the new backend avoids them by construction.

The new backend replaces `Window.cpp`'s hooks (`glfwCreateWindow`,
`glfwMakeContextCurrent`, `glewInit`, `glfwSwapBuffers`, `glReadPixels`) with
Emscripten's context APIs (`emscripten_webgl_create_context`,
`emscripten_webgl_make_context_current`, `emscripten_webgl_init_context_attributes`).
Selection: add `webgl` to the `backend` flag's values in `scene/desktop/BUILD` (a new
config_setting, mirroring `backend_metal`/`backend_vulkan`), and pick it on the web
platform.

### Why WebGL, not WebGPU?

The question is fair: Emscripten *does* support WebGPU, so it was on the table. Two routes,
both under Emscripten:

- **Emdawnwebgpu** — an external Emscripten port that implements a Dawn-like `webgpu.h` C
  API on top of the browser's WebGPU (`#include <webgpu/webgpu_glfw.h>`; link it via
  `--use-port=emdawnwebgpu` — the old `-sUSE_WEBGPU` flag was removed in 4.0.10/4.0.18;
  Chrome's own build example uses it). `emscripten.org/docs/porting/multimedia_and_graphics/
  WebGPU-support.html`, `developer.chrome.com/docs/web-platform/webgpu/build-app`.
- **`juj/wasm_webgpu`** — a 1:1 mapping of the **browser JS** WebGPU API to C (`WGpu*`
  types, `wgpu_*` functions; `#include "lib_webgpu.h"`, compile in `lib_webgpu.cpp` with
  `-std=c++20`, link with `--js-library lib_webgpu.js`); updated to the WebGPU IDL of
  **16 Oct 2026**, with an OffscreenCanvas-over-pthreads path. `github.com/juj/wasm_webgpu`.

WebGL is still the right **v1** backend, and the reason tracks the scene's own history:

- **WebGL is the Emscripten-native landing spot for the *GL backend* we are mirroring.**
  The scene already has an OpenGL backend (`scene/gl`); WebGL is "GL on the web," and the GL
  code maps onto Emscripten's GL bindings almost one-to-one, so the WebGL backend is *little
  new render code* — it replaces `Window.cpp`'s hooks, it does not rewrite the draw state.
- **WebGPU is a *new explicit-API backend* — the web analogue of the scene's *Vulkan*
  phase.** It is a fresh binding (Emdawnwebgpu or `juj/wasm_webgpu`), a new API surface
  (`WGpuDevice`/`wgpu_*`), and WebGPU's browser availability is newer than WebGL 2's. That
  is exactly the "phase 5" the scene layer reserves for a new backend, not the v1 step.

So: **WebGL for v1** (Emscripten-native, mirrors the existing GL backend), and **WebGPU
recorded as a documented future path** — a later "phase 5" of the scene layer, with the
binding (Emdawnwebgpu vs `juj/wasm_webgpu`) chosen then. The threading choice is orthogonal:
`juj/wasm_webgpu`'s OffscreenCanvas-over-pthreads means a WebGPU backend would still render on
a worker, so the `PROXY_TO_PTHREAD` decision below applies either way.

### Threads — Emscripten pthreads over Web Workers

`-pthread` when *compiling and* linking; `#ifdef __EMSCRIPTEN_PTHREADS__` guards the
pthreads code; the pre-existing `SCRATCHPADD_HAS_THREADS=1` path keeps
`SystemImplementation`'s `std::mutex`/`std::condition_variable` working, because
Emscripten gives a real worker per thread. The serving and porting caveats:

- **COOP/COEP headers** — `SharedArrayBuffer` is gated behind the Cross-Origin Opener
  and Embedder Policies, so the page *must* be served with `Cross-Origin-Opener-Policy`
  and `Cross-Origin-Embedder-Policy` headers (no `file://`). This is a hard requirement
  for the smoke test's server too.
- **Pre-create the worker pool** — `pthread_create` must return to the event loop to spin
  up a worker; `-sPTHREAD_POOL_SIZE=navigator.hardwareConcurrency` pre-creates them at
  `preRun` so a `pthread_create`+immediate-join works (it otherwise deadlocks).
- **Keep the main browser thread unblocked** — `pthread_join`/`pthread_cond_wait` on the
  *main browser* thread busy-wait (unresponsive tab, and a deadlock if a worker proxies to
  it). `-sPROXY_TO_PTHREAD` runs `main()` on a worker, leaving the main thread to handle
  events — recommended here, with porting work if the app assumed `main()` on the main
  thread.
- **Hand the GL context to the worker (7.0.1)** — a worker has no DOM, so its WebGL2 context
  is stood up on an **`OffscreenCanvas`**: `-sOFFSCREENCANVASES_TO_PTHREAD=#canvas`
  *transfers* the page's `<canvas>` to the pthread at startup and `-sOFFSCREEN_FRAMEBUFFER=1`
  polyfills explicit swap (`emscripten_webgl_commit_frame`) where the browser lacks native
  OffscreenCanvas. The HTML must declare `Module = { canvas: … }` so the `#canvas` token
  resolves, and the context uses `EMSCRIPTEN_WEBGL_CONTEXT_PROXY_DISALLOW` (the worker owns
  the transferred canvas; proxy-to-main-thread would `getContext` on it and fail). See
  "## Verified on Emscripten 7.0.1".
- No POSIX signals, no `fork()`/join, no thread priorities; `emscripten_num_logical_cores`
  returns `navigator.hardwareConcurrency` even when shared memory is absent.

The single-thread `SCRATCHPADD_NO_THREADS` build is the *fallback*, not the path.

### Input, text, audio, the rest

- **Input** — a new `input/src/PlatformWeb.cpp` defines `readPlatformPad()`, read each frame
  by the existing `Reader` (`Reader::Reader() : source_(readPlatformPad)` routes through the
  free function; `readPlatformPresses` is the `Devices.cpp` default that counts the Reader, so
  the web arm leaves it alone). **The bridge is JS→C, not C→DOM:** emsdk 7.0.1 does *not* ship
  its experimental WebIDL headers (`emscripten/web/KeyboardEvent.h` and kin — neither `-c` nor a
  full link resolves them; `tools/webidl_binder.py` exists but generates nothing on demand here),
  so the DOM cannot be reached from C. Instead the page's keydown/keyup, pointer and gamepad
  handlers (wired in item 8, from the HTML launcher) call `EMSCRIPTEN_KEEPALIVE` C setters
  (`webSetButton`/`webSetStick`/`webSetTouch`/`webSetGamepad`) that write a C-side `Snapshot`,
  and `readPlatformPad()` reads that snapshot back as a `Gamepad`. Wired into `input/BUILD`'s
  `:input` srcs `select` via the `//tools/web:web` arm; the `:platform_mac` `objc_library` dep
  is bypassed with an explicit empty web `deps` arm placed *before* the macos arm.
- **Text (the editable scratchpad)** — feed `OnScreenKeyboard`'s `touch`/`press` from the
  canvas' pointer events and the DOM keyboard; the QWERTY panel needs no new platform
  code.
- **Audio** — the device layer points at a Web-Audio backend (verify miniaudio's
  emscripten build, or a thin `AudioWorklet` backend); the audio core is web-safe as-is.
- **The web-hostile padds** — `NetworkPadd` (a TCP server on ports 5005/5006),
  `storage` (filesystem), and `MidiInputPadd` (RtMidi / coreMIDI) are stubbed for v1 and
  gated behind `SAKBOX_EXPECT` (the smoke test's scene + editor do not need them). The web
  equivalents *do* exist — WebSockets, the File System Access API / IndexedDB, Web MIDI — and
  are "custom backends" to plan for later, not part of v1.

### The Emscripten `cc_toolchain` in Bazel — the one genuinely new piece

Nothing for web exists in `MODULE.bazel` yet (only `cc_configure` → `local_config_cc`,
C++26 pinned via `.bazelrc`'s `per_file_copt` for `projects|tools`). The new piece is an
Emscripten `cc_toolchain`, with a pinned emsdk, registered the way `devkitpro` pins its
image. The precedents:

- `s0l0ist/bazel-emscripten` — a rules_cc toolchain for emscripten.
- `emscripten-core/emsdk/bazel/emscripten_toolchain/toolchain.bzl` — emsdk's own toolchain
  definition.
- `rules_rust` + `emsdk`'s `wasm_cc_binary` (used with `bazel_emscripten`).
- Bazel platform transitions to `wasm32`/`wasi`, and CROSSTOOL / `cc_toolchain_config`
  (`--crosstool_top`, `--cpu=wasm32`, `--host_crosstool_top`).

So: `tools/web/` (an emsdk-pinning extension + a `web_app` rule mirroring
`devkitpro_3ds_app`) emits `.js`/`.wasm` + an HTML shell; the app "runs" by serving it;
`extra_srcs` stages the same `:sources` filegroups `devkitpro` uses.

### The frame loop, packaging, the HTML shell

- **Loop** — `DisplayPadd` already queues the next frame and waits for the refresh, which
  maps onto `emscripten_set_main_loop` / `requestAnimationFrame` (the main-loop stub, as in
  the imgui_sdl2 example).
- **Packaging** — shaders and fonts embedded with `--embed-file` (one self-contained
  bundle, no `.data` sidecar; `--preload-file`/a `.data` archive only for a large asset
  worth streaming); fonts embedded as the imgui_sdl2 example does.
- **Shell** — an HTML page that loads the emitted JS; `PROXY_TO_PTHREAD`/pool at `preRun`,
  and `Module = { canvas: document.getElementById('canvas') }` so the OffscreenCanvas transfer
  (`-sOFFSCREENCANVASES_TO_PTHREAD=#canvas`) resolves.

### The smoke test — Playwright + bundled Chromium

A test that loads the page, asserts the WASM initialised, and types into the editor:

- **Serve, don't `file://`** — COOP/COEP headers are required for pthreads; serve over
  HTTP with those headers.
- **Async init** — instantiate via `WebAssembly.instantiate()` (a promise) and wait for it;
  then trigger the scene through the UI (a key or a click) and observe the canvas /
  `SAKBOX_EXPECT`-gated output.
- **Cross-browser** — bundled Chromium is the first; the same script should run on the
  other bundled engines.

### The native check

The new web target builds and the existing `//projects/scratchpadd/demo` still builds and
runs natively — the web work is additive and must not regress the desktop/3DS/DS builds.

## Risks (after the first review)

- **C++26 spelling** — *settled*: keep `-std=c++26`; Emscripten's clang accepts it directly
  (verified on 7.0.1; `-std=c++2c` is its rolling alias for the same standard — *not* `c++2d`,
  which is C++29, the next standard). Grep showed only C++20 features (`std::span`), so the
  mapping is low-risk.
- **The two new pieces** — the Emscripten `cc_toolchain` and the WebGL backend have no
  in-repo analogue; everything else slots in along an existing path.
- **Pthread deadlock / COOP-COEP** — `PROXY_TO_PTHREAD` + pool, and the test server's
  headers, are mandatory, not optional.
- **miniaudio on emscripten** — *settled*: verify the Web-Audio device layer first; the core
  is web-safe (`thread_local` + an `atomic`), so only the device layer is at stake.
- **Web-hostile padds** — *settled*: stub `NetworkPadd`/`storage`/`MidiInputPadd` now, gated
  by `SAKBOX_EXPECT`; the web equivalents (WebSockets, the File System Access API / IndexedDB,
  Web MIDI) are "custom backends" to plan later.
- **Build size / threading on the web** — *settled*: `-sPROXY_TO_PTHREAD` runs `main()` on a
  worker (see "## Decisions"); the worker pool and the COOP/COEP test server are mandatory, not
  optional.
- **WebGL vs WebGPU** — *settled*: WebGL for v1, WebGPU a documented future path. See
  "## Design → Why WebGL, not WebGPU?".

## Verified on Emscripten 7.0.1 (the de-risk, all green)

Before wiring the build in Bazel, the toolchain and the GL/pthreads mechanics were
de-risked against **Emscripten 7.0.1** (`emsdk` `latest`, LLVM 24 trunk) with a
five-step `em++` driver and a headless-Chromium (Playwright) proof. Every step is green:

- **[1/4]** the *real* config compiles to a browser build — `.js` + `.wasm` + a worker
  marker, with `-std=c++26 -O2 -pthread -sPROXY_TO_PTHREAD=1 -sMIN/MAX_WEBGL_VERSION=2`.
- **[2/4]** a node run of the main-loop path ticks 100 frames cleanly.
- **[3/4]** a 4-thread × 100 000 shared-counter probe sums to 400 000 — the pthread
  mechanics (a real worker per thread + `SharedArrayBuffer`) work.
- **[4/4]** the `PROXY_TO_PTHREAD` browser build is confirmed (main-on-worker + a worker
  spawns).
- **[5/5]** a **non-proxy main-thread** GL-draw build renders to a canvas.
- **Pixel-lands proof** — the non-proxy main-thread build, over HTTP with COOP/COEP in
  headless SwiftShader Chromium, creates a WebGL2 context (handle ≠ 0), runs two
  `requestAnimationFrame` cycles, and reads back **65 536 / 65 536 non-zero pixels** via the
  2D canvas API.
- **PROXY+WebGL proof** — the proxy build, in the same browser, creates the WebGL2 context
  **on the worker** (handle ≠ 0) and the main-on-worker loop ticks frames.

The de-risk surfaced several **Emscripten 7.0.1 API changes** that differ from the older
docs the design above cited. The 7.0.1 spelling (verified against the installed
`src/settings.js` and `cache/sysroot/include`) is authoritative for the build:

- **WebGL version** — WebGL 2 is `-sMAX_WEBGL_VERSION=2` (+ `-sMIN_WEBGL_VERSION=2`);
  `-sUSE_WEBGL`/`-sUSE_WEBGL2` are removed/deprecated.
- **Pthreads** — enabled with the compiler flag **`-pthread`** (not `-sUSE_PTHREADS`, gone);
  `PROXY` is `-sPROXY_TO_PTHREAD=1`; `PTHREAD_POOL_SIZE` exists.
- **Runtime exit** — `-sFORCE_MAIN_EXIT_RUNTIME` is gone; the setting is `EXIT_RUNTIME`
  (default 0).
- **Main loop** — `emscripten_set_main_loop(func, fps, simulate_infinite_loop)` is
  **3-arg** (the 4th `max_iterations` is gone); cap a node run with
  `emscripten_cancel_main_loop()` inside the loop.
- **`<emscripten/pthread.h>` is gone** — under `-pthread` the standard `<pthread.h>` provides
  `pthread_create`/`pthread_join`/etc.; the legacy `emscripten_pthread_*` wrappers are removed.
- **WebGL context API moved** — the header is now **`<emscripten/html5_webgl.h>`** (was
  `<emscripten/webgl.h>`); the attributes struct is **`EmscriptenWebGLContextAttributes`**
  (was `EMSCRIPTEN_WEBGL_CONTEXT_ATTRIBUTES`); **`emscripten_get_element_by_id` is gone** —
  `emscripten_webgl_create_context(const char* target, …)` takes the **element-id string**
  (e.g. `"canvas"`) directly.
- **No auto-context** — 7.0.1 does **not** create the WebGL context for you the way older
  releases did; the caller must do `emscripten_webgl_init_context_attributes` →
  `emscripten_webgl_create_context("canvas", &attrs)` →
  `emscripten_webgl_make_context_current(ctx)`. This is the same create/make-current seam the
  deliverable's `WindowBackend` stands up in place of GLFW+GLEW.
- **`-sWEBGL_PRESERVE_DRAWING_BUFFER` is gone** — use `-sGL_TESTING=1` (forces
  `preserveDrawingBuffer`) and/or `attrs.preserveDrawingBuffer = 1`. Emscripten's own
  `glReadPixels` readback is flaky under headless SwiftShader, so read the canvas back via
  the 2D API (`drawImage` + `getImageData`) instead.
- **Module init is async** — the generated `.js` awaits WASM instantiation and then auto-runs
  `main()`; there is no synchronous `Module.ccall`. Poll raw C exports
  (`Module._smoke_frame_count()`) until they are populated.

### PROXY + WebGL: the worker *owns* the GL context via OffscreenCanvas (corrects Q3)

The design above settled Q3 to `PROXY_TO_PTHREAD` on the basis that a worker "has no WebGL
context," so the canvas and rAF must stay on the main thread. **Emscripten 7.0.1 changes
this** — and the de-risk proved the new mechanism works:

- With **`-sOFFSCREENCANVASES_TO_PTHREAD=#canvas`**, Emscripten **transfers** the page's
  `<canvas>` to the pthread as an **`OffscreenCanvas`** at startup (the HTML must declare
  `Module = { canvas: document.getElementById('canvas') }` so the `#canvas` token resolves),
  and with **`-sOFFSCREEN_FRAMEBUFFER=1`** it polyfills explicit GL swap
  (`emscripten_webgl_commit_frame`) where the browser lacks native OffscreenCanvas.
- So the **worker stands up its WebGL2 context directly** on the transferred OffscreenCanvas
  (verified: `WebGL2 context created` with a non-zero handle, loop ticking), with
  `attrs.proxyContextToMainThread = EMSCRIPTEN_WEBGL_CONTEXT_PROXY_DISALLOW` — **not**
  `ALWAYS` (that path tries `getContext` on the already-transferred `HTMLCanvasElement` and
  fails). The "WebGL context handed to the worker" seam the deliverable relies on *is* the
  OffscreenCanvas transfer itself.
- Because the worker owns the OffscreenCanvas, the main thread can no longer `drawImage` it;
  the **pixel-lands** assertion is therefore split: a **non-proxy main-thread** build proves a
  pixel lands (2D-API readback), while the **proxy** build proves main-on-worker + a
  worker-owned GL context + a ticking loop.
- The `OffscreenCanvas` path is no longer "the future path with WebGPU" — it is the natural
  Emscripten 7.0.1 mechanism and is the **v1** for a GL backend. The earlier "canvas and rAF
  stay on the main thread" framing was the pre-7.0.1 assumption; the verified reality is the
  worker-owned OffscreenCanvas. The `PROXY_TO_PTHREAD` decision is unchanged; only the
  *mechanism* for handing the context over is corrected.

### Switching item-6 to PROXY: the main-thread v1 → worker-GL delta (assessment, no code change)

Q3 is settled to `PROXY_TO_PTHREAD` and the mechanism is the OffscreenCanvas transfer (above),
but **the v1 that is built on this branch is the *main-thread* variant** — `main()` and the
loop on the main thread, the GL context made on the main thread, the pixel read back on the
main thread. This subsection is the read-only assessment of *the gap between the decision and
what was built*, and the exact recipe to flip the branch's web build from main-thread to
worker-owns-GL. **No code is changed here; the `:web`/`:web-wasm` targets and the PR's sources
stay as-is.**

**Finding 1 — the PROXY plumbing is wired but unused.** `.bazelrc` already declares a
`build:proxy` config (L128–131):

```
build:proxy --config=web
build:proxy --copt=-pthread --linkopt=-pthread
build:proxy --linkopt=-sPROXY_TO_PTHREAD=1
build:proxy --linkopt='-sOFFSCREENCANVASES_TO_PTHREAD=#canvas' --linkopt=-sOFFSCREEN_FRAMEBUFFER=1
```

But **no BUILD target consumes it** — `:web`/`:web-wasm` (`demo/BUILD` L11–37) build with
`--config=web` only, i.e. the main-thread path. So the switch is "point a target at
`build:proxy`", not "invent the flags": the recipe is already pinned in the repo.
`tools/web/launcher.html` L23 already declares `Module = { canvas: … }`, which is *required* by
PROXY (the `#canvas` token that `OFFSCREENCANVASES_TO_PTHREAD` resolves) and *harmless* on the
main thread — so the launcher needs no change.

**Finding 2 — the two source deltas are both trivial.**
- **`scene/webgl/src/Window.cpp` `attach()` (L29–41) needs *no behavior change*.** It creates
  the context with `EmscriptenWebGLContextAttributes attrs; … emscripten_webgl_create_context("canvas", &attrs)`
  and sets only `majorVersion`/`minorVersion`/`preserveDrawingBuffer`/`antialias` — **it never
  sets `proxyContextToMainThread`**, so that field defaults to `0`
  = `EMSCRIPTEN_WEBGL_CONTEXT_PROXY_DISALLOW` (the enum in Emscripten's
  `struct_info_generated.json`: `FALLBACK`=1, `ALWAYS`=2, so `DISALLOW`=0). DISALLOW is
  exactly the worker-owns-GL choice: on a pthread, Emscripten proxies rendering *back to the
  main thread* only when `proxyContextToMainThread == ALWAYS`, or `== FALLBACK` *with no canvas
  present* (`libhtml5_webgl.js` L111–112); with a transferred OffscreenCanvas the worker's
  `canvas` is present, so DISALLOW (and even FALLBACK) make the worker create its GL context
  **directly on the OffscreenCanvas**. The only change is to make DISALLOW *explicit* so a
  future main-thread-context build can't accidentally set `ALWAYS` — a one-liner, no behavior
  delta.
- **`demo/web/main.cpp` `web_pixel_nonzero()` (L96–100) must stop using `glReadPixels`.**
  Under PROXY the GL context lives on the *worker*, so a worker-side
  `glReadPixels(0, 0, 1, 1, …, px)` reads the drawing buffer into the **worker's** heap — the
  main thread can't see `px`, and whatever crosses back has to be marshalled. It is also the
  flaky-under-headless-SwiftShader path the doc already warns about (L303–304). The 2D-API
  readback the doc names at L326–329 is the fix: the worker calls
  `canvas.transferToImageBitmap()` (native OffscreenCanvas) or `emscripten_webgl_commit_frame()`
  into an offscreen FBO (`OFFSCREEN_FRAMEBUFFER`), posts the bitmap to the main thread, and the
  main thread's 2D context does `drawImage` + `getImageData(0, 0, 1, 1)` to report "a frame
  drew". This is a rewrite of one function, not an architecture change.

**Finding 3 — the one real caveat: the worker's loop is a timer, not rAF.** On the main thread,
`emscripten_set_main_loop(drawFrame, 0, 1)` (`main.cpp` L119) uses fps 0 → the compositor's
`requestAnimationFrame` (a real per-frame sync — the "smooth path" `main.cpp`'s own comment
calls it). On a Web Worker there is **no `globalThis.requestAnimationFrame`**, so Emscripten
falls back to `MainLoop.fakeRequestAnimationFrame` (`libeventloop.js` L297–316): a `setTimeout`
loop pinned to ~60 Hz (`1000/60`), a **fixed-timer approximation, not compositor-synced**. So
under PROXY, "a ticking loop" means a 60 Hz timer, not vsync-paced framing. For a smoke that
just needs the loop to tick and a pixel to land, this is fine; for vsync-paced rendering it is
a (recoverable — a real rAF can be driven from the main thread and `postMessage`-pumped into
the worker) degradation. This is the one place PROXY *costs* something the main-thread variant
did not; it is the trade the "main thread stays free" win buys.

**The assertion split, made concrete.** Because the pixel lives in the worker's OffscreenCanvas
(not a DOM canvas the smoke can read) once PROXY is on, the "a pixel landed" assertion (which
the main-thread `web_pixel_nonzero` proves) **cannot be asserted the same way on the PROXY
build** — it becomes "main-on-worker + a worker-owned GL context (non-zero handle) + a ticking
loop", i.e. the split L326–329 already describes. The two build variants are complementary
proofs:

| | main-thread (the v1 built) | PROXY (the decision, the switch) |
| --- | --- | --- |
| `main()` / loop on | main thread, real rAF | worker, `setTimeout` ~60 Hz |
| GL context owned by | main thread | worker, on the transferred OffscreenCanvas |
| `web_pixel_nonzero` | `glReadPixels` (flaky) *or* 2D-API readback | 2D-API readback via `transferToImageBitmap`+`drawImage` (the only option) |
| proves | a frame drew (a pixel is non-black) | worker-owns-GL + ticking loop; main thread free |
| `build` config | `--config=web` | `--config=proxy` (already wired, L128–131) |

**Recommendation.** Keep the main-thread variant as the **v1 smoke** — it is the cheapest proof
that *a frame drew* and it needs no `-pthread`/`PROXY_TO_PTHREAD` (no COOP/COEP
`SharedArrayBuffer` dependency, which the main-thread proof does not exercise). Treat PROXY as
the **v2**, gated behind the already-wired `build:proxy`: flipping a target to it is a config
change plus the two source deltas above (one explicit in `Window.cpp`, one rewrite in
`main.cpp`'s readback). PROXY's payoff — the main thread free, and the *worker-owns-the-loop*
shape that the un-stub Network/Storage/Midi loops need (a blocking `poll()`/`std::thread` loop
can only run off the main thread) — is exactly what makes the worker-GL design coherent for the
full `kSystem` port. So the branch's main-thread v1 and the settled PROXY decision are not in
tension: v1 is the cheapest thing that proves the render path end-to-end today, and PROXY is
the next step, already half-built (`build:proxy` + the OffscreenCanvas-aware `Window.cpp`),
waiting on the readback rewrite.

## Phased plan

1. The Emscripten `cc_toolchain` + a hello-world WASM that loads in a browser tab.
2. The WebGL backend behind `scene/`, a `--config=webgl` (or platform transition) to pick
   it, drawing the scene to a canvas.
3. `PlatformWeb.cpp` + `OnScreenKeyboard` for input and the editable field.
4. The device audio backend; stub the web-hostile padds; gate on `SAKBOX_EXPECT`.
5. The `web_app` rule (HTML shell + `requestAnimationFrame` loop) and the Playwright smoke
   test; serve with COOP/COEP.
6. The native check (new target + existing `//projects/scratchpadd/demo`).

## Sources

Emscripten (the toolchain, fetched live):

- OpenGL / WebGL support — three modes; the WebGL-friendly subset of OpenGL ES 2.0/3.0 is
  the default and "highly recommended for new code"; `-sMAX_WEBGL_VERSION=2` for WebGL 2;
  `-sFULL_ES3`/`-sFULL_ES2`/`-sLEGACY_GL_EMULATION` are the emulation modes the new backend
  avoids. `emscripten.org/docs/porting/multimedia_and_graphics/OpenGL-support.html`.
- WebGPU — Emscripten supports it via **Emdawnwebgpu** (a Dawn-like `webgpu.h` C API on the
  browser's WebGPU; `#include <webgpu/webgpu_glfw.h>`, linked via `--use-port=emdawnwebgpu` —
  the old `-sUSE_WEBGPU` was removed in 4.0.10/4.0.18; Chrome's build example uses it) or
  **`juj/wasm_webgpu`** (a 1:1 browser-API binding: `#include "lib_webgpu.h"`,
  `--js-library lib_webgpu.js`, `-std=c++20`, updated to the WebGPU IDL of 16 Oct 2026, with
  an OffscreenCanvas-over-pthreads path). `emscripten.org/docs/porting/multimedia_and_graphics/
  WebGPU-support.html`, `developer.chrome.com/docs/web-platform/webgpu/build-app`,
  `github.com/juj/wasm_webgpu`.
- Pthreads — `-pthread` to compile *and* link; `#ifdef __EMSCRIPTEN_PTHREADS__`;
  `SharedArrayBuffer` behind COOP/COEP; `-sPTHREAD_POOL_SIZE=navigator.hardwareConcurrency`
  pre-creates workers; `-sPROXY_TO_PTHREAD` runs `main()` on a worker; `pthread_join`/
  `pthread_cond_wait` on the main thread deadlock. `emscripten.org/docs/porting/pthreads.html`.
- Web Workers + `SharedArrayBuffer` for threads — `web.dev/articles/webassembly-threads`.
- File packaging — MEMFS, a `.data` sidecar, `--embed-file`, `--preload-file`.
  `emscripten.org/docs/porting/files/packaging_files.html`,
  `.../file_systems_overview.html`.
- Emscripten's clang accepts `-std=c++26` (rolling alias `-std=c++2c`;
  `-std=c++2d` is C++29, the next standard, not a C++26 fallback). The 7.0.0 release
  (11/06/26) shipped LLVM 23.1.3; `emsdk` `latest` is 7.0.1, running LLVM 24 trunk; both
  accept the spelling (verified by building `std::span` under `-std=c++26`).
  `github.com/emscripten-core/emscripten/blob/main/ChangeLog.md`,
  `github.com/llvm/llvm-project/blob/llvmorg-23.1.3/clang/lib/Driver/ToolChains/Clang.cpp`
  (standard-name table), `clang.llvm.org/cxx_status.html`.
- Playwright testing of WASM — async init via `WebAssembly.instantiate()`, trigger through
  the UI, observe the canvas, cross-browser. `helpmetest.com/blog/testing-wasm-browser-playwright`.
- Backend swapped by the compiler/platform, not the app — `kenura.krag.lk/posts/imgui-wasm-vulkan`.

Emscripten + Bazel:

- `s0l0ist/bazel-emscripten`; `emscripten-core/emsdk/bazel/emscripten_toolchain/toolchain.bzl`;
  `rules_rust` + `emsdk`'s `wasm_cc_binary`; Bazel platform transitions to `wasm32`/`wasi`;
  CROSSTOOL / `cc_toolchain_config` (`--crosstool_top`, `--cpu=wasm32`,
  `--host_crosstool_top`).

In the repo:

- The Emscripten precedent — `projects/examples/imgui_sdl2/src/main.cpp` + `README.md`
  (`#ifdef __EMSCRIPTEN__`, `emscripten_mainloop_stub.h`, `EMSCRIPTEN_MAINLOOP_BEGIN/END`,
  embedded fonts, filesystem disabled, install/serve/`emrun`).
- The scene's backend model — `projects/scratchpadd/scene/DESIGN.md`,
  `scene/desktop/BUILD` (the `backend` flag + config_settings), `scene/gl/src/Window.cpp`
  (the GL hooks the WebGL backend replaces).
- The target template — `tools/devkitpro/defs.bzl` (a pinned image + a `*_app` rule that
  stages `:sources` and runs via an emulator).
- Input — `projects/scratchpadd/input/BUILD` (`select` on `@platforms//os`),
  `input/src/Reader.cpp` (`Reader::Reader() : source_(readPlatformPad)`).
- The editable scratchpad — `on_screen_keyboard/include/ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp`
  (`touch`/`press`/`outcome`/`text`).
- Audio — `audio/device/src/DeviceOutput.cpp` (miniaudio's `ma_device`); the audio core is
  web-safe.
- The demo and its padds — `projects/scratchpadd/demo/src/main.cpp`, `demo/BUILD`;
  `debug_ui/include/DisplayPadd.hpp` (the frame-queue-and-wait-for-refresh loop).
- Capability gating — `expected_capabilities/include/ExpectedCapabilities/ExpectedCapabilities.hpp`
  (`SAKBOX_EXPECT`).
- The threading model — `basis/include/ScratchPadd/Threads.hpp`
  (`SCRATCHPADD_HAS_THREADS`/`Runs`/`SCRATCHPADD_NO_THREADS`),
  `basis/include/ScratchPadd/SystemImplementation.hpp` (the `mutex`/`condition_variable`/
  `WakeSignal` that keep working under Emscripten pthreads).

## Decisions

The eight questions from the first review, with where they landed. All eight are settled; the
last — where `main()` runs — was closed by the 10am review to `PROXY_TO_PTHREAD`.

- **C++26** (Q1) — keep `-std=c++26`. Emscripten's clang accepts `-std=c++26` directly
  (verified on 7.0.1, `emsdk` `latest`, running LLVM 24 trunk; the 7.0.0 release of 11/06/26
  shipped LLVM 23.1.3). `-std=c++2c` is its rolling alias for the same standard, while
  `-std=c++2d` is C++29 (the next standard) and is *not* a fallback. Grep found only C++20
  features (`std::span`); no coroutines or `c++26`-only features, so the mapping is low-risk.
- **WebGL 2 only** (Q2) — `-sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2`, no WebGL 1 fallback,
  to save code size.
- **Thread main** (Q3) — *settled*: `PROXY_TO_PTHREAD`. `main()` runs on a Web Worker; the
  WebGL context is handed to the worker via an **OffscreenCanvas transfer**
  (`-sOFFSCREENCANVASES_TO_PTHREAD=#canvas`, verified on 7.0.1 — the worker owns the context
  and ticks the loop; see "## Verified on Emscripten 7.0.1").
- **Audio** (Q4) — verify miniaudio's emscripten/Web-Audio device layer first; the audio core
  is web-safe (`thread_local` + an `atomic`), so only the device layer is at stake. A thin
  `AudioWorklet` backend is the fallback — Emscripten 4.0.23+ loads its code via
  `-sENVIRONMENT=worklet` (no separate `-sAUDIO_WORKLET`/shared-memory flag). **Resolved on v2 (`950ad925`):** miniaudio compiles for Emscripten but `__EMSCRIPTEN__` forces `MA_NO_DEVICE_IO`, so the device layer is *unavailable* — the web uses the header-only `OfflineOutput` instead of an `AudioWorklet` (see the reconciliation in the un-stubbing section).
- **Web-hostile padds** (Q5) — stub `NetworkPadd`, `storage`, `MidiInputPadd` now, gated by
  `SAKBOX_EXPECT`; the web equivalents exist (WebSockets, the File System Access API /
  IndexedDB, Web MIDI) and are "custom backends" to plan for later, not part of v1.
- **emsdk + Bazel** (Q6) — emsdk pinned **by digest** (the `devkitpro` model), wrapped by
  `s0l0ist/bazel-emscripten` (a `rules_cc` Emscripten toolchain).
- **Assets** (Q7) — shaders and fonts embedded with `--embed-file` (one self-contained
  bundle, no `.data` sidecar); `--preload-file`/a `.data` archive only if an asset is large
  enough to warrant streaming.
- **Smoke test** (Q8) — all three: the WASM initialises, a frame draws to the canvas, and a
  keystroke reaches `OnScreenKeyboard`.
- **WebGL vs WebGPU** — *settled*: WebGL for v1 (Emscripten-native, mirrors the existing GL
  backend); WebGPU a documented future path. See "## Design → Why WebGL, not WebGPU?".

### Where `main()` runs — settled to `PROXY_TO_PTHREAD` (Q3)

`PROXY_TO_PTHREAD` runs `main()` on a **Web Worker**. The original concern was that a worker
has **no DOM and no WebGL context** — so the canvas and rAF must live on the main thread and
be handed over. **Emscripten 7.0.1 resolves this with OffscreenCanvas**, and the de-risk
proved it: with `-sOFFSCREENCANVASES_TO_PTHREAD=#canvas` the page's `<canvas>` is
**transferred to the worker as an `OffscreenCanvas`** at startup, and the worker stands up its
WebGL2 context directly on it (verified: context created on the worker, loop ticking). The
"WebGL context handed to the worker" seam *is* that transfer — no proxy-to-main-thread
(`EMSCRIPTEN_WEBGL_CONTEXT_PROXY_DISALLOW`, not `ALWAYS`), and the main browser thread stays
free to pump events. Benefit: the same as the main-thread context — the main thread never
busy-waits.

The alternative is a **main-thread main with non-blocking sync**: keep `main()` on the main
thread (so it can touch the DOM/GL context directly) and replace the blocking
`pthread_join`/`pthread_cond_wait` with non-blocking `try_lock`/poll, so the main thread
never busy-waits. Cost: `DisplayPadd`'s queue-and-wait-for-refresh loop is rewritten to be
poll-driven — more invasive to the demo's shape.

| | `PROXY_TO_PTHREAD` (main on a worker) | main-thread main, non-blocking |
| --- | --- | --- |
| `main()` touches DOM / GL context? | No — the canvas is *transferred* to the worker as an OffscreenCanvas; the worker owns the GL context and ticks the loop | Yes — `main()` is on the main thread |
| Frame loop | unchanged (queue-and-wait); present signalled to the main thread | rewritten poll-driven |
| Main-thread safety | free; never busy-waits | safe only while sync stays non-blocking |
| Invasiveness to the demo | low | higher (the loop changes shape) |

`PROXY_TO_PTHREAD` won: `main()` runs on a worker; the `<canvas>` is transferred to it as an
OffscreenCanvas and the worker owns the WebGL2 context and the loop. The OffscreenCanvas
mechanism is the verified Emscripten 7.0.1 path for *all* backends (GL and the future WebGPU),
so it is the v1, not a future variant.

## Build-out (on `feat/scratchpadd-web`, the full 8-item renderer port active)

The minimal proof is built and the smoke is green; the full renderer port is underway. The
sequence: **minimal WebGL proof → rAF polish + Bazel smoke/serve wiring → serve-UX hardening
→ the full 8-item renderer port (active)**. Each item is additive and the
native `//projects/scratchpadd/demo:demo` is rebuilt after each chunk.

**The seam, settled (Option a): a self-contained web display layer, reached by Pimpl-ing
`Display`.** `Scene::Display`'s two GLFW-only private members (`GLFWwindow *window_`,
`bool glfwStarted_`) move behind `struct Impl; std::unique_ptr<Impl> impl_`; the public
interface (including `glfw()`) is **unchanged**, and the GLFW vs web implementations are two
translation units the build selects between. The new **`//projects/scratchpadd/scene/webgl`**
is the **fourth backend** alongside `gl`/`metal`/`vulkan` — a native one in the GL-ES idiom
(*not* the desktop GL backend recompiled to wasm): its display layer stands up the GL context
on an OffscreenCanvas (`emscripten_webgl_create_context`/`make_context_current`/
`emscripten_webgl_commit_frame`), its `Renderer::Backend` mirrors `gl/src/Renderer.cpp`
(the 777-line GL-ES draw logic, reused as-is), and its `Window.cpp` replaces the four
`WindowBackend` hooks (`kName`/`beforeGlfwStarts`/`hint`/`attach`/`show`). The web `Ui` avoids
`ImGui`'s GLFW backend (the three existing `debug_ui` ImGui backends each call
`display.glfw()`); a fourth `:ui_web` is added. `scene/desktop:desktop`/`:window` gain a web
arm selecting `scene/webgl`.

**A web `config_setting` is new infrastructure (done).** `@platforms//os` has no web value and
`build:web` keys the Emscripten toolchain only via
`--incompatible_enable_cc_toolchain_resolution` (the `wasm_cc_binary` transition), so a
`--define`/`config_setting` that says "this is a web build" must be added. It is
`config_setting(name="web", define_values={"web":"1"}, visibility=["//visibility:public"])` in
`tools/web/BUILD` (`config_setting` is a built-in in Bazel 9 — no `load`), with `build:web` in
`.bazelrc` setting `--define=web=1`. It is the shared arm for both the input select (item 7) and
the scene backend select (item 5): `input/BUILD`'s `:input` srcs select on
`@platforms//os` with Mac as a separate `objc_library` dep, so a web arm adds a new
`src/PlatformWeb.cpp` (the JS→C bridge above) and an explicit empty web `deps` arm neutralises
the Mac `:platform_mac` dep. **Verified:** a throwaway `cc_binary` with a `defines` `select` +
`cquery --output=build` reads `WEB_PROBE=0` (native default arm) and `WEB_PROBE=1` under
`--config=web`/`--config=proxy`; `:input --config=web` compiles `PlatformWeb.cpp` into
`libinput.a` (native does not), and `:platform_mac` is *not* pulled on web. Native `demo:demo`,
`:input` and its 4 tests stay green.

**Native tests stay green (verified this session).** All five `:demo`/basis tests pass
native: `DisplayPadd_test`, `StoryPadd_test`, `MidiInputPadd_test`, `StoragePadd_test`,
`AudioPadd_test`. `Renderer_opengl_test` / `Renderer_metal_test` *fail*, but it is **not a
regression** -- they fail identically on unmodified `origin/main` (a pre-existing headless
GL/Metal limitation); the web branch verifies the web path via `:smoke-wasm`/`:web-wasm`
instead.

**The 8 items (all additive):**

1. `SAKBOX_EXPECT` is a **test-only** gate (`ExpectedCapabilities.hpp`:
   `expected(cap)` reads a comma-list from the env; `SKIP_OR_FAIL_WITHOUT` → `GTEST_SKIP`/
   `GTEST_FAIL`). It is *not* a runtime padd gate, so the three web-hostile padds must instead
   **compile and link inert** (no `@rtmidi`/sockets/disk) on web, because `demo/src/main.cpp`
   builds a **fixed** `kSystem` pack — web omits the env var.
2. The three web-hostile padds, stubbed on web: **2a** `NetworkPadd`'s real socket loop;
   **2b** `StoragePadd`'s `Runs::WhenIdle` disk writes; **2c** `MidiInputPadd` (drop
   `@rtmidi`, stub `RtMidiIn`).
3. **`DebugLog::Session`'s dual sink, neutralised on web (done).** `debug_log/src/session/
   Session.cpp`'s six `#if !defined(__NDS__)`-family guards gained `&& !defined(__EMSCRIPTEN__)`
   (the `LogBufferSink`/`Network/*` includes, `Platform`'s `LogBuffer buffer` +
   `StreamService stream`, the serve/port `#elif` and block, the destructor's `stream` removal,
   and `freeLogPort`'s `&& !defined(__3DS__)`→`&& !defined(__EMSCRIPTEN__)`). On web
   `Session` behaves like the DS (file + terminal only, no network); native is byte-for-byte
   unchanged (`!defined(__EMSCRIPTEN__)` is true natively). Native `demo:demo` rebuilt `Session.
   cpp` cleanly and is up-to-date.
4. The demo entry — the same `main.cpp`/`kSystem` pack built by `wasm_cc_binary`:
   `argv[0]`→the data base URL (`DataDepRetriever::ConfigureDependencies`); signals→
   `emscripten_set_main_loop`/`EXIT_RUNTIME`; `fluidr3` embedded via `--embed-file`;
   `@backward` `SignalHandling` dropped (already commented out in `main.cpp`).
5. The scene backend — `scene/desktop/BUILD`'s `backend` flag + a `webgl` `config_setting` + a
   `:desktop`/`:window` arm → `scene/webgl` (per the seam above).
6. The render loop — `DisplayPadd::drawFrame`'s `push([this]{drawFrame();})` →
   `emscripten_set_main_loop` (the worker-owned OffscreenCanvas stands up its context).
    **Done (the rAF-driven `Scene::Renderer`).** The seam is in `SystemImplementation`: `start()`
    splits into `prepareAndStartWorkers()` (the `rememberMainThread` ->
    `prepareWrapper`/`runIfIndependentThread`/`notifyStarted` start half) and a
    `runMainThreadPadds()` loop, each iteration a `runMainThreadPass()` --
    `seen = generation()` -> `runIfMainThread()` each main-thread padd ->
    `waitForChange(seen, stopRequested_)` -- so the worker-owned OffscreenCanvas stands up its
    context and ticks; native `start()` calls the same helpers in sequence (byte-identical).
    **The full `kSystem`/`DisplayPadd` cannot run on the web yet** -- `debug_ui`/`DisplayPadd`
    link `imgui_backend_glfw` (each ImGui backend calls `display.glfw()`) and `AudioPadd` is
    CoreAudio (web-hostile); the web `Ui` is the **4th `:ui_web` (ImGui without GLFW), deferred
    to item 8**. So item 6's deliverable is the rAF loop drawing the web-ready `Scene::Renderer`
    (item 5) directly: `demo/web/main.cpp` drives `Scene::Renderer` off
    `emscripten_set_main_loop(drawFrame, 0, 1)` (fps 0 = rAF), `beginFrame` ->
    `overlay().text` -> `endFrame` per frame, with `Display`+`Renderer` `static` so they outlive
    `main` (the rAF loop runs *after* `main` returns; `EXIT_RUNTIME=0`). The web smoke asserts
    `frames>0 && pixel===1` -- 3 frames advanced, a pixel landed. The full `DisplayPadd`/`kSystem`
    plugs in once `:ui_web` lands (item 8).
7. The input — **done.** the web `config_setting` + `input/src/PlatformWeb.cpp` (the JS→C
   bridge above: `EMSCRIPTEN_KEEPALIVE` `webSetButton`/`webSetStick`/`webSetTouch`/`webSetGamepad`
   setters writing a C-side `Snapshot`, read back as a `Gamepad`), wired into `input/BUILD`'s
   `:input` srcs `select` via the `//tools/web:web` arm, with an explicit empty web `deps` arm
   bypassing `:platform_mac`.
8. `OnScreenKeyboard` — the *driven* end of the smoke: feed `touch`/`press` from canvas
   pointer + DOM keyboard.

**Done this branch:** the minimal WebGL proof (build + smoke green); rAF polish (fps 0 = rAF,
~60 fps, the full-canvas quad cycling color); the Bazel smoke + serve wiring
(`//tools/web:web_smoke`, `//tools/web:serve`, `tags=["manual","web"]`); the serve-UX
hardening (the `find_web_dir`/`RES` self-heal in `serve.sh`/`web_smoke.sh`); item 3
(`Session` dual sink neutralised on web); item 1 (`SAKBOX_EXPECT`, a test-only build no-op); item 2 (the three web-hostile padds stubbed on web -- `NetworkPadd`/`StoragePadd`/`MidiInputPadd`); item 3 (`Session` dual sink neutralised on web); item 4 (the demo entry built by `wasm_cc_binary`, `demo/web/main.cpp`); item 5 (the `scene/webgl` GL-ES backend sharing the GL renderer, the Pimpl `Display` seam, the GLSL-ES shaders, the four `#if !defined(__EMSCRIPTEN__)` guards and the `antialias` context attr for `GL_MULTISAMPLE`); item 6 (the render loop off `emscripten_set_main_loop`, the `SystemImplementation` seam, the rAF-driven `Scene::Renderer`); and item 7 (the web `config_setting` +
`input/src/PlatformWeb.cpp`, the JS→C bridge — emsdk 7.0.1 ships no WebIDL headers, so the DOM
reaches C via `EMSCRIPTEN_KEEPALIVE` setters, not the other way). The remaining item is **8** (`OnScreenKeyboard` -- the *driven* end of the smoke: feed `touch`/`press` from canvas pointer + DOM keyboard; the 4th `:ui_web` ImGui-without-GLFW backend that unblocks the full `DisplayPadd`/`kSystem` on the web), built incrementally in dependency order -- input, scene backend and loop done, then the padd stubs, `SAKBOX_EXPECT`, the entry wiring, the main loop and `OnScreenKeyboard` -- verifying the native
`demo:demo` after each.

**Checkpoint policy:** each component is committed to `feat/scratchpadd-web` when it is seen
as done, with the native `//projects/scratchpadd/demo:demo` kept green at every commit.
(`xcode-select` now points at `/Applications/Xcode.app` (Xcode 27.2), so a native build works
without a `DEVELOPER_DIR` workaround.)

## Un-stubbing the web-hostile padds — done on v2 (was deferred; the reconciliation below records what landed, the plan text below it is the original design)

For v1 the three web-hostile padds are stubbed (item 2), because their native backends can't run
in a browser tab. Each has a web equivalent, and the user wants the paths recorded so they are not
lost. The design below is concrete: the seam each un-stub reuses, the web backend that replaces
its native one, the header define that selects it, the `//tools/web:web` Bazel arm, and the
`EMSCRIPTEN_KEEPALIVE` C exports where the browser and C++ must cross. All three follow the seam
already in place on this branch: a platform TU selected by `//tools/web:web`, gated by a
`SCRATCHPADD_HAS_*`-style header define (the `SCRATCHPADD_HAS_NETWORK` pattern, `Sockets.hpp`
L18-25), with the web TU's JS↔C bridge written as `EMSCRIPTEN_KEEPALIVE extern "C"` functions (the
item-7 `webSet*` pattern, `input/src/PlatformWeb.cpp`).

**Done on v2 (`feat/scratchpadd-web-v2`): all four, not stubs.** The smoke (`//tools/web:web_smoke`) now asserts each padd *runs* on the web, not a stub (`web_storage_roundtrip`, `web_midi_received`, `web_net_started`, `web_audio_frames`, alongside `web_pad_active` / `web_pixel_nonzero`). v2 refined the plan below in three places; the plan text keeps the *why* (each padd's web-hostility) and the *seam* it reuses — still accurate as history:

- **Network — item 3, `f59806e2`.** Landed *cooperative*, not the pthread option: a new `network/src/LoopWeb.cpp` whose `start()` spawns no thread and whose `pumpOnce()` is one non-blocking pass the page's frame loop calls, plus `network/src/SocketsWeb.cpp` (the proxy's `Socket` surface — `listenTcp` / `connectTcp` / `finishConnecting` / `accept` / `send` / `receive` / `wouldBlock` / `wakeUdp` / `port`). `//tools/web:web` swaps *both* `Loop.cpp`→`LoopWeb.cpp` and `Sockets.cpp`→`SocketsWeb.cpp` via `select()`; `Services.cpp` is shared, gated on `SCRATCHPADD_WEB_NETWORK`. The plan's "run on a pthread" option was *not* taken: a blocking `poll()` on a worker is still a blocking wait, so the cooperative pump removes `std::thread` / `std::condition_variable` / blocking `poll` from the page entirely — the model the plan's own "integrate with the JS event loop" option named.
- **Storage — item 1, `2b8326d3`.** Landed as the cheapest un-stub the plan predicted: the file API (`saveFile` / `loadFile`, plain C stdio) is backed by Emscripten's `FS`, so the padd's own `saveFile` / `loadFile` run on the web with **no `StorageWeb.cpp` and no web `storage/BUILD` arm** — just `Folders::forApp`'s `__EMSCRIPTEN__` root (MEMFS `/`, *not* the planned IDBFS mount). IDBFS (durable across reloads) is noted in the code as a *follow-on*; the in-run round-trip on MEMFS is the proof. The plan's IDBFS `syncfs` path was *not* taken for v2.
- **MIDI — item 2, `e606b520`.** Landed as the `WebMidiIn` the plan sketched, via a new `midi_input/src/MidiInputWeb.cpp` and the `SCRATCHPADD_WEB_MIDI` gate — but the bridge is `webMidiEvent(std::uint8_t status, std::uint8_t data1, std::uint8_t data2)` *by value* (the `MIDIInput`'s `MIDIMessageEvent.data` is exactly 3 bytes for the notes the smoke feeds), not the plan's `webMidiEvent(name, bytes, len)` byte-buffer form; a static `receivedCount()` is the observable (there's no running `System` on the web to forward onto).
- **Audio — item 4, `950ad925`.** Landed as the header-only `OfflineOutput` the plan's 3DS `NdspOutput` model already implied — *not* a Web Audio API / `AudioWorklet` device layer. miniaudio 0.11.25 compiles for Emscripten, but `__EMSCRIPTEN__` forces `MA_NO_THREADING` → `MA_NO_DEVICE_IO`, so the device layer (`ma_device` playback) is *unavailable* on the web; only `audio_core` (the `Engine` / `Mixer` / voices, which use miniaudio for *decoding*, not device I/O) is web-safe. `MixingAudioPadd`'s `PlatformAudioOutput` seam gates on the **`__EMSCRIPTEN__` compiler macro** (→ `OfflineOutput`, unlike Network/MIDI's build defines) and the page's main loop renders a block each frame; the proof is `web_audio_frames` reading `MixerStats.frames` — audio *rendered*, not "the engine exists".

### The one thing that is deeper than sockets: `Loop`'s thread and its blocking `poll()`

The network un-stub is not really about sockets. Emscripten's full-POSIX-sockets-over-WebSocket-
proxy (`emscripten.org/docs/porting/networking.html#full-posix-sockets-over-websocket-proxy-
server`) supplies the entire POSIX socket API in the browser, so `Sockets.cpp` would link whole
(its body, L3-370, is `#if SCRATCHPADD_HAS_NETWORK`-gated with no else-stub; the no-network stubs
live in `Loop.cpp` L319-333). The real web-hostility is `Network::Loop` itself, which the proxy
does *not* supply:

- `Loop::start()` (`Loop.cpp` L47) does `thread_ = std::thread([this] { run(); })` — the I/O loop
  runs on its *own* thread. Emscripten's main-thread libc++ is built *without* threads
  (`_LIBCPP_HAS_NO_THREADS`), so `SCRATCHPADD_HAS_THREADS` is 0 on the main thread (`Threads.hpp`
  L22-27) and `std::thread` does not link there. The loop only compiles under Emscripten *pthreads*
  (`-pthread`, Web Workers), where `std::thread`/`std::mutex`/`std::condition_variable` come from
  the worker's libc++.
- `run()` (`Loop.cpp` L171-315) is a `while (!stopping_)` loop that blocks in `waitForAny(...)`
  (L215) — a `poll()`/`select()`/`WSAPoll` — with a 1000 ms (or `kWithoutWaker`) timeout, then
  accepts, receives and sends. Emscripten's socket proxy has no blocking `poll()`: the browser's
  event loop owns the sockets, and a blocking wait on the main thread would hang the page.
- `Loop::detach()` (`Loop.cpp` L69-85) blocks on a `std::condition_variable` (`letGo_.wait` at
  L82) — a cross-thread join — which again needs a real thread.

So the proxy supplies the socket *API*, but the loop's `std::thread` and blocking `poll()` are the
real web-hostility. Two ways to run it:

- **Run the loop on an Emscripten pthread** (a Web Worker): keep `Loop` whole, compile the web
  build with `-pthread` (so the worker has `std::thread`/`std::mutex`/`std::condition_variable`,
  and `SCRATCHPADD_HAS_THREADS` is 1 *in that worker* — the main thread is still unthreaded), and
  let `run()` block on the worker's proxy sockets. The smallest change: `Loop.cpp` stays as it is;
  only `Network::start()` (the proxy bring-up) and the wake socket (`Socket::wakeUdp`, which needs
  loopback — Emscripten gives one) get a web TU.
- **Integrate the loop with the JS event loop** instead of a thread: a non-blocking pump each
  frame (no blocking `waitForAny`; a `poll()` with a 0 timeout, or the proxy's readiness driven by
  the page). This removes `std::thread`/`std::condition_variable` from the main thread entirely,
  but means `Loop` gets a web variant — a `pumpOnce()` the rAF loop calls — rather than the
  blocking `run()`.

The proxy also bridges only to a real TCP *endpoint on the proxy host*, not the device's own
address: `deviceAddress()` (`Sockets.hpp` L36) and the "others reach this device" model need a
proxy-side mapping (the browser has no routable address), which the design records as an open
question.

### NetworkPadd — full POSIX sockets over a WebSocket proxy

**Seam (already in place):** `SCRATCHPADD_HAS_NETWORK` in `Sockets.hpp` L18-25 is `0` on
`__EMSCRIPTEN__`, the same way `__NDS__` is. `Sockets.cpp` is *fully* gated by it (its body,
L3-370, has no else-stub) and the no-network stubs live in `Loop.cpp` L319-333 (`Attached{}`,
`start`→false "no network on a DS or the web", `stop`/`attach`/`detach`/`states` no-ops). `StreamService`
(text served from a `Read(std::uint64_t &position)` fn; the log's sink is `DebugLog::LogBuffer`)
and `RemoteControlsPadd` (a `LineService` on port 5006, `RemoteControlsPadd.hpp` L24) ride this
seam, so they come back with the un-stub, unchanged.

**Header define:** a web-network flag that makes `SCRATCHPADD_HAS_NETWORK 1` on `__EMSCRIPTEN__`
too, e.g.

```cpp
// Sockets.hpp
#if defined(__EMSCRIPTEN__)
#  if defined(SCRATCHPADD_WEB_NETWORK)
#    define SCRATCHPADD_HAS_NETWORK 1   // (the proxy + pthreads are on)
#  else
#    define SCRATCHPADD_HAS_NETWORK 0   // (default: stubbed, as in v1)
#  endif
#else
#  define SCRATCHPADD_HAS_NETWORK 1
#endif
```

**Web backend:** `network/src/SocketsWeb.cpp`, selected by `//tools/web:web` in place of
`Sockets.cpp`'s POSIX body when `SCRATCHPADD_WEB_NETWORK` is on: it implements the same
`Network::start`/`Socket`/`waitForAny` surface (`Sockets.hpp`) on the proxy. `Network::start`
brings up the proxy (a WebSocket to the proxy server, an `EMSCRIPTEN_KEEPALIVE` JS call to open
it); `Socket` is a proxy handle; `waitForAny` is a non-blocking readiness check (the loop runs on
a pthread, see above). `Loop.cpp`'s POSIX body (L3-317) is reused unchanged; only `Network::start`
and `Socket::wakeUdp` get web TUs.

**Bazel arm:** `network/BUILD` gains a `//tools/web:web` arm: when web-network is on, `srcs` swap
`src/Sockets.cpp` for `src/SocketsWeb.cpp` and add `-DSCRATCHPADD_WEB_NETWORK -pthread` (plus the
proxy's linkopts, and a `data` dependency on the proxy launcher, as `//tools/web:serve` stages the
page).

**Exports:** `EMSCRIPTEN_KEEPALIVE extern "C"` for the proxy bring-up and readiness — a
`webNetStart()` that opens the proxy WebSocket from the page, and a `webNetPump()` if the event-
loop variant is taken. The log's `StreamService` and `RemoteControlsPadd` need no new exports: they
talk to the loop through the unchanged `Service` surface.

**What comes back:** the log's network sink (`DebugLog::Session`'s `StreamService`, item 3) serves
over the network on web again, as on a desktop; `RemoteControlsPadd`'s remote controls reach the
browser through the proxy. `deviceAddress()` and "who reaches this device" need a proxy-side
mapping (open question). **Out of v1 scope.**

### StoragePadd — Emscripten's filesystem (the cheapest un-stub)

Of the three, storage is the cheapest: its threading is *already* handled and its file API is
already backed. The only real work is a root and a durable filesystem.

- **Threading is free.** `StoragePadd::runs()` is gated `#if SCRATCHPADD_HAS_THREADS`
  (`StoragePadd.hpp` L53-55), so on web (threads off on the main thread) it is *absent* and the
  padd runs on `kDefaultRuns` = `OnMainThread` (`Threads.hpp` L63-68). `Sources.cpp`'s
  `std::mutex`-guarded registry (L8-54) compiles on the main thread (a trivial lock). No thread
  change is needed.
- **The file API is free.** `saveFile`/`loadFile` (`Files.cpp` L27-66) are plain C stdio —
  `fopen`/`fwrite`/`fflush`/`fclose`/`fread`/`std::remove`/`std::rename` — and Emscripten's `FS`
  already backs them in the browser. The two `<filesystem>` spots (gated
  `#if !defined(__NDS__) && !defined(__3DS__)`, `Files.cpp` L11-14 / `Folders.cpp` L12-15) —
  `std::filesystem::rename` in `saveFile` (`Files.cpp` L59, "replaces it, everywhere") and
  `create_directories`/`is_directory` in `makeFolder` (`Folders.cpp` L99-100) — compile on web:
  Emscripten's `FS` backs `<filesystem>` on the mount it runs against.
- **The root needs a web default.** `Folders::forApp` (`Folders.cpp` L45-62) takes its root from
  `getenv("HOME")` / `$XDG_DATA_HOME` / `$XDG_STATE_HOME` (the `#else`, L58-60); with no `HOME` on
  web, `environmentOr` falls back to `.` (`Folders.cpp` L32) — an ephemeral MEMFS `/`. The un-stub
  gives web a durable root: an **IndexedDB (IDBFS) mount** (e.g. `/idb/scratchpadd/<app>/`), set
  up once with `FS.mount(IDBFS, …, '/idb')` + `FS.syncfs(true)` behind an `EMSCRIPTEN_KEEPALIVE`
  `webStorageMount()` called from the page, and `Folders::forApp`'s web branch pointed at it.
- **Pick IDBFS, not MEMFS.** `sync()` is `fflush` + `::fsync(::fileno(file))` (`Files.cpp`
  L18-25); `fsync` is unsupported on MEMFS (in-memory, nothing to flush to) but supported on IDBFS,
  which also *persists* across reloads — the File System Access API / IndexedDB the v1 sketch
  named, as the durable equivalent. The `.tmp`-then-`rename` atomicity (`Files.cpp` L35-64) is
  exactly what IDBFS's `syncfs` gives.
- **The `SaveFile` validation is free.** `StoragePadd`'s `..`/leading-`/`/`:` path check
  (`StoragePadd.hpp` L37-44) and the `folders_.files + path` join (L44) are unchanged; the web
  root just sits under them.

**Header define:** storage needs no new define — it is already thread-gated and compiles on web as
a stub that no-ops the file API when there's no root. The un-stub is a *root override*: a
`//tools/web:web` arm that defines the IDBFS mount and points `Folders::forApp` at it. A small
`SCRATCHPADD_WEB_STORAGE` flag could select a `storage/src/StorageWeb.cpp` that sets up the mount;
otherwise `Folders::forApp`'s web branch simply returns the IDBFS path.

**Bazel arm:** `storage/BUILD` gains a `//tools/web:web` arm adding `storage/src/StorageWeb.cpp`
(the IDBFS mount, an `EMSCRIPTEN_KEEPALIVE` `webStorageMount()`), defining the web root, and
linking Emscripten's `IDBFS` mount (a `--pre-js`/launcher that calls `webStorageMount()`). The C
exports are `webStorageMount()` (mount + `syncfs` from the page) and a flush/`syncfs` on
`finishing()`.

**What comes back:** `StoragePadd`'s log and `SaveFile` writes land in the browser's IndexedDB,
durable across reloads, with the same `..`/`/`/`:` validation. **Cheapest of the three; the first
to un-stub.** **Out of v1 scope** (v1 keeps it gated off).

### MidiInputPadd — Web MIDI (a `RtMidi`-shaped feed into the existing message)

**Seam (already in place):** `MidiInputPadd.hpp` is *header-only* (no `src/`); RtMidi is behind
`#if !defined(__EMSCRIPTEN__)` (L11-13, L60-64, L67, L176-180). The web branch (L155-166) already
compiles: `rescan()` reports "no MIDI input on the web (Web MIDI is future work)" once and sets
`ports` to "none". So the padd is *already web-clean*; the un-stub is to *feed it* instead of
reporting the absence.

**The un-stub surface is small.** The native `Port` struct (L67-72) and `rescan`/`open`/`received`
(L74-148) are built on a `RtMidiIn`-shaped interface: `getPortCount()`, `getPortName(i)`,
`openPort(i, …)`, and a callback (`received`, L142-148, which parses the bytes with
`MidiEvent::fromBytes`, L144, and queues a lambda calling `forward`). Web MIDI
(`navigator.requestMIDIAccess()`) exposes the same shape — a list of input ports, by name, and a
`MIDIMessageEvent` stream — so a `WebMidiIn` that mirrors `RtMidiIn`'s small surface drops into the
*exact same* `rescan`/`open`/`received` code.

**Web backend:** a `midi_input/src/MidiInputWeb.cpp` (a new `src/`, selected by `//tools/web:web`
in place of the header's RtMidi block when a web-midi flag is on) providing a `WebMidiIn` with
`getPortCount()`/`getPortName()`/`openPort()` + a callback, bridged from the Web MIDI API through
`EMSCRIPTEN_KEEPALIVE` exports: `webMidiStart()` opens `requestMIDIAccess()` from the page and
registers a `MIDIMessageEvent` listener; the listener hands the bytes to a C `webMidiEvent(name,
bytes, len)` which parses them — `MidiEvent::fromBytes`, as the native `received` does at L144 —
and queues it for the padd. The padd's existing `forward(event, port)` (L168-173) is the sink,
unchanged: it broadcasts `MidiInput{event, port}` and, with `playThrough` on (the default), sends
`PlayMidiEvent` to `AudioPadd`.

**Why a callback bridge, not a poll.** Web MIDI is *event-driven*: `MIDIInput` has no blocking `getMessage()`/queue to pull from -- there is no "connection state" to poll, only a `midimessage` event stream (plus `statechange` when ports appear or disappear). This is exactly what RtMidi hit when its own `__WEB_MIDI_API__` support was merged (thestk/rtmidi PR #212, Nov 2021): the working web build forwards each incoming `midimessage`'s `Uint8Array` to an `extern "C" EMSCRIPTEN_KEEPALIVE` function (via `MAIN_THREAD_*EM_ASM`), the page-to-C direction, not the other way. Our `webMidiEvent(name, bytes, len)` is that same shape -- the page's `midimessage` handler hands the bytes to a C export, which decodes them with `MidiEvent::fromBytes` (as the native `received` does at L144) and queues the event. It also fixes the *proof* shape: a blocking `SystemBuilder<…, MidiInputPadd, …>().start()` cannot drive the web (the page owns the main loop, and `start()` blocks), so -- like storage and input -- MIDI is proven by a free-function bridge the smoke test feeds, not by a running `System`.

**References.** MDN, *Web MIDI API* -- `MIDIAccess` / `MIDIInput` / `MIDIInputMap` / `MIDIMessageEvent`, reached by `navigator.requestMIDIAccess()` (a `Promise<MIDIAccess>`, a secure-context + `midi` Permission-Policy gate); *`MIDIMessageEvent.data`* -- a `Uint8Array` of one MIDI message, the exact payload `webMidiEvent` receives; and the RtMidi `__WEB_MIDI_API__` precedent (thestk/rtmidi PR #212, merge `27b88e8`) for the callback-via-`EMSCRIPTEN_KEEPALIVE` bridge.

**Header define:** `#if !defined(__EMSCRIPTEN__)` already gates RtMidi out on web; the un-stub
flips it to a web-midi flag — `#if defined(SCRATCHPADD_WEB_MIDI)` selects `WebMidiIn`, else the
current no-ports stub (L155-166) stays the default. The `Port`/`rescan`/`open`/`received` body
(L67-148) is shared unchanged — only the `lister_`/`ports_` types (L177-178) and the
`#include <rtmidi/…>` (L11-13) become the `WebMidiIn` include and types.

**Bazel arm:** `midi_input/BUILD` gains a `//tools/web:web` arm adding `src/MidiInputWeb.cpp`,
defining `SCRATCHPADD_WEB_MIDI`, and the `EMSCRIPTEN_KEEPALIVE` exports + a `--pre-js`/launcher
that calls `navigator.requestMIDIAccess()` (a permission prompt, like the input's
`Module._webSetButton`). No `playThrough`/`AudioPadd` change: the message and the `forward` are the
existing ones.

**What comes back:** a browser's MIDI keyboards/controllers drive the same `MidiInput` broadcast
and `playThrough` as a desktop's RtMidi — *if* the AudioPadd backend (still CoreAudio, see below)
is also un-stubbed, since `playThrough` plays through it. **Out of v1 scope.**

### The remaining blocker for the full `kSystem`: AudioPadd's CoreAudio backend

Even with all three un-stubbed, the full `kSystem` (`demo/src/main.cpp`,
`SystemBuilder<…, AudioPadd, MidiInputPadd, …>`) still can't run on web, because `AudioPadd`
(`MixingAudioPadd.hpp`) takes `PlatformAudioOutput = DeviceOutput` on the desktop branch
(`MixingAudioPadd.hpp` L27-33), and `DeviceOutput` (`audio/device/src/DeviceOutput.cpp`) is
miniaudio's `ma_device` (a CoreAudio/ALSA sound device) — web-hostile, like RtMidi. A web audio
backend (the Web Audio API, an `AudioWorklet` or `ScriptProcessor` feeding the same `Renderer`,
bridged via `EMSCRIPTEN_KEEPALIVE`) would replace `DeviceOutput` behind the existing
`PlatformAudioOutput` seam (`#if defined(__3DS__) … #else …`, L27-33) — the *same* seam the 3DS's
`NdspOutput` already uses. That is the last of the four web-hostile padds, and v2 took it: `950ad925` puts the web's `OfflineOutput` behind this same `PlatformAudioOutput` seam (see the reconciliation above), so the full `kSystem`'s four web-hostile padds are all gone. With that, item 8 is now two halves v2 ran on the web. **8a, the keyboard/mouse input seam** — the web's `Display` reads its keys and cursor from the DOM through `readPlatformKeyboard` / `readPlatformMouseButtonDown` (the un-stub: `input/src/PlatformWeb.cpp`'s `webSetKey` / `webSetMouse` feed, and `scene/webgl/src/Display.cpp`'s no longer-stubbed `keyboard` / `keyDown` / `mouseDown` / `cursor`), so a keydown on the page drives a key the scene reads back (`web_keyboard=1`, the input the desktops read from GLFW, here from the DOM); and **8b, the web's OWN input** — `OnScreenKeyboard` (a touch screen's QWERTY the desktops never had), fed from the canvas: `main.cpp` types "Jo" on it and finishes, `web_onscreen=1` and `web_onscreen_text="Jo"`, the padd, not a stub, on the web. Item 9 then ran that backend on the web: the `:ui_web` ImGui-without-GLFW backend that `debug_ui` / `DisplayPadd` need is no longer deferred — `main.cpp` starts the `Ui` off the frame loop (`Ui::newFrame` per frame, a window `Begin/Text/End`, the renderer's `endFrame` presenting it through `Display::present`'s `drawLast`, the same path a desktop's `DisplayPadd` uses), and the smoke asserts the window laid out (`web_ui_vertices > 0`; the font atlas builds on the first `Render`, so the first frame is empty and the window shows from the next), a window the page drew over the scene, not a stub; what remains deferred is the full *blocking* `System::start()` loop. The main-thread rAF loop (item 6) already draws the web-ready `Scene::Renderer`; a running `kSystem` (`SystemBuilder<…>().start()`) still can't drive the web — the page owns the main loop and `start()` blocks, the very reason storage, input, MIDI, network and audio are each proven by a free-function bridge the smoke feeds rather than a running `System`.
