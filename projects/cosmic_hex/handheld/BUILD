load("@rules_cc//cc:defs.bzl", "cc_binary", "cc_library", "cc_test")
load("//projects/scratchpadd/audio/sound_files:sound_pack.bzl", "sound_pack")
load("//tools/embed_file:embed_file.bzl", "embed_file")

# The game's sounds as a table (GameSounds' moments, their names and how each
# plays; its tunes' names; each platform's share of memory for them), with no
# player: apart from the game, as the program that packs the sounds folder
# (//projects/cosmic_hex/sounds) takes its names from here, before the game's
# built with what it packs
cc_library(
    name = "sound_table",
    srcs = ["src/GameSounds.cpp"],
    hdrs = [
        "include/CosmicHex/Handheld/GameSoundSamples.hpp",
        "include/CosmicHex/Handheld/GameSounds.hpp",
        "include/CosmicHex/Handheld/GameTunes.hpp",
        "include/CosmicHex/Handheld/ShowLog.hpp",
        "include/CosmicHex/Handheld/SoundBudget.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = [
        "//projects/scratchpadd/audio:audio_messages",
        "//projects/scratchpadd/audio:audio_midi_event",
        "//projects/seeded_random",
    ],
)

# The sounds folder made into each platform's sounds: the program the build
# runs (//projects/cosmic_hex/sounds), and what it does, as a library for its
# tests and for `hear`
cc_library(
    name = "sounds_folder",
    srcs = ["tools/sounds_folder/PackSounds.cpp"],
    hdrs = ["tools/sounds_folder/PackSounds.hpp"],
    deps = [
        ":sound_table",
        "//projects/scratchpadd/audio:audio_made_sounds",
        "//projects/scratchpadd/audio:audio_midi_event",
        "//projects/scratchpadd/audio/made_sounds_pcm16:made_sounds_ima_adpcm",
        "//projects/scratchpadd/audio/sound_files",
        "//projects/scratchpadd/audio/wav_reader",
    ],
)

cc_binary(
    name = "pack_sounds",
    srcs = ["tools/sounds_folder/pack_sounds.cpp"],
    visibility = ["//projects/cosmic_hex/sounds:__pkg__"],
    deps = [":sounds_folder"],
)

