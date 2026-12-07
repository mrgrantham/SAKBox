load("@rules_cc//cc:defs.bzl", "cc_library")
load("//tools/web:web.bzl", "WEBGL2_LINKOPTS", "web_binary")

# The scene layer's WebGL 2 backend, for the web: the renderer it shares with
# the desktop's OpenGL backend (//projects/scratchpadd/scene/gl:renderer), with
# a WebGL 2 context on the page's canvas for a window (src/Window.cpp) and the
# web's Display (src/Display.cpp). //projects/scratchpadd/scene/desktop picks it
# on the web. See ../DESIGN.md.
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

# The backend on its own: opens the web's Display, builds the renderer and
# draws one frame (web/scene_smoke.cpp). The :webgl library can't be built
# alone, as Emscripten's headers reach it only through a web_binary.
web_binary(
    name = "smoke",
    srcs = ["web/scene_smoke.cpp"],
    linkopts = WEBGL2_LINKOPTS,
    visibility = ["//tools/web:__pkg__"],
    deps = [
        ":webgl",
    ],
)
