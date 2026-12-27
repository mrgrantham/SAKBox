load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# The calls an app makes that differ by console, the DS and the 3DS: their
# graphics set up, the top screen opened, whether to keep running, the wait
# for the refresh, a picture on the bottom screen and where it's touched
# (ConsoleScreens.hpp). Header only on the consoles, built by their
# Makefiles (it includes nds.h or 3ds.h). From Cosmic Hex.
filegroup(
    name = "sources",
    srcs = glob(["include/**"]),
    visibility = ["//visibility:public"],
)

# Where the two screens go in one desktop window, and what the mouse does
# there (ScreenLayout.hpp): whole-number scales, the arrangements, the
# swap rules, the small screen's size; and what the window keeps between
# runs, as lines of words (RememberedWindow.hpp). Plain arithmetic, tested
# without a window
cc_library(
    name = "screen_layout",
    srcs = [
        "src/DockLayout.cpp",
        "src/RememberedWindow.cpp",
        "src/ScreenLayout.cpp",
    ],
    hdrs = [
        "include/ScratchPadd/ConsoleScreens/DockLayout.hpp",
        "include/ScratchPadd/ConsoleScreens/RememberedWindow.hpp",
        "include/ScratchPadd/ConsoleScreens/ScreenLayout.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
)

cc_test(
    name = "DockLayout_test",
    size = "small",
    srcs = ["tests/DockLayout_test.cpp"],
    deps = [
        ":screen_layout",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "RememberedWindow_test",
    size = "small",
    srcs = ["tests/RememberedWindow_test.cpp"],
    deps = [
        ":screen_layout",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ScreenLayout_test",
    size = "small",
    srcs = ["tests/ScreenLayout_test.cpp"],
    deps = [
        ":screen_layout",
        "@gtest//:gtest_main",
    ],
)

# What an app draws, as numbered PNGs in a folder at a steady rate
# (FrameRecorder.hpp). It knows nothing of screens or consoles, so any desktop
# app could record with it
cc_library(
    name = "frame_recorder",
    srcs = ["src/FrameRecorder.cpp"],
    hdrs = ["src/FrameRecorder.hpp"],
    strip_include_prefix = "src/",
    visibility = ["//visibility:private"],
    deps = [
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/storage",
        "@stb",  # (stb_image_write)
    ],
)

cc_test(
    name = "FrameRecorder_test",
    size = "small",
    srcs = ["tests/FrameRecorder_test.cpp"],
    deps = [
        ":frame_recorder",
        "//projects/scratchpadd/storage:full_disk",
        "@gtest//:gtest_main",
        "@stb",  # (stb_image, to read them back)
    ],
)

# A frame a window's pixels big, made the size it was drawn for
# (ShrunkFrame.hpp), whatever the screen's scale
cc_library(
    name = "shrunk_frame",
    hdrs = ["src/ShrunkFrame.hpp"],
    strip_include_prefix = "src/",
    visibility = ["//visibility:private"],
    deps = [
        ":screen_layout",
        "//projects/scratchpadd/scene",
    ],
)

cc_test(
    name = "ShrunkFrame_test",
    size = "small",
    srcs = ["tests/ShrunkFrame_test.cpp"],
    deps = [
        ":shrunk_frame",
        "@gtest//:gtest_main",
    ],
)

# The same calls on a desktop: both screens in one window, one big and the
# other small or the two side by side, at whole-number scales, the mouse
# the stylus on the touch screen (DesktopScreens.hpp), so a console app
# runs on a Mac (Cosmic Hex's desktop app). Its source isn't in the
# consoles' sources above
cc_library(
    name = "desktop",
    srcs = [
        "src/DesktopScreens.cpp",
        "src/DockedWindow.cpp",
        "src/DockedWindow.hpp",
        "src/WindowParts.hpp",
    ],
    hdrs = [
        "include/ScratchPadd/ConsoleScreens/ConsoleScreens.hpp",
        "include/ScratchPadd/ConsoleScreens/DesktopScreens.hpp",
    ],
    strip_include_prefix = "include/",
    target_compatible_with = ["@platforms//os:macos"],
    visibility = ["//visibility:public"],
    deps = [
        ":frame_recorder",
        ":screen_layout",
        ":shrunk_frame",
        "//projects/scratchpadd/input",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop",
        "//projects/scratchpadd/storage",
        "@glfw",
    ],
)

# A window that can't open: its error, and no stage. No window opens, so it
# needs no display
cc_test(
    name = "OpenStage_test",
    size = "small",
    srcs = ["tests/OpenStage_test.cpp"],
    target_compatible_with = ["@platforms//os:macos"],
    deps = [
        ":desktop",
        "//projects/scratchpadd/scene/desktop",
        "@glfw",
        "@gtest//:gtest_main",
    ],
)
