# Web smoke harness

Drives the web build (`//projects/scratchpadd/demo:web-wasm`, a WASM/WebGL 2
proof for the SAKBox scratchpad web port) in a real headless browser and asserts
that a frame actually drew on the WebGL 2 canvas.

This is the web equivalent of [`../vm_check`](../vm_check/): a harness that
drives an external tool (here, headless Chromium) and asserts on its result. It
is **not hermetic** -- node, the headless Chromium and the Playwright module live
outside Bazel's sandbox -- so it is tagged `manual` (kept out of `//...` sweeps)
and **skips, not fails, when that infra is absent.**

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

# 3. Assert a frame drew, in a headless browser:
bazel test //tools/web:web_smoke --config=web \
    --test_env=SAKBOX_NODE=/opt/homebrew/bin/node \
    --test_env=NODE_PATH=$HOME/.local/playwright-mcp/node_modules \
    --test_env=SAKBOX_BROWSER=$HOME/Library/Caches/ms-playwright/chromium_headless_shell-1255/chrome-headless-shell-mac-arm64/chrome-headless-shell
```

With `SAKBOX_BROWSER` unset, the harness uses Playwright's own bundled Chromium.
Without the node/Playwright toolchain, `web_smoke` prints a skip banner and exits
0 (Bazel has no separate skip status; the `manual` tag keeps it out of sweeps).

## Why COOP/COEP and HTTP, not file://

The full build runs the WebGL context and the render loop on a worker
(`PROXY_TO_PTHREAD`), which needs a `SharedArrayBuffer`; that only exists in a
cross-origin-isolated page. `serve.py` sets `Cross-Origin-Opener-Policy` +
`Cross-Origin-Embedder-Policy` on every response. The main-thread proof in
`demo/web/main.cpp` does not use the proxy, but one server covers both paths.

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
| `demo/web/main.cpp` | the WebGL 2 proof (in `projects/scratchpadd/demo/web/`). |
| `web_smoke.sh` | the `web_smoke` test wrapper: locates the build, skips when infra is absent, else runs the harness. |
| `serve.sh` | the `serve` launcher: stage + serve + print the URL. |
| `run_smoke.py` | stages the build next to the launcher, serves it, drives `smoke.js`. |
| `smoke.js` | Playwright: load the page, poll `Module._web_frame_count()` / `_web_pixel_nonzero()`. |
| `serve.py` | the HTTP + COOP/COEP server. |
| `launcher.html` | the hand-written page (`Module = {canvas: ...}`; loads `web.js`). |
| `hello.cc` | a trivial target proving the emscripten toolchain compiles for wasm. |
