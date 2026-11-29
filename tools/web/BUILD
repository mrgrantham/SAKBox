load("@rules_cc//cc:defs.bzl", "cc_binary")
load("@rules_shell//shell:sh_binary.bzl", "sh_binary")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("@emsdk//emscripten_toolchain:wasm_rules.bzl", "wasm_cc_binary")

# A trivial proof that the emscripten toolchain compiles for wasm inside SAKBox.
cc_binary(
    name = "hello-web",
    srcs = ["hello.cc"],
)

wasm_cc_binary(
    name = "hello-web-wasm",
    cc_target = ":hello-web",
)

# The web smoke test: load a built web target in a headless browser over HTTP +
# COOP/COEP and assert a frame actually drew on the WebGL 2 canvas (see
# web_smoke.sh + run_smoke.py). It is the repo's web equivalent of
# tools/vm_check/check.py.
#
# It is NOT hermetic -- node, the headless Chromium and the Playwright module
# live outside Bazel's sandbox -- so it is tagged `manual` (out of //... sweeps,
# so it can't break a CI without a browser toolchain) and it SKIPS, not fails,
# when that infra is absent. To run it, pin the toolchain with --test_env, e.g.:
#
#   bazel test //tools/web:web_smoke --config=web \
#       --test_env=SAKBOX_NODE=/opt/homebrew/bin/node \
#       --test_env=NODE_PATH=$HOME/.local/playwright-mcp/node_modules \
#       --test_env=SAKBOX_BROWSER=$HOME/Library/Caches/ms-playwright/chromium_headless_shell-1255/chrome-headless-shell-mac-arm64/chrome-headless-shell
#
# With SAKBOX_BROWSER unset the harness uses Playwright's own bundled Chromium.
sh_test(
    name = "web_smoke",
    srcs = ["web_smoke.sh"],
    data = [
        "launcher.html",
        "run_smoke.py",
        "serve.py",
        "smoke.js",
        "//projects/scratchpadd/demo:web-wasm",
    ],
    tags = [
        "manual",
        "web",
    ],
)

# The human-facing "see the demo" launcher: stage the built web target next to
# the hand-written launcher.html and serve it over HTTP + COOP/COEP, printing the
# URL to open in a browser. `bazel run //tools/web:serve --config=web`.
sh_binary(
    name = "serve",
    srcs = ["serve.sh"],
    data = [
        "launcher.html",
        "serve.py",
        "//projects/scratchpadd/demo:web-wasm",
    ],
    tags = [
        "manual",
        "web",
    ],
)
