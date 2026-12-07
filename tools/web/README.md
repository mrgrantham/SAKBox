# Web smoke harness

Drives the web demo (`//projects/scratchpadd/demo:web-wasm`, ScratchPadd on the
web: see its README's "On the web") in a headless browser and checks what it
reports: frames and a pixel drawn, the pad and keyboard, a key pressed once, a
click reaching ImGui, a file round-tripped, audio mixed, a MIDI device plugged in
after the start (a stand-in Web MIDI) and its note on the bus, the on-screen
keyboard, and whether the build has threads.

## The two builds

| | `--config=web` | `--config=proxy` |
| --- | --- | --- |
| Where `main()` and the main-thread padds run | the page's thread | a worker (`PROXY_TO_PTHREAD`) that owns the canvas |
| Threads | none: every padd on the page's thread, `repeat()` from `pass()` | yes (`-pthread`): a padd can have its own |
| Headers it needs | none | COOP/COEP (`serve.py` sends them) |

Both are run by the smoke test (below). `.bazelrc`'s `test:proxy` sets
`SAKBOX_WEB_THREADS=1`, so the test expects threads in that build and none in
the other; the demo's `static_assert` checks the same when it compiles.

This is the web equivalent of [`../vm_check`](../vm_check/): a harness that
drives an external tool (here, headless Chromium) and asserts on its result. It
is **not hermetic** -- node, the headless Chromium and the Playwright module live
outside Bazel's sandbox -- so it is tagged `manual` (kept out of `//...` sweeps)
and **skips, not fails, when that infra is absent.**

## Requirements

- **To build:** nothing to install. `MODULE.bazel` takes `emsdk` from the Bazel Central Registry, and Bazel downloads Emscripten's prebuilt binaries (Linux and macOS, x86-64 and ARM64; Windows x86-64 only), the Python its `emcc` runs on (rules_python's) and Node.js (rules_nodejs') the first time a web program is built. A desktop, DS or 3DS build never fetches them.
- **`--config=web`:** the web's programs (`web_binary` in `web.bzl`: `//tools/web:hello-web-wasm`, `//projects/scratchpadd/scene/webgl:smoke-wasm`, `//projects/scratchpadd/demo:web-wasm`) build only with it, so `bazel build //...` and `bazel test //...` skip them; `bazel build --config=web //...` builds them with everything else. Code that differs on the web selects on `@platforms//os:emscripten`.
- **To run the smoke test:** Node.js, the `playwright` npm module (found through `NODE_PATH`) and a Chromium: Playwright's own, or Google Chrome through `SAKBOX_BROWSER`. Without them the test skips.

## Your own emsdk

To build the web with an emsdk checkout of your own (another version, or one you've changed), point Bazel at its Bazel module in `.bazelrc.user` at the top of the repo, which `.bazelrc` reads if it's there and git ignores:

```
common --override_module=emsdk=/path/to/emsdk/bazel
common --lockfile_mode=off
```

The second line keeps Bazel from writing your module into the shared `MODULE.bazel.lock`.

## Entry points

```sh
# 1. Build the web target.
bazel build //projects/scratchpadd/demo:web-wasm --config=web

# 2. See the demo: stage the build next to the launcher and serve it over
#    HTTP + COOP/COEP, printing the URL to open in a browser.
bazel run //tools/web:serve --config=web
#    (by hand: SAKBOX_SERVE_PORT=8000 bash tools/web/serve.sh)
#
#    To stop it: press Ctrl-C in the terminal running it (prints "SERVE:
#    stopping…"). If you lost that terminal, `pkill -f serve.py` (or
#    `lsof -ti:8000 | xargs kill`). A second serve on a busy port prints a
#    clean "port is busy" message instead of a traceback.

# 3. Assert a frame drew, in a headless browser (here with Google Chrome, and
#    Playwright installed in a folder of your own: npm install playwright):
bazel test //tools/web:web_smoke --config=web \
    --test_env=SAKBOX_NODE=$(which node) \
    --test_env=NODE_PATH=/path/to/that/folder/node_modules \
    "--test_env=SAKBOX_BROWSER=/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
#    and the build with threads: the same with --config=proxy
#    (by hand, after step 1: SAKBOX_NODE=... NODE_PATH=... SAKBOX_BROWSER=... bash tools/web/web_smoke.sh,
#    with SAKBOX_WEB_THREADS=1 for a proxy build)
```

With `SAKBOX_BROWSER` unset, the harness uses Playwright's own bundled Chromium.
Without the node/Playwright toolchain, `web_smoke` prints a skip banner and exits
0 (Bazel has no separate skip status; the `manual` tag keeps it out of sweeps).

## Why COOP/COEP and HTTP, not file://

The proxy build runs the WebGL context and the render loop on a worker
(`PROXY_TO_PTHREAD`), which needs a `SharedArrayBuffer`; that only exists in a
cross-origin-isolated page. `serve.py` sets `Cross-Origin-Opener-Policy` +
`Cross-Origin-Embedder-Policy` on every response. The default build runs on the
page's main thread and doesn't need them, but one server covers both.

## The raw target is not runnable with `bazel run`

```sh
bazel run //projects/scratchpadd/demo:web-wasm   # do not do this
```

A `wasm_cc_binary` emits a data-only `DefaultInfo` (`web.js`, `web.wasm`, …) with
no executable, so Bazel has nothing to exec -- `bazel run` of the raw target fails
with "Not executable". Use `bazel run //tools/web:serve` instead: it stages the
build and starts the HTTP server.

## Files

| File | Role |
| --- | --- |
| `demo/web/main.cpp` | the web demo (in `projects/scratchpadd/demo/web/`), and the C exports the smoke test reads. |
| `web_smoke.sh` | the `web_smoke` test wrapper: locates the build, skips when infra is absent, else runs the harness. |
| `serve.sh` | the `serve` launcher: stage + serve + print the URL. |
| `run_smoke.py` | stages the build next to the launcher, serves it, drives `smoke.js`. |
| `smoke.js` | Playwright: load the page, drive its input and read the demo's exports. |
| `serve.py` | the HTTP + COOP/COEP server. |
| `launcher.html` | the hand-written page (`Module = {canvas: ...}`; loads `web.js`), whose key and pointer handlers feed the program's input, and whose Web MIDI handlers its MIDI. |
| `web.bzl` | `web_binary`, a web program and the files its page loads, built only with `--config=web`; `WEBGL2_LINKOPTS`, Emscripten's settings for a program that draws. |
| `hello.cc` | a trivial target proving the emscripten toolchain compiles for wasm. |