# Cosmic Hex as the consoles play it, without the console: the game at the
# table (people and bots, the dealer, the action log) and the board's 3D
# pieces. Built and tested on the Mac; the 3DS app (../3ds) builds these
# sources with its own (source/).
cc_library(
    name = "handheld",
    srcs = [
        "src/BoardButtons.cpp",
        "src/BoardFocus.cpp",
        "src/BoardMotion.cpp",
        "src/BoardPick.cpp",
        "src/BoardPicture.cpp",
        "src/RecipePixels.cpp",
        "src/RollDice.cpp",
        "src/BoardPieces.cpp",
        "src/BadgeShape.cpp",
        "src/CameraRig.cpp",
        "src/BottomScreen.cpp",
        "src/BottomScreenDpad.cpp",
        "src/BuildMenu.cpp",
        "src/CardChoices.cpp",
        "src/CardFace.cpp",
        "src/CardsHeld.cpp",
        "src/ChoiceScreens.cpp",
        "src/ButtonMenu.cpp",
        "src/DiceExits.cpp",
        "src/DicePieces.cpp",
        "src/Discovery.cpp",
        "src/FootButtons.cpp",
        "src/GameSettings.cpp",
        "src/GameShows.cpp",
        "src/GameShowsLog.cpp",
        "src/GameSoundSamples.cpp",
        "src/GameSoundsPlayer.cpp",
        "src/GameTunes.cpp",
        "src/HowToPlay.cpp",
        "src/JoinScreen.cpp",
        "src/LobbyScreen.cpp",
        "src/MenuPicture.cpp",
        "src/MoveSpots.cpp",
        "src/OtherPlayers.cpp",
        "src/PlanetFlourish.cpp",
        "src/PlayersPanel.cpp",
        "src/PassAndPlay.cpp",
        "src/PassScreen.cpp",
        "src/PeopleScreen.cpp",
        "src/Pickers.cpp",
        "src/PlayerNames.cpp",
        "src/PointsBars.cpp",
        "src/ResultsScreen.cpp",
        "src/ScreenFlow.cpp",
        "src/ScreenPictures.cpp",
        "src/ScorePops.cpp",
        "src/ScriptedGame.cpp",
        "src/ScriptedPlayer.cpp",
        "src/Seating.cpp",
        "src/SettingsScreen.cpp",
        "src/ShipCloseUp.cpp",
        "src/ShowCamera.cpp",
        "src/ShowLog.cpp",
        "src/StartMenu.cpp",
        "src/TableGame.cpp",
        "src/TableLobby.cpp",
        "src/TableSnapshot.cpp",
        "src/Tips.cpp",
        "src/TopShows.cpp",
        "src/TopShowsDiscovery.cpp",
        "src/TopShowsFirstRoll.cpp",
        "src/TopShowsHomePay.cpp",
        "src/TopShowsRollPay.cpp",
        "src/TradeArrival.cpp",
        "src/TradeRoom.cpp",
        "src/TurnLog.cpp",
        "src/WaitingWords.cpp",
        "src/WinCelebration.cpp",
    ],
    hdrs = [
        "include/CosmicHex/Handheld/BadgeShape.hpp",
        "include/CosmicHex/Handheld/BannerQueue.hpp",
        "include/CosmicHex/Handheld/BoardButtons.hpp",
        "include/CosmicHex/Handheld/BoardFocus.hpp",
        "include/CosmicHex/Handheld/BoardMotion.hpp",
        "include/CosmicHex/Handheld/BoardPick.hpp",
        "include/CosmicHex/Handheld/BoardPicture.hpp",
        "include/CosmicHex/Handheld/BoardPieces.hpp",
        "include/CosmicHex/Handheld/BottomScreen.hpp",
        "include/CosmicHex/Handheld/BoardView.hpp",
        "include/CosmicHex/Handheld/BuildMenu.hpp",
        "include/CosmicHex/Handheld/CameraRig.hpp",
        "include/CosmicHex/Handheld/CardChoices.hpp",
        "include/CosmicHex/Handheld/CardFace.hpp",
        "include/CosmicHex/Handheld/CardPlaces.hpp",
        "include/CosmicHex/Handheld/CardsHeld.hpp",
        "include/CosmicHex/Handheld/ChoiceScreens.hpp",
        "include/CosmicHex/Handheld/ButtonMenu.hpp",
        "include/CosmicHex/Handheld/DesktopKeys.hpp",
        "include/CosmicHex/Handheld/DiceExits.hpp",
        "include/CosmicHex/Handheld/DicePieces.hpp",
        "include/CosmicHex/Handheld/FootButtons.hpp",
        "include/CosmicHex/Handheld/GameWords.hpp",
        "include/CosmicHex/Handheld/DesignScale.hpp",
        "include/CosmicHex/Handheld/Discovery.hpp",
        "include/CosmicHex/Handheld/GameSettings.hpp",
        "include/CosmicHex/Handheld/GameShows.hpp",
        "include/CosmicHex/Handheld/HowToPlay.hpp",
        "include/CosmicHex/Handheld/JoinScreen.hpp",
        "include/CosmicHex/Handheld/LobbyScreen.hpp",
        "include/CosmicHex/Handheld/MenuPicture.hpp",
        "include/CosmicHex/Handheld/MoveSpots.hpp",
        "include/CosmicHex/Handheld/Pickers.hpp",
        "include/CosmicHex/Handheld/OtherPlayers.hpp",
        "include/CosmicHex/Handheld/PassAndPlay.hpp",
        "include/CosmicHex/Handheld/PassScreen.hpp",
        "include/CosmicHex/Handheld/PeopleScreen.hpp",
        "include/CosmicHex/Handheld/PlanetFlourish.hpp",
        "include/CosmicHex/Handheld/PlayerNames.hpp",
        "include/CosmicHex/Handheld/PlayersPanel.hpp",
        "include/CosmicHex/Handheld/Palette.hpp",
        "include/CosmicHex/Handheld/PointsBars.hpp",
        "include/CosmicHex/Handheld/Presses.hpp",
        "include/CosmicHex/Handheld/ResultsScreen.hpp",
        "include/CosmicHex/Handheld/Platform.hpp",
        "include/CosmicHex/Handheld/PlatformProfile.hpp",
        "include/CosmicHex/Handheld/RecipePixels.hpp",
        "include/CosmicHex/Handheld/RollDice.hpp",
        "include/CosmicHex/Handheld/ScreenFlow.hpp",
        "include/CosmicHex/Handheld/ScreenPictures.hpp",
        "include/CosmicHex/Handheld/ScorePops.hpp",
        "include/CosmicHex/Handheld/ScriptedGame.hpp",
        "include/CosmicHex/Handheld/ScriptedPlayer.hpp",
        "include/CosmicHex/Handheld/Seating.hpp",
        "include/CosmicHex/Handheld/SettingsScreen.hpp",
        "include/CosmicHex/Handheld/ShowCamera.hpp",
        "include/CosmicHex/Handheld/ShowSounds.hpp",
        "include/CosmicHex/Handheld/ShipCloseUp.hpp",
        "include/CosmicHex/Handheld/ShowTimes.hpp",
        "include/CosmicHex/Handheld/StartMenu.hpp",
        "include/CosmicHex/Handheld/TableGame.hpp",
        "include/CosmicHex/Handheld/TableLobby.hpp",
        "include/CosmicHex/Handheld/TableNearby.hpp",
        "include/CosmicHex/Handheld/TableMessages.hpp",
        "include/CosmicHex/Handheld/TableSnapshot.hpp",
        "include/CosmicHex/Handheld/Tips.hpp",
        "include/CosmicHex/Handheld/TipsAndHint.hpp",
        "include/CosmicHex/Handheld/TopShows.hpp",
        "include/CosmicHex/Handheld/TextMeasure.hpp",
        "include/CosmicHex/Handheld/TradeArrival.hpp",
        "include/CosmicHex/Handheld/TradeRoom.hpp",
        "include/CosmicHex/Handheld/TurnLog.hpp",
        "include/CosmicHex/Handheld/WaitingWords.hpp",
        "include/CosmicHex/Handheld/WinCelebration.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//projects/cosmic_hex:__subpackages__", "//projects/animation_lab:__pkg__"],
    deps = [
        ":sound_table",
        "//projects/scratchpadd/audio:audio_messages",
        "//projects/scratchpadd/banner",
        "//projects/scratchpadd/buttons",
        "//projects/scratchpadd/on_screen_keyboard",
        "//projects/scratchpadd/still_frames",
        "//projects/scratchpadd/canvas",
        "//projects/scratchpadd/scene/overlay_text",
        "//projects/scratchpadd/motion",
        "//projects/scratchpadd/utilities",  # (GameClock: the game's and the shows' clocks)
        "//projects/action_log",
        "//projects/cosmic_hex/art",
        "//projects/cosmic_hex/dice",
        "//projects/cosmic_hex/rules",
        "//projects/game_bots",
        "//projects/hex_grid",
        "//projects/scratchpadd/scene",
        "@stb",
        "//projects/scratchpadd/texture_recipe",
        "//projects/seeded_random",
        "//projects/scratchpadd/audio/wav_reader",
        # (the game's sounds, and the sounds folder's, as a desktop plays them)
        "//projects/cosmic_hex/sounds:desktop",
    ],
)

