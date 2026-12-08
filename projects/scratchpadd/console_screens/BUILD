load("@rules_cc//cc:defs.bzl", "cc_library")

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

# The same calls on a desktop: the two screens as two windows, the mouse in
# the touch panel's the stylus (DesktopScreens.hpp), so a console app runs
# on a Mac (Cosmic Hex's desktop app). Its source isn't in the consoles'
# sources above
cc_library(
    name = "desktop",
    srcs = ["src/DesktopScreens.cpp"],
    hdrs = [
        "include/ScratchPadd/ConsoleScreens/ConsoleScreens.hpp",
        "include/ScratchPadd/ConsoleScreens/DesktopScreens.hpp",
    ],
    strip_include_prefix = "include/",
    target_compatible_with = ["@platforms//os:macos"],
    visibility = ["//visibility:public"],
    deps = [
        "//projects/scratchpadd/input",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop",
        "@glfw",
        "@stb",  # (a recording's frames: stb_image_write)
    ],
)
