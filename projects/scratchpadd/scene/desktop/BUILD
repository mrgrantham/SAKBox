load("@bazel_skylib//lib:selects.bzl", "selects")
load("@bazel_skylib//rules:common_settings.bzl", "string_flag")
load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# The scene layer on desktops. Apps depend on :desktop, which is the desktop
# backend the build uses; it brings the window (Display.hpp) and the desktop
# extras (Desktop.hpp). See ../DESIGN.md.
cc_library(
    name = "desktop",
    visibility = ["//visibility:public"],
    deps = select({
        # The web: WebGL 2. It's not one of the backend's values: the web is its
        # own platform, so it's selected by that, not the backend flag
        "@platforms//os:emscripten": ["//projects/scratchpadd/scene/webgl"],
        ":metal": ["//projects/scratchpadd/scene/metal"],
        ":vulkan": ["//projects/scratchpadd/scene/vulkan"],
        "//conditions:default": ["//projects/scratchpadd/scene/gl"],
    }),
)

# Which desktop backend: auto (Metal on a Mac, OpenGL elsewhere), opengl,
# metal (Macs only) or vulkan (anywhere: MoltenVK on a Mac), for the whole
# build:
#   bazel run //projects/examples/blender_model --//projects/scratchpadd/scene/desktop:backend=opengl
string_flag(
    name = "backend",
    build_setting_default = "auto",
    values = [
        "auto",
        "metal",
        "opengl",
        "vulkan",
    ],
)

config_setting(
    name = "backend_auto",
    flag_values = {":backend": "auto"},
)

config_setting(
    name = "backend_metal",
    flag_values = {":backend": "metal"},
)

# Whether this build's desktop backend is Vulkan, for what differs with it
# (debug_ui's ImGui)
config_setting(
    name = "vulkan",
    flag_values = {":backend": "vulkan"},
    visibility = ["//projects/scratchpadd:__subpackages__"],
)

selects.config_setting_group(
    name = "auto_on_a_mac",
    match_all = [
        ":backend_auto",
        "@platforms//os:macos",
    ],
)

# Whether this build's desktop backend is Metal, for what differs with it
# (debug_ui's ImGui)
selects.config_setting_group(
    name = "metal",
    match_any = [
        ":backend_metal",
        ":auto_on_a_mac",
    ],
    visibility = ["//projects/scratchpadd:__subpackages__"],
)

# What the desktop backends work out the same way before a GPU has any part in
# it. Apart from :window, whose Display calls hooks that only a backend has:
# on Linux a test links all of a library it uses, so it couldn't use these
# without a backend too
BACKEND_LOGIC = ["include/ScratchPadd/Scene/Desktop/" + name + ".hpp" for name in [
    "FrameDraws",
    "FrameUniforms",
    "Glm",
    "Loaded",
    "TextureChecks",
    "View",
]]

cc_library(
    name = "backend_logic",
    hdrs = BACKEND_LOGIC,
    strip_include_prefix = "include/",
    deps = [
        "//projects/scratchpadd/scene",
        "@glm",
    ],
)

# What every desktop backend shares, for the backends: the window (GLFW),
# its keyboard and mouse, and the backend hooks it calls
# (WindowBackend.hpp); the extras' API (Desktop.hpp), which each backend
# defines; :backend_logic; and the overlay's text and its font
# (//projects/scratchpadd/scene/overlay_text, shared with the 3DS)
cc_library(
    name = "window",
    # The desktop's Display (its GLFW window and input). On the web there's no
    # GLFW: the window's Display is the WebGL backend's (//projects/scratchpadd/
    # scene/webgl), so this library is header-only there, exposing Display.hpp
    # and WindowBackend.hpp for it
    srcs = select({
        "@platforms//os:emscripten": [],
        "//conditions:default": ["src/Display.cpp"],
    }),
    hdrs = glob(
        ["include/**/*.hpp"],
        exclude = BACKEND_LOGIC,
    ),
    linkopts = select({
        # The web links no desktop frameworks: WebGL is Emscripten's runtime
        "@platforms//os:emscripten": [],
        "@platforms//os:windows": [
            "-DEFAULTLIB:user32.lib",
            "-DEFAULTLIB:gdi32.lib",
            "-DEFAULTLIB:shell32.lib",
        ],
        "@platforms//os:macos": [
            "-framework Cocoa",
            "-framework IOKit",
            "-framework CoreFoundation",
            "-framework CoreVideo",
        ],
        "//conditions:default": [],
    }),
    strip_include_prefix = "include/",
    visibility = ["//projects/scratchpadd/scene:__subpackages__"],
    deps = [
        ":backend_logic",
        "//projects/scratchpadd/input",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/overlay_text",
    ] + select({
        # No GLFW on the web: the window's hooks come from the WebGL backend
        "@platforms//os:emscripten": [],
        "//conditions:default": ["@glfw"],
    }),
)

# :backend_logic's: no GPU and no window
[cc_test(
    name = name + "_test",
    size = "small",
    srcs = ["tests/" + name + "_test.cpp"],
    deps = [
        ":backend_logic",
        "//projects/scratchpadd/scene",
        "@glm",
        "@gtest//:gtest_main",
    ],
) for name in [
    "FrameDraws",
    "FrameUniforms",
    "Loaded",
    "View",
]]

# Each backend drawing scenes into a hidden window, its pixels read back, so
# it needs a display: it runs on desktops, not in the headless Linux check
# (tagged "display"; see tools/linux_check). Metal's checks every call as it's
# made (its API validation): a GPU can take a wrong one and draw it right
[cc_test(
    name = "Renderer_" + backend + "_test",
    size = "small",
    srcs = ["tests/Renderer_test.cpp"],
    env = env,
    tags = ["display"],
    target_compatible_with = compatible,
    deps = [
        "//projects/expected_capabilities",
        "//projects/scratchpadd/scene/" + package,
        "@glfw",
        "@gtest//:gtest_main",
    ],
) for backend, package, compatible, env in [
    ("opengl", "gl", [], {}),
    ("metal", "metal", ["@platforms//os:macos"], {"MTL_DEBUG_LAYER": "1"}),
    ("vulkan", "vulkan", [], {}),
]]
