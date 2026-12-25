load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# Cosmic Hex between devices (see ../README.md): the host's table
# (HostTable), each seat's (SeatTable), what they say as bytes
# (TableWire), and their padds on ScratchPadd's message bridge
# (TablePadds). Plain C++ but for the padds; built and tested on the Mac,
# written for the 3DS too. Not in the DS app (no network there).
cc_library(
    name = "net_play",
    srcs = [
        "src/HostTable.cpp",
        "src/Lobby.cpp",
        "src/SeatTable.cpp",
        "src/TableAnnouncement.cpp",
        "src/TablePadds.cpp",
        "src/TableWire.cpp",
    ],
    hdrs = [
        "include/CosmicHex/NetPlay/HostTable.hpp",
        "include/CosmicHex/NetPlay/Lobby.hpp",
        "include/CosmicHex/NetPlay/LinkSimulator.hpp",
        "include/CosmicHex/NetPlay/SeatTable.hpp",
        "include/CosmicHex/NetPlay/TableAnnouncement.hpp",
        "include/CosmicHex/NetPlay/TablePadds.hpp",
        "include/CosmicHex/NetPlay/TableWire.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = [
        "//projects/action_log",
        "//projects/cosmic_hex/handheld",
        "//projects/cosmic_hex/rules",
        "//projects/game_bots",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/network:network_padd",
        "//projects/seeded_random",
    ],
)

# The lobby: seats, names, bots in the empty seats, the roll that orders
# everyone, the board for the count, the drop-out setting, refusals, and
# the host closing the table
cc_test(
    name = "Lobby_test",
    size = "small",
    srcs = ["tests/Lobby_test.cpp"],
    deps = [
        ":net_play",
        "//projects/cosmic_hex/handheld",
        "//projects/cosmic_hex/rules",
        "@gtest//:gtest_main",
    ],
)

# A table announced on the local network: its bytes, what the screens list
# from it, and what's ignored
cc_test(
    name = "TableAnnouncement_test",
    size = "small",
    srcs = ["tests/TableAnnouncement_test.cpp"],
    deps = [
        ":net_play",
        "//projects/cosmic_hex/rules",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TableWire_test",
    size = "small",
    srcs = ["tests/TableWire_test.cpp"],
    deps = [
        ":net_play",
        "//projects/cosmic_hex/rules",
        "@gtest//:gtest_main",
    ],
)

# A seat played by the scripted player, through the touch panel as a
# person plays it (no screens drawn)
cc_library(
    name = "scripted_seat",
    testonly = True,
    srcs = ["tests/ScriptedSeat.cpp"],
    hdrs = ["tests/ScriptedSeat.hpp"],
    deps = [
        ":net_play",
        "//projects/cosmic_hex/handheld",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/texture_recipe",
    ],
)

# The host's and the seats' tables joined directly, no network: whole games
# over many seeds, refusals, a device away and back, a bot standing in
cc_test(
    name = "HostTable_test",
    size = "medium",
    srcs = ["tests/HostTable_test.cpp"],
    deps = [
        ":net_play",
        ":scripted_seat",
        "//projects/cosmic_hex/handheld",
        "//projects/cosmic_hex/rules",
        "@gtest//:gtest_main",
    ],
)

# The same with the app's shows and touch panel on each seat, on a clock of
# the test's own: no show queued behind another stops the game
cc_test(
    name = "ScreensBetweenDevices_test",
    size = "medium",
    srcs = ["tests/ScreensBetweenDevices_test.cpp"],
    deps = [
        ":net_play",
        "//projects/cosmic_hex/handheld",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/texture_recipe",
        "@gtest//:gtest_main",
    ],
)

# The same over the bridge on localhost: a host and three that join, each
# system as on its own device
cc_test(
    name = "NetTable_test",
    size = "medium",
    srcs = ["tests/NetTable_test.cpp"],
    deps = [
        ":net_play",
        ":scripted_seat",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/network",
        "//projects/scratchpadd/network:network_padd",
        "//projects/scratchpadd/network:running_systems",
        "@gtest//:gtest_main",
    ],
)

# Finding a table nearby by its beacon (over real UDP on this computer:
# broadcast, and straight to 127.0.0.1 for a sandbox that refuses
# broadcasts) and joining it through to its lobby, by the screens' messages
cc_test(
    name = "FindingTables_test",
    size = "small",
    srcs = ["tests/FindingTables_test.cpp"],
    deps = [
        ":net_play",
        "//projects/cosmic_hex/handheld",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/network",
        "//projects/scratchpadd/network:network_padd",
        "//projects/scratchpadd/network:running_systems",
        "@gtest//:gtest_main",
    ],
)

# A game between devices from its lobby to its end over the bridge on
# localhost, by the messages the app's screens send and get: a host and
# three that join by code and address, every person the scripted player
cc_test(
    name = "LobbyToGame_test",
    size = "medium",
    srcs = ["tests/LobbyToGame_test.cpp"],
    deps = [
        ":net_play",
        ":scripted_seat",
        "//projects/cosmic_hex/handheld",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/network",
        "//projects/scratchpadd/network:network_padd",
        "//projects/scratchpadd/network:running_systems",
        "@gtest//:gtest_main",
    ],
)

# A game that's going on joined again by the app's own screens (its join
# screen, its shows, the demo that taps as a person does: handheld's
# app_parts), over the bridge on localhost
cc_test(
    name = "JoiningAgain_test",
    size = "medium",
    srcs = ["tests/JoiningAgain_test.cpp"],
    deps = [
        ":net_play",
        ":scripted_seat",
        "//projects/cosmic_hex/handheld",
        "//projects/cosmic_hex/handheld:app_parts",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/network",
        "//projects/scratchpadd/network:network_padd",
        "//projects/scratchpadd/network:running_systems",
        "//projects/scratchpadd/on_screen_keyboard",
        "//projects/scratchpadd/storage",
        "@gtest//:gtest_main",
    ],
)

# The sources, for a 3DS's Makefile build (with rules', handheld's and the
# network's)
filegroup(
    name = "sources",
    srcs = glob([
        "include/**",
        "src/**",
    ]),
    visibility = ["//visibility:public"],
)
