load("@bazel_skylib//rules:common_settings.bzl", "bool_flag")
load("@rules_shell//shell:sh_binary.bzl", "sh_binary")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load(":web.bzl", "web_binary")

# Whether to build the web's programs (web_binary in web.bzl), which
# --config=web turns on. Without it they're skipped, so a desktop's
# `bazel build //...` never fetches Emscripten. Code that differs on the web
# selects on @platforms//os:emscripten, the platform the web's programs are
# built for.
bool_flag(
    name = "build_web",
    build_setting_default = False,
)

config_setting(
    name = "building_web",
    flag_values = {":build_web": "true"},
    visibility = ["//visibility:public"],
)

# A trivial proof that the emscripten toolchain compiles for wasm inside SAKBox.
web_binary(
    name = "hello-web",
    srcs = ["hello.cc"],
)

# The web smoke test: load a built web target in a headless browser over HTTP +
# COOP/COEP and assert a frame actually drew on the WebGL 2 canvas (see
# web_smoke.sh + run_smoke.py). It is the repo's web equivalent of
# tools/vm_check/check.py.
#
# It is NOT hermetic -- node, the headless Chromium and the Playwright module
# live outside Bazel's sandbox -- so it is tagged `manual` (out of //... sweeps,
# so it can't break a CI without a browser toolchain) and it SKIPS, not fails,
# when that infra is absent. To run it, name them with --test_env (see
# README.md). With SAKBOX_BROWSER unset the harness uses Playwright's own
# bundled Chromium.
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
