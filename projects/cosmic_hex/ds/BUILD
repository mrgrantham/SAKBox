load("//tools/devkitpro:defs.bzl", "devkitpro_nds_app")

# The app's sources, shared by the app and its watching build
SOURCES = {
    "//projects/cosmic_hex/handheld:sources": "cosmic_hex/handheld",
    "//projects/cosmic_hex/rules:sources": "cosmic_hex/rules",
    "//projects/cosmic_hex/dice:sources": "cosmic_hex/dice",
    "//projects/cosmic_hex/models:rocket_ds_sources": "assets",
    "//projects/scratchpadd/title_scene:sources": "scratchpadd/title_scene",
    "//projects/scratchpadd/memory_stats:sources": "scratchpadd/memory_stats",
    "//projects/scratchpadd/frame_arena:sources": "scratchpadd/frame_arena",
    "//projects/scratchpadd/motion:sources": "scratchpadd/motion",
    "//projects/scratchpadd/buttons:sources": "scratchpadd/buttons",
    "//projects/scratchpadd/canvas:sources": "scratchpadd/canvas",
    "//projects/scratchpadd/startup_splash:sources": "scratchpadd/startup_splash",
    "//projects/scratchpadd/owner_name:sources": "scratchpadd/owner_name",
    "//projects/scratchpadd/banner:sources": "scratchpadd/banner",
    "//projects/scratchpadd/on_screen_keyboard:sources": "scratchpadd/on_screen_keyboard",
    "//projects/scratchpadd/picture_slot:sources": "scratchpadd/picture_slot",
    "//projects/scratchpadd/still_frames:sources": "scratchpadd/still_frames",
    "//projects/scratchpadd/console_screens:sources": "scratchpadd/console_screens",
    "//projects/cyclone:sources": "cyclone",
    "//projects/cosmic_hex/art:sources": "cosmic_hex/art",
    "//projects/scratchpadd/texture_recipe:sources": "scratchpadd/texture_recipe",
    "//projects/action_log:sources": "action_log",
    "//projects/game_bots:sources": "game_bots",
    "//projects/hex_grid:sources": "hex_grid",
    "//projects/seeded_random:sources": "seeded_random",
    "//projects/flexmath:fixed_point_sources": "flexmath",
    "//projects/scratchpadd/debug_log:sources": "scratchpadd/debug_log",
    "//projects/scratchpadd/storage:sources": "scratchpadd/storage",
    "//projects/scratchpadd/input:sources": "scratchpadd/input",
    "//projects/scratchpadd/basis:sources": "scratchpadd/basis",
    "//projects/scratchpadd/messages:sources": "scratchpadd/messages",
    "//projects/scratchpadd/app_ended:sources": "scratchpadd/app_ended",
    "//projects/scratchpadd/handheld_controls:sources": "scratchpadd/handheld_controls",
    "//projects/scratchpadd/scene:sources": "scratchpadd/scene",
    "//projects/scratchpadd/scene/ds:sources": "scratchpadd/scene_ds",
    "//projects/scratchpadd/scene/overlay_text:sources": "scratchpadd/overlay_text",
    "@stb//:stb_easy_font.h": "third_party/stb",
    "//projects/scratchpadd/utilities:sources": "scratchpadd/utilities",
    "//projects/scratchpadd/ds/platform:sources": "scratchpadd_ds/platform",
    # AudioPadd on the DS's hardware channels, its instrument (IMA-ADPCM),
    # and the game's sounds
    "//projects/scratchpadd/audio:audio_padd_sources": "scratchpadd_audio",
    "//projects/scratchpadd/audio:audio_core_without_engine_sources": "scratchpadd_audio",
    "//projects/scratchpadd/audio/wav_reader:sources": "scratchpadd_audio_wav",
    "//projects/scratchpadd/audio/made_sounds_pcm16:ima_adpcm_sources": "scratchpadd_audio_ima_adpcm",
    "@tinysoundfont//:sources": "third_party/tinysoundfont",
    "//projects/cosmic_hex/handheld:sound_sources": "cosmic_hex/sounds",
    "@spdlog//:sources": "third_party/spdlog",
}

# Cosmic Hex on a Nintendo DS (../handheld/source/cosmic_hex_on_a_handheld.cpp,
# as the 3DS's ../3ds): the agreed rules, the bots thinking less, the board in
# 3D on the top screen (tiles in their face's colour: the scene layer's DS
# backend has no textures yet) and drawn flat on the bottom, to touch. Needs
# Docker running (see //tools/devkitpro); `bazel run` opens it in melonDS.
devkitpro_nds_app(
    name = "cosmic-hex-ds",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    extra_srcs = SOURCES,
)

# The bots' parts timed on their own (COSMIC_HEX_BENCH: CosmicHexBench.hpp),
# a table on the screen to compare melonDS with a DS (the
# emulator showed the bots about five times as fast as a DS)
devkitpro_nds_app(
    name = "cosmic-hex-ds-bench",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = ["COSMIC_HEX_BENCH"],
    extra_srcs = SOURCES,
    icon_letters = "CB",
)

# The same app watching four bots by itself (COSMIC_HEX_WATCH_AT_START), for
# unattended runs in an emulator or on a console
devkitpro_nds_app(
    name = "cosmic-hex-ds-watch",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = ["COSMIC_HEX_WATCH_AT_START"],
    extra_srcs = SOURCES,
    icon_letters = "CW",
)

# The watching build measuring the board's effects (COSMIC_HEX_EFFECTS_METER):
# a ship's puff of dust as it lands and soft shadows under the pieces, as
# the 3DS has them, with what the board's frames cost on the stage (the 3D's
# CPU time, the frame's period, the polygons: FrameMeter) and SELECT turning
# the effects off and on to compare. For a DS from the SD card, as melonDS
# doesn't model its caches; the other DS builds leave the effects out
devkitpro_nds_app(
    name = "cosmic-hex-ds-watch-effects",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = [
        "COSMIC_HEX_WATCH_AT_START",
        "COSMIC_HEX_EFFECTS_METER",
    ],
    extra_srcs = SOURCES | {
        "//projects/scratchpadd/effects:sources": "scratchpadd/effects",
    },
    icon_letters = "CE",
)

# The app playing itself (COSMIC_HEX_SCRIPTED_PLAY): player 0's taps and
# buttons from the scripted player (handheld's ScriptedPlayer), as the Mac's
# scripted runs make them, game after game, to watch the shows in melonDS
devkitpro_nds_app(
    name = "cosmic-hex-ds-scripted",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = ["COSMIC_HEX_SCRIPTED_PLAY"],
    extra_srcs = SOURCES,
    icon_letters = "CS",
)

# The app playing itself by the buttons alone (COSMIC_HEX_SCRIPTED_BUTTONS:
# the scripted player's buttons only), to watch the D-pad's pointer step
# over the board in melonDS
devkitpro_nds_app(
    name = "cosmic-hex-ds-scripted-buttons",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = [
        "COSMIC_HEX_SCRIPTED_PLAY",
        "COSMIC_HEX_SCRIPTED_BUTTONS",
    ],
    extra_srcs = SOURCES,
    icon_letters = "CB",
)

# The watching build with scripted taps (COSMIC_HEX_SCRIPTED_TAPS): the app
# taps its own bottom screen at set times (Show resources, open and closed),
# so screens reached by touch can be seen in melonDS
devkitpro_nds_app(
    name = "cosmic-hex-ds-taps",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = [
        "COSMIC_HEX_WATCH_AT_START",
        "COSMIC_HEX_SCRIPTED_TAPS",
    ],
    extra_srcs = SOURCES,
    icon_letters = "CT",
)
