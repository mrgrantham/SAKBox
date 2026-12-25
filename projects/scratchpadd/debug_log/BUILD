load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# An app's log, kept where it can be read afterwards (see README.md):
# - :log_server, a log kept in memory (LogBuffer) and served over the
#   network (LogServer, the network library's text stream on a loop of its
#   own), for a program without padds;
# - :debug_log, the Session an app opens: every ScratchPadd logger to a file
#   in the app's log folder (a Storage source), and besides, served over
#   Wi-Fi from a 3DS (read by tools/console_log) or the terminal on desktops.
cc_library(
    name = "log_server",
    srcs = [
        "src/server/LogBuffer.cpp",
        "src/server/LogServer.cpp",
    ],
    hdrs = [
        "include/ScratchPadd/DebugLog/LogBuffer.hpp",
        "include/ScratchPadd/DebugLog/LogServer.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = ["//projects/scratchpadd/network"],
)

cc_library(
    name = "debug_log",
    srcs = ["src/session/Session.cpp"],
    hdrs = [
        "include/ScratchPadd/DebugLog/LastWords.hpp",
        "include/ScratchPadd/DebugLog/LogBufferSink.hpp",
        "include/ScratchPadd/DebugLog/Session.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = [
        ":log_server",
        "//projects/scratchpadd/network",  # (the 3DS's log served over Wi-Fi)
        "//projects/scratchpadd/storage",
        "//projects/scratchpadd/utilities",
        "@spdlog",
    ],
)

cc_test(
    name = "Session_test",
    size = "small",
    srcs = ["tests/Session_test.cpp"],
    deps = [
        ":debug_log",
        "//projects/scratchpadd/network",  # (reading the served log)
        "//projects/scratchpadd/network:network_padd",  # (its padds' ports)
        "//projects/scratchpadd/storage",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "LogBuffer_test",
    size = "small",
    srcs = ["tests/LogBuffer_test.cpp"],
    deps = [
        ":debug_log",
        "@gtest//:gtest_main",
    ],
)

# The server on this machine
cc_test(
    name = "LogServer_test",
    size = "small",
    srcs = ["tests/LogServer_test.cpp"],
    deps = [
        ":log_server",
        "//projects/scratchpadd/network",
        "@gtest//:gtest_main",
    ],
)

# For the 3DS's and DS's Makefile builds (devkitpro_3ds_app's and
# devkitpro_nds_app's extra_srcs): everything (with the Makefile's SOURCES
# taking FOLDER/src/server and FOLDER/src/session), or the server alone
filegroup(
    name = "sources",
    srcs = glob(["include/**", "src/**"]),
    visibility = ["//visibility:public"],
)

filegroup(
    name = "server_sources",
    srcs = [
        "include/ScratchPadd/DebugLog/LogBuffer.hpp",
        "include/ScratchPadd/DebugLog/LogServer.hpp",
    ] + glob(["src/server/**"]),
    # (and the network library's, //projects/scratchpadd/network:sources)
    visibility = ["//visibility:public"],
)
