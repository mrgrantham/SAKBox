# A browser build of the ScratchPadd demos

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
  `-sENVIRONMENT=worklet` (no separate `-sAUDIO_WORKLET`/shared-memory flag).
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

## Future work — un-stubbing the web-hostile padds (deferred, for later)

For v1 the three web-hostile padds are stubbed (item 2a/2b/2c), because their native backends
can't run in a browser tab. Two of them *can* work on the web later, and the user wants the
paths recorded so they are not lost:

- **`NetworkPadd` — Emscripten's full POSIX sockets over a WebSocket proxy.** Emscripten can
  make the POSIX socket API work in the browser by tunneling to a WebSocket proxy
  (`emscripten.org/docs/porting/networking.html#full-posix-sockets-over-websocket-proxy-server`):
  `NetworkPadd`'s existing socket code (`Sockets.cpp`, kept whole) would then run, with the
  proxy bridging the browser to a real TCP endpoint. This would un-stub 2a and let
  `DebugLog::Session`'s log sink serve over the network again on web, as it does on a
  desktop.
- **`StoragePadd` — Emscripten's filesystem.** Emscripten's MEMFS/IndexedDB/`--embed-file`
  layer backs the C standard library's file API in the browser
  (`emscripten.org/docs/porting/files/index.html`), so `StoragePadd`'s file writes (its
  `Runs::WhenIdle` log) could run against a browser-backed filesystem instead of being gated
  off (2b). The File System Access API / IndexedDB would be the durable browser equivalent.

Both are *future* work, not part of the v1 port. `MidiInputPadd` (2c) has a web equivalent
(Web MIDI) that is likewise deferred. For v1 all three stay stubbed, gated by the web
`config_setting` (and, for `NetworkPadd`, by setting `SCRATCHPADD_HAS_NETWORK 0` on web in
`Sockets.hpp`, the same way `__NDS__` already does — so `Loop.cpp`'s no-network else-stub at
L319-333 is taken and the POSIX socket path never compiles).
