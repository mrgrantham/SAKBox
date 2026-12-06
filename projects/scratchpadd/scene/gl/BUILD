load("@rules_cc//cc:defs.bzl", "cc_library")

# The scene layer's GL renderer, shared by every GL-family backend: the
# OpenGL 3.3 desktop one (src/Window.cpp, GLFW, below) and the WebGL 2 web
# one (//projects/scratchpadd/scene/webgl, emscripten). The renderer itself
# (src/Renderer.cpp + Desktop.cpp) is platform-independent: it draws with GL
# calls that are the same in both, so it compiles once per backend, swapping
# GL's headers with src/GLBackend.hpp (GLEW on the desktop, gl3.h on the web).
# Apps depend on //projects/scratchpadd/scene/desktop, which picks a backend.
# See ../DESIGN.md.
cc_library(
    name = "renderer",
    srcs = [
        "src/Backend.hpp",
        "src/Desktop.cpp",
        "src/GLBackend.hpp",
        "src/Renderer.cpp",
    ],
    # Its window hooks are called from the window library, which links after
    # it: kept whole, so GNU ld finds them
    alwayslink = True,
    defines = ["GL_SILENCE_DEPRECATION"],
    visibility = ["//projects/scratchpadd:__subpackages__"],
    deps = [
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop:window",
        "@glm",
    ] + select({
        # The GL calls' declarations: GLEW on the desktop; on the web they
        # come from Emscripten's gl3.h, which its toolchain supplies
        "@platforms//os:emscripten": [],
        "//conditions:default": ["@glew"],
    }),
)

# The OpenGL 3.3 desktop backend: the shared renderer plus its GLFW window.
# The web's window (//projects/scratchpadd/scene/webgl) supplies the same
# hooks without GLFW, so the renderer stays shared
cc_library(
    name = "gl",
    srcs = [
        "src/Window.cpp",
    ],
    # Its window hooks (src/Window.cpp) are called from the window library,
    # which links after it: kept whole, so GNU ld finds them
    alwayslink = True,
    linkopts = select({
        "@platforms//os:macos": ["-framework OpenGL"],
        "//conditions:default": [],
    }),
    visibility = ["//projects/scratchpadd:__subpackages__"],
    deps = [
        ":renderer",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop:window",
        "@glfw",
        "@glm",
    ],
)
