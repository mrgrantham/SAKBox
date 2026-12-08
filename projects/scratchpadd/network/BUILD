load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# An app's networking (see README.md): sockets the same everywhere (POSIX,
# Winsock, the 3DS's soc), the I/O loop that runs services, the first
# services: text streamed out (the log) and lines both ways (remote
# controls), and the beacon (finding each other by broadcast). Plain C++,
# no padds; tested on desktops. Not on a DS.
cc_library(
    name = "network",
    srcs = [
        "src/Beacon.cpp",
        "src/Loop.cpp",
        "src/Services.cpp",
        "src/Sockets.cpp",
    ],
    hdrs = [
        "include/ScratchPadd/Network/Beacon.hpp",
        "include/ScratchPadd/Network/FrameService.hpp",
        "include/ScratchPadd/Network/LineService.hpp",
        "include/ScratchPadd/Network/Loop.hpp",
        "include/ScratchPadd/Network/Service.hpp",
        "include/ScratchPadd/Network/Sockets.hpp",
        "include/ScratchPadd/Network/StreamService.hpp",
    ],
    linkopts = select({
        "@platforms//os:windows": ["ws2_32.lib"],
        "//conditions:default": [],
    }),
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
)

# The padds: NetworkPadd (runs the services registered with it),
# RemoteControlsPadd (an app's controls from another device, on port 5006),
# BridgePadd (messages between devices) and BeaconPadd (finding them)
cc_library(
    name = "network_padd",
    hdrs = [
        "include/ScratchPadd/Network/BeaconPadd.hpp",
        "include/ScratchPadd/Network/BridgePadd.hpp",
        "include/ScratchPadd/Network/NetworkPadd.hpp",
        "include/ScratchPadd/Network/RemoteControlsPadd.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = [
        ":network",
        "//projects/scratchpadd/basis",
    ],
)

cc_test(
    name = "RemoteControls_test",
    size = "small",
    srcs = ["tests/RemoteControls_test.cpp"],
    deps = [
        ":network_padd",
        "//projects/scratchpadd/basis",
        "@gtest//:gtest_main",
    ],
)

# Systems running as on devices of their own, for tests on localhost
cc_library(
    name = "running_systems",
    testonly = True,
    hdrs = ["tests/RunningSystems.hpp"],
    strip_include_prefix = "tests/",
    visibility = ["//visibility:public"],
    deps = [
        ":network",
        "//projects/scratchpadd/basis",
    ],
)

cc_test(
    name = "Bridge_test",
    size = "small",
    srcs = ["tests/Bridge_test.cpp"],
    deps = [
        ":network_padd",
        ":running_systems",
        "//projects/scratchpadd/basis",
        "@gtest//:gtest_main",
    ],
)

# Finding each other by broadcast: announcements' bytes, the list of
# those heard, and over UDP on this computer (straight to 127.0.0.1, and by
# broadcast where a sandbox lets it through: skipped, saying why, where not)
cc_test(
    name = "Beacon_test",
    size = "small",
    srcs = ["tests/Beacon_test.cpp"],
    deps = [
        ":network",
        ":network_padd",
        ":running_systems",
        "//projects/scratchpadd/basis",
        "@gtest//:gtest_main",
    ],
)

# The address a device shows others nearby (not a VPN's)
cc_test(
    name = "Sockets_test",
    size = "small",
    srcs = ["tests/Sockets_test.cpp"],
    deps = [
        ":network",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Loop_test",
    size = "small",
    srcs = ["tests/Loop_test.cpp"],
    deps = [
        ":network",
        "@gtest//:gtest_main",
    ],
)

# For the 3DS's Makefile builds (devkitpro_3ds_app's extra_srcs, with
# FOLDER/src in the Makefile's SOURCES)
filegroup(
    name = "sources",
    srcs = glob(["include/**", "src/**"]),
    visibility = ["//visibility:public"],
)