# The game's drawing on the top screen, the code that calls a renderer: the
# views over the board (TopViews), the HUD (Hud), where cards go on the
# screen (CardPlaces) and the pictures loaded once (GamePictures). What
# uses it links a renderer too: a backend (on desktops,
# //projects/scratchpadd/scene/desktop), as the scene layer's programs do.
# Kept apart from the game so that what doesn't draw links no renderer: on
# Linux, a test linking a library that calls one, with no backend, doesn't
# link. The consoles build these sources with the rest (src/).
cc_library(
    name = "drawing",
    srcs = [
        "src/CardPlaces.cpp",
        "src/GamePictures.cpp",
        "src/Hud.cpp",
        "src/TopViews.cpp",
        "src/TopViewsCards.cpp",
        "src/TopViewsDiscovery.cpp",
        "src/TopViewsDrawing.hpp",
        "src/TopViewsFirstRoll.cpp",
        "src/TopViewsHomePay.cpp",
        "src/TopViewsOtherPlayer.cpp",
        "src/TopViewsPiles.cpp",
        "src/TopViewsRoll.cpp",
    ],
    hdrs = [
        "include/CosmicHex/Handheld/CardPlaces.hpp",
        "include/CosmicHex/Handheld/GamePictures.hpp",
        "include/CosmicHex/Handheld/Hud.hpp",
        "include/CosmicHex/Handheld/TopViews.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/art",
        "//projects/cosmic_hex/dice",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/banner",
        "//projects/scratchpadd/motion",
        "//projects/scratchpadd/picture_slot",
        "//projects/scratchpadd/scene",
    ],
)

# A desktop's tile faces drawn at the size its window shows them (SharpFaces)
cc_library(
    name = "sharp_faces",
    hdrs = ["include/CosmicHex/Handheld/SharpFaces.hpp"],
    strip_include_prefix = "include/",
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = ["//projects/scratchpadd/scene"],
)

# The DS's measuring build's readout (FrameMeter: cosmic-hex-ds-watch-effects)
cc_library(
    name = "frame_meter",
    hdrs = ["include/CosmicHex/Handheld/FrameMeter.hpp"],
    strip_include_prefix = "include/",
    visibility = ["//projects/cosmic_hex:__subpackages__"],
)

# The board's touches (TableEffects): the dice rolled on the table, their
# dust and a ship's as it lands, and the soft shadows' sizes. A desktop's
# and a 3DS's (its Makefile stages ScratchPadd's effects); a DS's program
# leaves it out (its source builds to nothing there) but in the measuring
# build, cosmic-hex-ds-watch-effects.
cc_library(
    name = "table_effects",
    srcs = ["src/TableEffects.cpp"],
    hdrs = ["include/CosmicHex/Handheld/TableEffects.hpp"],
    strip_include_prefix = "include/",
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/dice",
        "//projects/scratchpadd/effects",
        "//projects/scratchpadd/scene",
    ],
)

