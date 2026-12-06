load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")
load("//tools/lto:lto.bzl", "LTO_COPTS")

# Cosmic Hex's rules: plain C++, no screens or padds, described for the action
# log and the bots (see ../README.md and ../design.md)
cc_library(
    name = "rules",
    copts = LTO_COPTS,
    srcs = [
        "src/Board.cpp",
        "src/BuildingAndMoving.cpp",
        "src/Contracts.cpp",
        "src/Describe.cpp",
        "src/Exploring.cpp",
        "src/MoveCodec.cpp",
        "src/Production.cpp",
        "src/Rules.cpp",
        "src/RulesInternal.hpp",
        "src/Scoring.cpp",
        "src/Setup.cpp",
        "src/SettingsText.cpp",
        "src/Text.cpp",
        "src/Trading.cpp",
        "src/TradingRule.cpp",
        "src/Views.cpp",
    ],
    hdrs = [
        "include/CosmicHex/BotStyles.hpp",
        "include/CosmicHex/Describe.hpp",
        "include/CosmicHex/MoveCodec.hpp",
        "include/CosmicHex/Rules.hpp",
        "include/CosmicHex/TradingRule.hpp",
        "include/CosmicHex/Views.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = [
        "//projects/action_log",
        "//projects/game_bots",
        "//projects/hex_grid",
        "//projects/seeded_random",
    ],
)

# The sources, for a 3DS or DS build (devkitPro's Makefile builds, given
# these by extra_srcs, with action_log's, game_bots', hex_grid's and
# seeded_random's; add rules/include to the Makefile's INCLUDES and rules/src
# to its SOURCES)
filegroup(
    name = "sources",
    srcs = glob([
        "include/**",
        "src/**",
    ]),
    visibility = ["//visibility:public"],
)

# Games set up for the rules' tests, and the lookups they share
cc_library(
    name = "test_games",
    testonly = True,
    srcs = ["tests/TestGames.cpp"],
    hdrs = ["tests/TestGames.hpp"],
    deps = [
        ":rules",
        "//projects/game_bots",
        "//projects/hex_grid",
        "//projects/seeded_random",
        "@gtest",
    ],
)

cc_test(
    name = "Scoring_test",
    size = "small",
    srcs = ["tests/Scoring_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Describe_test",
    size = "small",
    srcs = ["tests/Describe_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Contracts_test",
    size = "small",
    srcs = ["tests/Contracts_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Production_test",
    size = "small",
    srcs = ["tests/Production_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Exploring_test",
    size = "small",
    srcs = ["tests/Exploring_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

# The game's setup. (Not Setup_test, nor anything with "setup", "install",
# "update" or "patch" anywhere in its name: Windows takes such a program
# for an installer and won't run it without elevation.)
cc_test(
    name = "GameStart_test",
    size = "small",
    srcs = ["tests/GameStart_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "//projects/hex_grid",
        "//projects/seeded_random",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Trading_test",
    size = "small",
    srcs = ["tests/Trading_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BuildingAndMoving_test",
    size = "small",
    srcs = ["tests/BuildingAndMoving_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Rules_test",
    srcs = ["tests/Rules_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Corners_test",
    srcs = ["tests/Corners_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TradingRule_test",
    size = "small",
    srcs = ["tests/TradingRule_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "StartCards_test",
    size = "small",
    srcs = ["tests/StartCards_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "//projects/game_bots",
        "//projects/seeded_random",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "StartMove_test",
    size = "small",
    srcs = ["tests/StartMove_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "//projects/hex_grid",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "NewShipsLeave_test",
    size = "small",
    srcs = ["tests/NewShipsLeave_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "//projects/game_bots",
        "//projects/seeded_random",
        "@gtest//:gtest_main",
    ],
)

# Each player's view of a game, fed the actions as they may see them, kept
# in step with the host's over thousands of quick seeded games
cc_test(
    name = "Views_test",
    size = "medium",
    shard_count = 4,
    srcs = ["tests/Views_test.cpp"],
    deps = [
        ":rules",
        ":test_games",
        "//projects/game_bots",
        "//projects/seeded_random",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "MoveCodec_test",
    size = "small",
    srcs = ["tests/MoveCodec_test.cpp"],
    deps = [
        ":rules",
        "@gtest//:gtest_main",
    ],
)
