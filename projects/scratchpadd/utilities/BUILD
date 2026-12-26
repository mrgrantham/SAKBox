load("@rules_cc//cc:defs.bzl", "cc_binary", "cc_library", "cc_test")

cc_library(
    name = "utilities",
    hdrs = glob(["include/**/*.hpp"]),
    srcs = [
        "src/AppInfo.cpp",
        "src/Logger.cpp",
        "src/ThreadPriority.cpp",
        "src/TimerResolution.cpp",
    ],
    # (TimerResolution.cpp's timeBeginPeriod, on Windows)
    linkopts = select({
        "@platforms//os:windows": ["winmm.lib"],
        "//conditions:default": [],
    }),
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = [
        "@fmt",
        "@spdlog",
    ],
)

cc_test(
    name = "AppInfo_test",
    size = "small",
    srcs = ["tests/AppInfo_test.cpp"],
    deps = [
        ":utilities",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ThreadPriority_test",
    size = "small",
    srcs = ["tests/ThreadPriority_test.cpp"],
    deps = [
        ":utilities",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Logger_test",
    size = "small",
    srcs = ["tests/Logger_test.cpp"],
    deps = [
        ":utilities",
        "@gtest//:gtest_main",
    ],
)

# For tests of how long something takes, on a machine that may be busy
cc_library(
    name = "timing_checks",
    testonly = True,
    hdrs = ["tests/TimingChecks.hpp"],
    strip_include_prefix = "tests/",
    visibility = ["//projects/scratchpadd:__subpackages__"],
    deps = ["@gtest//:gtest"],
)

cc_test(
    name = "EventTimer_test",
    size = "small",
    srcs = ["tests/EventTimer_test.cpp"],
    deps = [
        ":timing_checks",
        ":utilities",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "GameClock_test",
    size = "small",
    srcs = ["tests/GameClock_test.cpp"],
    deps = [
        ":utilities",
        "@gtest//:gtest_main",
    ],
)

# The sources, for builds outside Bazel's C++ rules (the 3DS and DS apps,
# staged into devkitPro's Makefiles; see //tools/devkitpro)
filegroup(
    name = "sources",
    srcs = glob(["include/**", "src/**"]),
    visibility = ["//visibility:public"],
)
