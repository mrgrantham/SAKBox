load("@rules_cc//cc:defs.bzl", "cc_binary")

# Cosmic Hex on a Mac (cosmic_hex_on_a_desktop.cpp): the consoles' app in
# two windows, the top screen and the touch panel, and play between devices
# (net_play): host a game or join one. Its command line can name its person
# and run a demo (DesktopRunPadd). Tagged blender: the title's rocket is
# Blender's.
#   bazel run -c opt //projects/cosmic_hex/desktop:cosmic_hex
cc_binary(
    name = "cosmic_hex",
    srcs = [
        "DesktopRunPadd.cpp",
        "DesktopRunPadd.hpp",
        "cosmic_hex_on_a_desktop.cpp",
    ],
    tags = ["blender"],
    target_compatible_with = ["@platforms//os:macos"],
    deps = [
        "//projects/cosmic_hex/handheld",
        "//projects/cosmic_hex/handheld:app_parts",
        "//projects/cosmic_hex/handheld:screens",
        "//projects/cosmic_hex/net_play",
        "//projects/scratchpadd/audio",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/console_screens:desktop",
        "//projects/scratchpadd/input",
        "//projects/scratchpadd/input:game_padd",
        "//projects/scratchpadd/network:network_padd",
        "//projects/scratchpadd/on_screen_keyboard",
        "//projects/scratchpadd/storage",
        "//projects/scratchpadd/storage:storage_padd",
    ],
)
