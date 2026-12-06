"""Programs for the web (WebAssembly, with Emscripten)."""

load("@emsdk//emscripten_toolchain:wasm_rules.bzl", "wasm_cc_binary")
load("@rules_cc//cc:defs.bzl", "cc_binary")

# Emscripten's link settings for a program that draws: WebGL 2, with each frame
# kept after it's shown, so a test can read its pixels back.
WEBGL2_LINKOPTS = [
    "-sMIN_WEBGL_VERSION=2",
    "-sMAX_WEBGL_VERSION=2",
    "-sGL_TESTING=1",
]

def web_binary(name, visibility = None, **kwargs):
    """A program for the web, built with --config=web and skipped without it.

    Makes NAME, a cc_binary for Emscripten only, and NAME-wasm, the files a
    page loads (NAME.js, NAME.wasm), which builds NAME for Emscripten.

    Args:
      name: the cc_binary's name; the files a page loads are NAME-wasm.
      visibility: both targets' visibility.
      **kwargs: the cc_binary's attributes (srcs, deps, linkopts, ...).
    """
    cc_binary(
        name = name,
        target_compatible_with = ["@platforms//os:emscripten"],
        visibility = visibility,
        **kwargs
    )
    wasm_cc_binary(
        name = name + "-wasm",
        cc_target = ":" + name,
        target_compatible_with = select({
            "//tools/web:building_web": [],
            "//conditions:default": ["@platforms//:incompatible"],
        }),
        visibility = visibility,
    )
