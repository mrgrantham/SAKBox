load("@aspect_rules_js//js:defs.bzl", "js_binary")
load("@bazel_skylib//rules:common_settings.bzl", "bool_flag")
load("@rules_shell//shell:sh_binary.bzl", "sh_binary")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("@npm//:defs.bzl", "npm_link_all_packages")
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

# The npm packages in pnpm-lock.yaml (playwright-core), as
# :node_modules/NAME
npm_link_all_packages(name = "node_modules")

# smoke.js on Bazel's Node, with playwright-core: what web_smoke runs, through
# run_smoke.py. `bazel run //tools/web:smoke -- URL BROWSER` runs it on a page
# you serve.
js_binary(
    name = "smoke",
    data = [":node_modules/playwright-core"],
    entry_point = "smoke.js",
    tags = ["manual"],
)

# The web smoke test: the web demo in a headless browser (smoke.js says what
# it checks). Node and playwright-core come through Bazel; the browser is the
# machine's Chrome or Chromium (run_smoke.py finds it), so it's `manual` and
# skips without one.
sh_test(
    name = "web_smoke",
    srcs = ["web_smoke.sh"],
    data = [
        "launcher.html",
        "run_smoke.py",
        "serve.py",
        ":smoke",
        "//projects/scratchpadd/demo:web-wasm",
    ],
    env = {"SAKBOX_SMOKE": "$(rootpath :smoke)"},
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
