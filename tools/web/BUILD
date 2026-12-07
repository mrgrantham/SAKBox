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

# The smallest web program, to check the Emscripten toolchain builds
web_binary(
    name = "hello-web",
    srcs = ["hello.cc"],
)

# The web smoke test: the web demo in a headless browser (smoke.js says what
# it checks). Node, Playwright and the browser are outside Bazel, so it's
# `manual` and skips without them; README.md says how to name them.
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

# Serves the web demo with launcher.html and prints the URL to open:
# `bazel run //tools/web:serve --config=web`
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
