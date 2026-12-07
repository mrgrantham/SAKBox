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
drives an external tool (here, a headless Chrome or Chromium) and asserts on its
result. Node and Playwright come through Bazel, but the browser is the machine's,
so it is **not hermetic**: it is tagged `manual` (kept out of `//...` sweeps)
and **skips, not fails, when there's no browser.**

## Requirements

- **To build:** nothing to install. `MODULE.bazel` takes `emsdk` from the Bazel Central Registry, and Bazel downloads Emscripten's prebuilt binaries (Linux and macOS, x86-64 and ARM64; Windows x86-64 only), the Python its `emcc` runs on (rules_python's) and Node.js (rules_nodejs') the first time a web program is built. A desktop, DS or 3DS build never fetches them.
- **`--config=web`:** the web's programs (`web_binary` in `web.bzl`: `//tools/web:hello-web-wasm`, `//projects/scratchpadd/scene/webgl:smoke-wasm`, `//projects/scratchpadd/demo:web-wasm`) build only with it, so `bazel build //...` and `bazel test //...` skip them; `bazel build --config=web //...` builds them with everything else. Code that differs on the web selects on `@platforms//os:emscripten`.
- **To run the smoke test:** Google Chrome, Chromium or Microsoft Edge installed where they usually are, and nothing else to set up. Node.js is rules_nodejs' (the one the emsdk module uses for Emscripten), and Playwright is `playwright-core` (Playwright without its browsers), pinned in `pnpm-lock.yaml` and fetched by aspect's rules_js, both the first time the test is built. `run_smoke.py` looks for the browser in these places, and uses the first it finds:
  - **macOS:** Google Chrome, Chromium, then Microsoft Edge in `/Applications`.
  - **Linux:** `google-chrome`, `google-chrome-stable`, `chromium`, `chromium-browser`, `chrome-headless-shell` (Chrome for Testing's headless browser, which the Ubuntu VM's setup installs: Google Chrome has no Linux ARM64 build), then `microsoft-edge`, on the `PATH` or in `/usr/local/bin` or `/usr/bin`.
  - **Windows:** Google Chrome, then Microsoft Edge (which Windows has), in `C:\Program Files` and `C:\Program Files (x86)`.

  `--test_env=SAKBOX_BROWSER=/path/to/its/program` names another. Without a browser the test prints `WEB SMOKE: SKIPPED` and passes.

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

# 3. Assert a frame drew, in a headless browser (the machine's Chrome or Chromium)
bazel test //tools/web:web_smoke --config=web
#    and the build with threads:
bazel test //tools/web:web_smoke --config=proxy
#    (smoke.js alone, on a page served as in step 2:
#    bazel run //tools/web:smoke -- http://127.0.0.1:8000/launcher.html /path/to/the/browser)
```

Without a browser, `web_smoke` prints a skip banner and exits 0 (Bazel has no
separate skip status; the `manual` tag keeps it out of sweeps).

## The npm packages

`package.json` names the one package the test needs, `playwright-core`, at an
exact version, and `pnpm-lock.yaml` pins it (and would pin anything it depended
on); `pnpm-workspace.yaml` says no package runs an install script, as rules_js
asks. `MODULE.bazel` reads the lockfile (rules_js' `npm_translate_lock`), and
`BUILD` links the packages as `:node_modules/NAME`. To change the version, edit
`package.json` and remake the lockfile with rules_js' own pnpm:

```sh
bazel run -- @pnpm//:pnpm --dir $PWD/tools/web install --lockfile-only
```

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
| `web_smoke.sh` | the `web_smoke` test wrapper: locates the build and runs the harness. |
| `serve.sh` | the `serve` launcher: stage + serve + print the URL. |
| `run_smoke.py` | finds the browser (skips without one), stages the build next to the launcher, serves it, drives `smoke.js`. |
| `smoke.js` | Playwright (`:smoke`, on Bazel's Node): load the page, drive its input and read the demo's exports. |
| `package.json`, `pnpm-lock.yaml`, `pnpm-workspace.yaml` | the npm packages `smoke.js` needs, pinned (above). |
| `serve.py` | the HTTP + COOP/COEP server. |
| `launcher.html` | the hand-written page (`Module = {canvas: ...}`; loads `web.js`), whose key and pointer handlers feed the program's input, and whose Web MIDI handlers its MIDI. |
| `web.bzl` | `web_binary`, a web program and the files its page loads, built only with `--config=web`; `WEBGL2_LINKOPTS`, Emscripten's settings for a program that draws. |
| `hello.cc` | a trivial target proving the emscripten toolchain compiles for wasm. |