# The app's parts that need no console (source/): the table's padd and its
# messages, the menus, the memory readout, the screens' sizes, the demo that
# drives the screens (DemoRunPadd). Built on
# the Mac only so clang-tidy can check them (compile_commands.json); the
# consoles build every file in source/ with their Makefiles. ScreenPadd
# isn't here: it draws on a console's screens (its Display, ConsoleScreens'
# nds.h or 3ds.h) and the rocket the console build cooks with Blender.
cc_library(
    name = "app_parts",
    # (its headers by name, as the app's own files include them)
    includes = ["source"],
    srcs = [
        "source/DemoRunPadd.cpp",
        "source/MemoryReadout.cpp",
        "source/MenuScreens.cpp",
        "source/TablePadd.cpp",
    ],
    hdrs = [
        "source/AppBasics.hpp",
        "source/DemoRunPadd.hpp",
        "source/MemoryReadout.hpp",
        "source/MenuScreens.hpp",
        "source/ScreenLayout.hpp",
        "source/TablePadd.hpp",
    ],
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/canvas",
        "//projects/scratchpadd/input",
        "//projects/scratchpadd/on_screen_keyboard",
        "//projects/scratchpadd/owner_name",
        "//projects/scratchpadd/storage",
        "@spdlog",
    ],
)

# The app's screens (ScreenPadd, in source/) on a desktop: the consoles'
# own code, its two screens two windows (console_screens:desktop), for
# the desktop app (../desktop). Tagged blender: the title's rocket is
# Blender's
cc_library(
    name = "screens",
    srcs = [
        "source/BoardDrawing.cpp",
        "source/GameFlow.cpp",
        "source/ScreenPadd.cpp",
        "source/ShowsOverBoard.cpp",
        "source/TouchPanel.cpp",
    ],
    hdrs = ["source/ScreenPadd.hpp"],
    includes = ["source"],
    tags = ["blender"],
    target_compatible_with = ["@platforms//os:macos"],
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = [
        ":app_parts",
        ":drawing",
        ":frame_meter",
        ":handheld",
        ":sharp_faces",
        ":table_effects",
        "//projects/cosmic_hex/art",
        "//projects/cosmic_hex/dice",
        "//projects/cosmic_hex/models:rocket",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/audio:audio_messages",
        "//projects/scratchpadd/banner",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/canvas",
        "//projects/scratchpadd/console_screens:desktop",
        "//projects/scratchpadd/input",
        "//projects/scratchpadd/input:game_padd",
        "//projects/scratchpadd/motion",
        "//projects/scratchpadd/picture_slot",
        "//projects/scratchpadd/scene",
        "//projects/scratchpadd/scene/desktop",
        "//projects/scratchpadd/startup_splash",
        "//projects/scratchpadd/still_frames",
        "//projects/scratchpadd/storage",
        "//projects/scratchpadd/storage:storage_padd",
        "//projects/scratchpadd/title_scene",
        "//projects/scratchpadd/utilities",
    ],
)

# The sources, for the consoles' Makefile builds (the app's own in source/)
filegroup(
    name = "sources",
    srcs = glob([
        "include/**",
        "src/**",
        "source/**",
    ]),
    visibility = ["//visibility:public"],
)

