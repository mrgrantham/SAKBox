load("@rules_cc//cc:defs.bzl", "cc_library")
load("//tools/web:web.bzl", "WEBGL2_LINKOPTS", "web_binary")

# The scene layer's WebGL 2 backend, for the web (Emscripten): the same
# Scene::Renderer, the desktop extras (Desktop.hpp) and its part of the window
# (WindowBackend.hpp) as the desktop's OpenGL backend, but with a WebGL 2
# context on the page's "canvas" instead of a GLFW window. It's chosen on the
# web by //projects/scratchpadd/scene/desktop (its deps select on
# @platforms//os:emscripten), which apps depend on.
#
# The renderer itself is shared with the desktop's OpenGL backend
# (//projects/scratchpadd/scene/gl:renderer): GL's calls are the same in both,
# so it compiles once, swapping GL's headers with src/GLBackend.hpp (GLEW on the
# desktop, Emscripten's gl3.h on the web) and its shaders' #version with
# SCRATCHPADD_GLSL_VERSION (#version 330 core vs #version 300 es). This backend
# supplies what differs: the window (src/Window.cpp, a WebGL 2 context, no
# GLFW) and the web's Display (src/Display.cpp, the platform-independent
# Display's web side, behind its Pimpl).
#
# It's built only on the web, where Emscripten's gl3.h and html5_webgl.h (and
# the WebGL functions they declare) come from Emscripten's runtime; it pulls no
# GLFW or GLEW, and links no desktop frameworks. See ../DESIGN.md.
cc_library(
    name = "webgl",
    srcs = [
        "src/Display.cpp",
        "src/Window.cpp",
    ],
    # Its window hooks (src/Window.cpp) are called from the window library,
    # which links after it: kept whole, so GNU ld finds them
    alwayslink = True,
    target_compatible_with = ["@platforms//os:emscripten"],
    visibility = ["//projects/scratchpadd:__subpackages__"],
    deps = [
        # The shared renderer, the window's headers (Display.hpp,
        # WindowBackend.hpp), the scene layer and glm: the same deps the
        # desktop's OpenGL backend uses, minus GLFW and GLEW
        "//projects/scratchpadd/scene/gl:renderer",
        "//projects/scratchpadd/scene/desktop:window",
        "//projects/scratchpadd/scene",
        "@glm",
        # The page's keyboard and mouse
        "//projects/scratchpadd/input:web_input",
    ],
)

# The web backend's smoke: the full Scene::Renderer on a WebGL 2 context
# (web/scene_smoke.cpp) -- the same renderer, headers and shaders, on Emscripten.
# A library can't prove its GLSL ES 3.00 shaders compile and its window links, so
# this program is the gate (the :webgl library itself can't be built alone:
# Emscripten's headers reach it only through a web_binary's toolchain
# transition, as the demo's :web-wasm). It opens the web's Display, builds the
# renderer (compiling its three shaders as GLSL ES 3.00) and draws one frame; the
# main loop is a later item.
web_binary(
    name = "smoke",
    srcs = ["web/scene_smoke.cpp"],
    linkopts = WEBGL2_LINKOPTS,
    visibility = ["//tools/web:__pkg__"],
    deps = [
        ":webgl",
    ],
)
