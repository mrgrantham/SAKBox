load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")
load("//tools/embed_file:embed_file.bzl", "embed_file")

# Dear ImGui on a desktop scene Display, with ScratchPadd's look (Theme.hpp):
# control panels for each padd's controls, and DisplayPadd, a window for any
# system. Desktop only: never compiled for the DS. See the README's Debug UI
# section.
cc_library(
    name = "debug_ui",
    hdrs = glob(["include/**/*.hpp"]),
    srcs = [
        "src/ControlPanel.cpp",
        "src/DebugUi.cpp",
        "src/ImGuiBackend.hpp",
        "src/Theme.cpp",
    ] + select({
        # The web (Emscripten): the same GL renderer without GLFW (the web's window
        # is a WebGL 2 context, not a GLFW window). The desktop backends use GLFW's
        # platform half here; the web's twin drops it.
        "@platforms//os:emscripten": ["src/ImGuiWeb.cpp"],
        "//projects/scratchpadd/scene/desktop:metal": ["src/ImGuiMetal.cpp"],
        "//projects/scratchpadd/scene/desktop:vulkan": ["src/ImGuiVulkan.cpp"],
        "//conditions:default": ["src/ImGuiOpenGl.cpp"],
    }),
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = [
        ":jost_medium",
        ":questrial",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/messages",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop",
        "@imgui",
        "@imgui//:imgui_stdlib",
        "@implot",
    ] + select({
        # The web: the GL renderer, with the page's input (the web's window
        # is a WebGL 2 context, not a GLFW window)
        "@platforms//os:emscripten": [
            "//projects/scratchpadd/input:web_input",
            "@imgui//:imgui_backend_opengl3",
        ],
        "//projects/scratchpadd/scene/desktop:metal": [
            "//projects/scratchpadd/scene/metal",
            "@imgui//:imgui_backend_metal",
            "@metal-cpp",
        ],
        "//projects/scratchpadd/scene/desktop:vulkan": [
            "//projects/scratchpadd/scene/vulkan",
            "@imgui//:imgui_backend_vulkan",
        ],
        "//conditions:default": [
            "@glfw",
            "@imgui//:imgui_backend_opengl3",
        ],
    }) + select({
        # GLFW's platform backend, for the desktop backends (a GLFW window): the
        # web has no GLFW, so it drops this.
        "@platforms//os:emscripten": [],
        "//conditions:default": ["@imgui//:imgui_backend_glfw"],
    }),
)

# The theme's fonts, compiled in (see Theme.hpp). Both are under the SIL Open
# Font License, which goes with them (into the runfiles of every program that
# uses the debug UI).
embed_file(
    name = "jost_medium",
    src = "@jost_medium_font//file",
    data = ["@jost_font_license//file"],
    namespace = "Theme::Fonts",
    symbol = "kJostMedium",
)

embed_file(
    name = "questrial",
    src = "@questrial_font//file",
    data = ["@questrial_font_license//file"],
    namespace = "Theme::Fonts",
    symbol = "kQuestrial",
)

cc_test(
    name = "Theme_test",
    size = "small",
    srcs = ["tests/Theme_test.cpp"],
    deps = [
        ":debug_ui",
        "@gtest//:gtest_main",
        "@implot",
    ],
)

# ImGui drawn in hidden windows, with the build's desktop backend, so it needs
# a display
cc_test(
    name = "DebugUi_test",
    size = "small",
    srcs = ["tests/DebugUi_test.cpp"],
    tags = ["display"],
    deps = [
        ":debug_ui",
        "//projects/expected_capabilities",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop",
        "@gtest//:gtest_main",
        "@imgui",
    ],
)

# ImGui on Metal leaves nothing for its caller's autorelease pool: only in a
# build whose desktop backend is Metal. It opens a hidden window
cc_test(
    name = "ImGuiPools_test",
    size = "small",
    srcs = ["tests/ImGuiPools_test.cpp"],
    env = {"OBJC_DEBUG_MISSING_POOLS": "YES"},
    tags = ["display"],
    target_compatible_with = select({
        "//projects/scratchpadd/scene/desktop:metal": ["@platforms//os:macos"],
        "//conditions:default": ["@platforms//:incompatible"],
    }),
    deps = [
        ":debug_ui",
        "//projects/expected_capabilities",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop",
        "//projects/scratchpadd/scene/metal:leaked_without_a_pool",
        "@gtest//:gtest_main",
        "@imgui",
    ],
)

cc_test(
    name = "ControlPanels_test",
    size = "small",
    srcs = ["tests/ControlPanels_test.cpp"],
    deps = [
        ":debug_ui",
        "@gtest//:gtest_main",
    ],
)