cc_test(
    name = "TableGame_test",
    size = "medium",
    srcs = ["tests/TableGame_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Palette_test",
    size = "small",
    srcs = ["tests/Palette_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BoardPieces_test",
    size = "small",
    srcs = ["tests/BoardPieces_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BoardMotion_test",
    size = "small",
    srcs = ["tests/BoardMotion_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "CameraRig_test",
    size = "small",
    srcs = ["tests/CameraRig_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ShipCloseUp_test",
    size = "small",
    srcs = ["tests/ShipCloseUp_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "CardFace_test",
    size = "small",
    srcs = ["tests/CardFace_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

# The game's pictures loaded with the DS's texture memory emulated: needs a
# window (tagged display), as Renderer_test does
cc_test(
    name = "GamePictures_test",
    size = "small",
    srcs = ["tests/GamePictures_test.cpp"],
    tags = ["display"],
    deps = [
        ":drawing",
        ":handheld",
        "//projects/expected_capabilities",
        "//projects/scratchpadd/scene/desktop",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BoardPicture_test",
    size = "small",
    srcs = ["tests/BoardPicture_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        "//projects/scratchpadd/memory_stats:counting_allocator",  # (heap budgets)
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "MoveSpots_test",
    size = "small",
    srcs = ["tests/MoveSpots_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "StartMenu_test",
    size = "small",
    srcs = ["tests/StartMenu_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "DicePieces_test",
    size = "small",
    srcs = ["tests/DicePieces_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ScreenFlow_test",
    size = "small",
    srcs = ["tests/ScreenFlow_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TableGameArena_test",
    size = "medium",
    srcs = ["tests/TableGameArena_test.cpp"],
    deps = [
        ":handheld",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/memory_stats:counting_allocator",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "PlatformProfile_test",
    size = "small",
    srcs = ["tests/PlatformProfile_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BoardView_test",
    size = "small",
    srcs = ["tests/BoardView_test.cpp"],
    deps = [
        ":handheld",
        "//projects/scratchpadd/scene/ds:display_list",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BuildMenu_test",
    size = "small",
    srcs = ["tests/BuildMenu_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "//projects/game_bots",
        "//projects/seeded_random",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "CardPlaces_test",
    size = "small",
    srcs = ["tests/CardPlaces_test.cpp"],
    deps = [
        ":drawing",
        ":handheld",
        "//projects/scratchpadd/scene/desktop",  # (links a renderer; draws nothing)
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Hud_test",
    size = "small",
    srcs = ["tests/Hud_test.cpp"],
    deps = [
        ":drawing",
        ":handheld",
        "//projects/scratchpadd/scene/desktop",  # (links a renderer; draws nothing)
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "PointsBars_test",
    size = "small",
    srcs = ["tests/PointsBars_test.cpp"],
    deps = [
        ":drawing",
        ":handheld",
        "//projects/scratchpadd/scene/desktop",  # (links a renderer; draws nothing)
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Pickers_test",
    size = "small",
    srcs = ["tests/Pickers_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "//projects/game_bots",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ChoiceScreens_test",
    size = "small",
    srcs = ["tests/ChoiceScreens_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        ":test_tables",
        "//projects/scratchpadd/scene/overlay_text",
        "@gtest//:gtest_main",
    ],
)

# The other players docked at a glance (PlayersPanel): the layout for one to
# three other players, the counts drawn, and the key that redraws it
cc_test(
    name = "PlayersPanel_test",
    size = "small",
    srcs = ["tests/PlayersPanel_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        "//projects/scratchpadd/scene/overlay_text",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BoardFocus_test",
    size = "small",
    srcs = ["tests/BoardFocus_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "//projects/seeded_random",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BottomScreen_test",
    size = "small",
    srcs = ["tests/BottomScreen_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        ":test_tables",
        "//projects/game_bots",
        "//projects/seeded_random",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BoardPick_test",
    size = "small",
    srcs = ["tests/BoardPick_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "SharpFaces_test",
    size = "small",
    srcs = ["tests/SharpFaces_test.cpp"],
    deps = [
        ":sharp_faces",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "FrameMeter_test",
    size = "small",
    srcs = ["tests/FrameMeter_test.cpp"],
    deps = [
        ":frame_meter",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TableEffects_test",
    size = "small",
    srcs = ["tests/TableEffects_test.cpp"],
    deps = [
        ":table_effects",
        ":test_tables",
        "//projects/cosmic_hex/dice",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "DesktopKeys_test",
    size = "small",
    srcs = ["tests/DesktopKeys_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "//projects/scratchpadd/input",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Presses_test",
    size = "small",
    srcs = ["tests/Presses_test.cpp"],
    deps = [
        ":handheld",
        "//projects/scratchpadd/input",
        "@gtest//:gtest_main",
    ],
)


cc_test(
    name = "ScreenPictures_test",
    size = "small",
    srcs = ["tests/ScreenPictures_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "CardsHeld_test",
    size = "small",
    srcs = ["tests/CardsHeld_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "OtherPlayers_test",
    size = "small",
    srcs = ["tests/OtherPlayers_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TradeRoom_test",
    size = "small",
    srcs = ["tests/TradeRoom_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TradeArrival_test",
    size = "small",
    srcs = ["tests/TradeArrival_test.cpp"],
    deps = [
        ":handheld",
        "//projects/scratchpadd/scene/overlay_text",
        "//projects/scratchpadd/utilities",  # (GameClock: Animations Quick)
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Discovery_test",
    size = "small",
    srcs = ["tests/Discovery_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "PlanetFlourish_test",
    size = "small",
    srcs = ["tests/PlanetFlourish_test.cpp"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/art",
        "//projects/scratchpadd/scene",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "Seating_test",
    size = "small",
    srcs = ["tests/Seating_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

# A whole game of people passing the console round, every state the
# screens would get checked for another's cards
cc_test(
    name = "PassAndPlay_test",
    size = "medium",
    srcs = ["tests/PassAndPlay_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "PeopleScreen_test",
    size = "small",
    srcs = ["tests/PeopleScreen_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        "@gtest//:gtest_main",
    ],
)

# A game between devices on the touch panel: the lobby, and joining
cc_test(
    name = "LobbyScreens_test",
    size = "small",
    srcs = ["tests/LobbyScreens_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        "//projects/cosmic_hex/rules",
        "//projects/scratchpadd/on_screen_keyboard",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "PlayerNames_test",
    size = "small",
    srcs = ["tests/PlayerNames_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TopShows_test",
    size = "small",
    srcs = ["tests/TopShows_test.cpp"],
    deps = [
        ":handheld",
        "//projects/scratchpadd/utilities",  # (GameClock: Animations Quick)
        "@gtest//:gtest_main",
    ],
)

# Games played on to where the handheld's tests want them, a table with
# you at it, and a state as the screens get it (tests/TestTables.hpp)
cc_library(
    name = "test_tables",
    testonly = True,
    srcs = ["tests/TestTables.cpp"],
    hdrs = ["tests/TestTables.hpp"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/rules",
        "//projects/game_bots",
        "//projects/seeded_random",
    ],
)

# The pictures the handheld's tests draw for a person to look at: written
# out, and each console's screen in its own font (tests/TestPictures.hpp)
cc_library(
    name = "test_pictures",
    testonly = True,
    srcs = ["tests/TestPictures.cpp"],
    hdrs = ["tests/TestPictures.hpp"],
    deps = ["//projects/scratchpadd/scene/overlay_text"],
)

# The stage's shows driven with snapshots on the test's own clock: the
# table held until a show has shown, one show over the board at a time,
# banners queuing, B ending only what animates
cc_test(
    name = "GameShows_test",
    size = "small",
    srcs = ["tests/GameShows_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "GameTunes_test",
    size = "small",
    srcs = ["tests/GameTunes_test.cpp"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/sounds:made",
        "//projects/scratchpadd/audio:audio_made_sounds",
        "//projects/scratchpadd/audio:audio_midi_event",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "GameSounds_test",
    size = "small",
    srcs = ["tests/GameSounds_test.cpp"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/sounds:made",
        "//projects/scratchpadd/audio:sound_measures",
        "@gtest//:gtest_main",
    ],
)

# The planets' own sounds with their pictures, and a DS's notes for them
# through its AudioPadd's player, its channels a recording
cc_test(
    name = "PlanetSounds_test",
    size = "small",
    srcs = ["tests/PlanetSounds_test.cpp"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/sounds:made",
        "//projects/scratchpadd/audio:hardware_channels_audio_padd",
        "@gtest//:gtest_main",
    ],
)

# The sounds folder: a person's files made into each platform's sounds and
# tunes, and what's said when one can't be
cc_test(
    name = "SoundsFolder_test",
    size = "small",
    srcs = ["tests/SoundsFolder_test.cpp"],
    deps = [
        ":handheld",
        ":sounds_folder",
        "//projects/scratchpadd/audio:audio_core",
        "//projects/scratchpadd/audio/sound_files:test_files",
        "@gtest//:gtest_main",
    ],
)

# ...its README: a line for every moment and tune, and its numbers right
cc_test(
    name = "SoundsReadme_test",
    size = "small",
    srcs = ["tests/SoundsReadme_test.cpp"],
    deps = [
        ":handheld",
        ":sounds_folder",
        ":sounds_readme",
        "@gtest//:gtest_main",
    ],
)

# (compiled in, so it's found the same on every computer)
embed_file(
    name = "sounds_readme",
    testonly = True,
    src = "//projects/cosmic_hex/sounds:README.md",
    namespace = "CosmicHex::SoundsFolder::Readme",
    symbol = "kReadme",
)

# ...and as it's built: test files made in code, packed by the same rule as
# the game's folder (//projects/cosmic_hex/sounds) and compiled in
cc_binary(
    name = "write_test_sounds",
    testonly = True,
    srcs = [
        "tests/sounds_folder/TestSounds.hpp",
        "tests/sounds_folder/write_test_sounds.cpp",
    ],
    deps = ["//projects/scratchpadd/audio/sound_files:test_files"],
)

TEST_SOUNDS = [
    "test_sounds/banner.wav",
    "test_sounds/dice-throw.ds.wav",
    "test_sounds/dice-throw.wav",
    "test_sounds/tap.wav",
    "test_sounds/title.mid",
]

genrule(
    name = "test_sounds",
    testonly = True,
    outs = TEST_SOUNDS,
    cmd = "$(location :write_test_sounds) $(OUTS)",
    tools = [":write_test_sounds"],
)

[sound_pack(
    name = "test_sounds_" + platform,
    testonly = True,
    files = TEST_SOUNDS,
    packer = ":pack_sounds",
    platform = platform,
    symbol = symbol,
    deps = [
        ":sound_table",
        "//projects/scratchpadd/audio/made_sounds_pcm16:made_sounds_ima_adpcm",
    ],
) for platform, symbol in [
    ("ds", "kDs"),
    ("3ds", "kThreeDs"),
]]

cc_test(
    name = "SoundsFolderBuilt_test",
    size = "small",
    srcs = [
        "tests/SoundsFolderBuilt_test.cpp",
        "tests/sounds_folder/TestSounds.hpp",
    ],
    deps = [
        ":handheld",
        ":test_sounds_3ds",
        ":test_sounds_ds",
        "//projects/scratchpadd/audio/sound_files:test_files",
        "@gtest//:gtest_main",
    ],
)

# The game's sounds, and the folder's, held to each platform's share of main
# memory for them (SoundBudget): a DS's by what a DS keeps for them (counted
# on it: //projects/cosmic_hex/ds:cosmic-hex-ds-bench), checked still true by
# the same count here (the counting allocator); the 3DS's and a desktop's by
# what the mixer keeps for them at their rates
cc_test(
    name = "GameSoundsMemory_test",
    size = "small",
    srcs = [
        "source/SoundsMemory.hpp",
        "tests/GameSoundsMemory_test.cpp",
    ],
    deps = [
        ":handheld",
        ":sounds_folder",
        "//projects/cosmic_hex/sounds:3ds",
        "//projects/cosmic_hex/sounds:ds",
        "//projects/cosmic_hex/sounds:made",
        "//projects/scratchpadd/audio:audio_core",
        "//projects/scratchpadd/audio:audio_made_sounds",
        "//projects/scratchpadd/audio:hardware_channels_audio_padd",
        "//projects/scratchpadd/audio/made_sounds_pcm16:made_sounds_ima_adpcm",
        "//projects/scratchpadd/basis",
        "//projects/scratchpadd/memory_stats:counting_allocator",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ScriptedPlayer_test",
    size = "small",
    srcs = ["tests/ScriptedPlayer_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TableSnapshot_test",
    size = "small",
    srcs = ["tests/TableSnapshot_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "CardChoices_test",
    size = "small",
    srcs = ["tests/CardChoices_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "BoardButtons_test",
    size = "small",
    srcs = ["tests/BoardButtons_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ButtonMenu_test",
    size = "small",
    srcs = ["tests/ButtonMenu_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

# The discovery's words and tile laid out on each handheld's screen in its
# font (no window needed): nothing overlaps
cc_test(
    name = "DiscoveryLayout_test",
    size = "small",
    srcs = ["tests/DiscoveryLayout_test.cpp"],
    deps = [
        ":drawing",
        ":handheld",
        "//projects/scratchpadd/scene/desktop",  # (links a renderer; draws nothing)
        "//projects/scratchpadd/scene/overlay_text",
        "@gtest//:gtest_main",
    ],
)

# The views over the board drawn through their timelines on a desktop's
# renderer (it needs a window): none may crash at any moment
# Another player's panel laid out on each handheld's screen in its font,
# and on screens of other shapes (no window needed), for hands from none to
# far more than show: nothing overlaps or leaves the screen
cc_test(
    name = "OtherPlayerLayout_test",
    size = "small",
    srcs = ["tests/OtherPlayerLayout_test.cpp"],
    deps = [
        ":drawing",
        ":handheld",
        "//projects/scratchpadd/scene/desktop",  # (links a renderer; draws nothing)
        "//projects/scratchpadd/scene/overlay_text",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TopViews_test",
    size = "small",
    srcs = ["tests/TopViews_test.cpp"],
    tags = ["display"],
    deps = [
        ":drawing",
        ":handheld",
        ":test_pictures",
        "//projects/expected_capabilities",
        "//projects/scratchpadd/banner",
        "//projects/scratchpadd/canvas",
        "//projects/scratchpadd/scene/desktop",
        "//projects/scratchpadd/scene/overlay_text",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "DiceExits_test",
    size = "small",
    srcs = ["tests/DiceExits_test.cpp"],
    deps = [
        ":handheld",
        ":table_effects",
        "//projects/cosmic_hex/dice",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "RollDice_test",
    size = "small",
    srcs = ["tests/RollDice_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ScorePops_test",
    size = "small",
    srcs = ["tests/ScorePops_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "WinCelebration_test",
    size = "small",
    srcs = ["tests/WinCelebration_test.cpp"],
    deps = [
        ":handheld",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "SettingsScreen_test",
    size = "small",
    srcs = ["tests/SettingsScreen_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        "@gtest//:gtest_main",
    ],
)

# What the scripted-play tests share: a game played, the short games'
# settings, the shows cut short unasked (tests/ScriptedRuns.hpp)
cc_library(
    name = "scripted_runs",
    testonly = True,
    srcs = ["tests/ScriptedRuns.cpp"],
    hdrs = ["tests/ScriptedRuns.hpp"],
    deps = [":handheld"],
)

# Short whole games (a home exhausted at 4 points, the win at 8; the rest
# the agreed rules) played through the app's own shows and touch panel,
# player 0 by the scripted player (ScriptedGame), many seeds a run: every
# show seen from its start to its end unless the player skipped it; and
# each cause of a show cut short, found by the runs, kept from coming back
cc_test(
    name = "ScriptedGame_test",
    size = "large",
    srcs = ["tests/ScriptedGame_test.cpp"],
    deps = [
        ":scripted_runs",
        "@gtest//:gtest_main",
    ],
)

# The short games played by the buttons alone: no taps, no stalls, every
# kind of move made
cc_test(
    name = "ScriptedGameButtons_test",
    size = "large",
    srcs = ["tests/ScriptedGameButtons_test.cpp"],
    deps = [
        ":scripted_runs",
        "//projects/cosmic_hex/rules",
        "@gtest//:gtest_main",
    ],
)

# The short games at the other paces: Quick, a DS's frames, watched, and a
# player pressing B
cc_test(
    name = "ScriptedGamePaces_test",
    size = "large",
    srcs = ["tests/ScriptedGamePaces_test.cpp"],
    deps = [
        ":scripted_runs",
        "@gtest//:gtest_main",
    ],
)

# The table's memory over a long game: what it keeps of the moves stays
# small (the counting allocator)
cc_test(
    name = "TableGameMemory_test",
    size = "small",
    srcs = ["tests/TableGameMemory_test.cpp"],
    deps = [
        ":handheld",
        "//projects/scratchpadd/memory_stats:counting_allocator",
        "@gtest//:gtest_main",
    ],
)

# Full-length games (the agreed rules' win at 12): run by hand before
# merging (manual: //... and the everyday run skip it)
cc_test(
    name = "ScriptedGameLong_test",
    size = "large",
    srcs = ["tests/ScriptedGameLong_test.cpp"],
    tags = ["manual"],
    deps = [
        ":scripted_runs",
        "@gtest//:gtest_main",
    ],
)

# The scripted runs over many seeds, a table of the shows cut short and why
# (bazel run //projects/cosmic_hex/handheld:scripted_play -- GAMES [FIRST_SEED])
cc_binary(
    name = "scripted_play",
    srcs = ["tools/scripted_play.cpp"],
    deps = [
        ":handheld",
        "//projects/cosmic_hex/sounds:ds",
        "//projects/scratchpadd/audio:hardware_channels_audio_padd",
        "//projects/scratchpadd/audio/wav_reader",
    ],
)

# The sounds reviewed: each moment's sound heard as each platform plays
# it and measured, as it was before the gentler pass (the tool keeps those
# recipes) and as the game makes it now, the other dice the owner may pick
# beside the game's, how often each repeats, and a turn heard in each
# (bazel run //projects/cosmic_hex/handheld:sound_review -- OUT_DIR [GAMES])
cc_binary(
    name = "sound_review",
    srcs = ["tools/sound_review/sound_review.cpp"],
    deps = [
        ":handheld",
        ":platform_renders",
        "//projects/cosmic_hex/sounds:made",
        "//projects/scratchpadd/audio:audio_made_sounds",
        "//projects/scratchpadd/audio/made_sounds_pcm16:made_sounds_ima_adpcm",
        "//projects/scratchpadd/audio/wav_reader",
    ],
)

# ...a sound as each platform plays it, and its measures
cc_library(
    name = "platform_renders",
    srcs = [
        "tools/sound_review/BeforeSounds.cpp",
        "tools/sound_review/BeforeSounds.hpp",
        "tools/sound_review/DiceVariants.cpp",
        "tools/sound_review/DiceVariants.hpp",
        "tools/sound_review/PlatformRenders.cpp",
        "tools/sound_review/SoundAnalysis.cpp",
        "tools/sound_review/Versions.cpp",
    ],
    hdrs = [
        "tools/sound_review/PlatformRenders.hpp",
        "tools/sound_review/SoundAnalysis.hpp",
        "tools/sound_review/Versions.hpp",
    ],
    deps = [
        ":handheld",
        "//projects/scratchpadd/audio:audio_core",
        "//projects/scratchpadd/audio:audio_made_sounds",
        "//projects/scratchpadd/audio:hardware_channels_audio_padd",
        "//projects/scratchpadd/audio/made_sounds_pcm16:made_sounds_ima_adpcm",
    ],
)

# A person's sound or tune heard as each platform will play it, before the
# game's built (//projects/cosmic_hex/sounds:hear, as its README says)
cc_binary(
    name = "hear",
    srcs = ["tools/sounds_folder/hear.cpp"],
    visibility = ["//projects/cosmic_hex/sounds:__pkg__"],
    deps = [
        ":handheld",
        ":platform_renders",
        ":sounds_folder",
        "//projects/scratchpadd/audio/wav_reader",
    ],
)

cc_test(
    name = "TurnLog_test",
    size = "small",
    srcs = ["tests/TurnLog_test.cpp"],
    deps = [
        ":handheld",
        ":test_tables",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "ResultsScreen_test",
    size = "small",
    srcs = ["tests/ResultsScreen_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        ":test_tables",
        "@gtest//:gtest_main",
    ],
)

# The first-time tips: taken once each, kept on the card, their moments,
# their notes inside the touch panel on both consoles
cc_test(
    name = "Tips_test",
    size = "small",
    srcs = ["tests/Tips_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        ":test_tables",
        "//projects/scratchpadd/scene/overlay_text",
        "@gtest//:gtest_main",
    ],
)

# How to play: its pages, paged by the buttons and touches, laid out above
# the foot on both consoles in their fonts
cc_test(
    name = "HowToPlay_test",
    size = "small",
    srcs = ["tests/HowToPlay_test.cpp"],
    deps = [
        ":handheld",
        ":test_pictures",
        "//projects/scratchpadd/scene/overlay_text",
        "@gtest//:gtest_main",
    ],
)
