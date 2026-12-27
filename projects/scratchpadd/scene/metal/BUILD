load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test", "objc_library")

# The scene layer's Metal backend, for Macs: Scene::Renderer, the desktop
# extras (Desktop.hpp) and its part of the window (WindowBackend.hpp), with
# metal-cpp. Apps depend on //projects/scratchpadd/scene/desktop, which picks
# it on a Mac. See ../DESIGN.md.
cc_library(
    name = "metal",
    srcs = [
        "src/Backend.hpp",
        "src/Desktop.cpp",
        "src/MetalCpp.cpp",
        "src/Renderer.cpp",
        "src/Surface.hpp",
        "src/Window.cpp",
    ],
    hdrs = glob(["include/**/*.hpp"]),
    # Its window hooks (src/Window.cpp) are called from the window library,
    # which links after it: kept whole, so they're found
    alwayslink = True,
    strip_include_prefix = "include/",
    target_compatible_with = ["@platforms//os:macos"],
    visibility = ["//projects/scratchpadd:__subpackages__"],
    deps = [
        ":glsl_to_msl",
        ":layer",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop:window",
        "@glfw",
        "@glm",
        "@metal-cpp",
    ],
)

# The Metal layer in a GLFW window: the backend's only Objective-C
objc_library(
    name = "layer",
    srcs = ["src/Layer.mm"],
    hdrs = ["src/Layer.hpp"],
    sdk_frameworks = [
        "Cocoa",
        "Metal",
        "QuartzCore",
    ],
    target_compatible_with = ["@platforms//os:macos"],
    deps = ["@glfw"],
)

# GLSL in Metal's shading language (compiled to SPIR-V, then written as
# Metal by SPIRV-Cross), for ShaderPanel
cc_library(
    name = "glsl_to_msl",
    srcs = ["src/GlslToMsl.cpp"],
    hdrs = ["src/GlslToMsl.hpp"],
    strip_include_prefix = "src/",
    target_compatible_with = ["@platforms//os:macos"],
    deps = [
        "//projects/scratchpadd/scene/spirv:glsl_to_spirv",
        "@spirv_cross",
    ],
)

# For tests that nothing is left for the caller's autorelease pool, which a C++
# app hasn't got: the runtime says of each such object that it's leaked, if the
# test's env has it asked, and this reads that
cc_library(
    name = "leaked_without_a_pool",
    testonly = True,
    hdrs = ["tests/LeakedWithoutAPool.hpp"],
    strip_include_prefix = "tests/",
    target_compatible_with = ["@platforms//os:macos"],
    visibility = ["//projects/scratchpadd:__subpackages__"],
    deps = [
        "@gtest//:gtest",
        "@metal-cpp",
    ],
)

# The backend leaves nothing there. It opens a hidden window
cc_test(
    name = "AutoreleasePools_test",
    size = "small",
    srcs = ["tests/AutoreleasePools_test.cpp"],
    env = {"OBJC_DEBUG_MISSING_POOLS": "YES"},
    tags = ["display"],
    target_compatible_with = ["@platforms//os:macos"],
    deps = [
        ":leaked_without_a_pool",
        ":metal",
        "//projects/expected_capabilities",
        "//projects/scratchpadd/scene",
        "@gtest//:gtest_main",
    ],
)

# Every shader of the shader playground translated, and the result compiled
# by Metal; and a shader's uniforms found where it put them
cc_test(
    name = "GlslToMsl_test",
    size = "small",
    srcs = ["tests/GlslToMsl_test.cpp"],
    data = ["//projects/examples/shader_playground:shaders"],
    target_compatible_with = ["@platforms//os:macos"],
    deps = [
        ":glsl_to_msl",
        ":metal",
        "//projects/expected_capabilities",
        "@gtest//:gtest_main",
    ],
)
