load("//tools/devkitpro:defs.bzl", "devkitpro_3ds_app")

# The app's sources, shared by the app and its watching build
SOURCES = {
    "//projects/cosmic_hex/handheld:sources": "cosmic_hex/handheld",
    "//projects/cosmic_hex/rules:sources": "cosmic_hex/rules",
    # A game between devices over Wi-Fi: the tables, the lobby, the beacon
    # (with the network's, below; the DS's app has neither)
    "//projects/cosmic_hex/net_play:sources": "cosmic_hex/net_play",
    "//projects/cosmic_hex/dice:sources": "cosmic_hex/dice",
    "//projects/cosmic_hex/models:rocket_3ds_sources": "assets",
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
    # (the board's effects: a ship's puff as it lands, soft shadows)
    "//projects/scratchpadd/effects:sources": "scratchpadd/effects",
    "//projects/scratchpadd/console_screens:sources": "scratchpadd/console_screens",
    "//projects/cyclone:sources": "cyclone",
    "//projects/cosmic_hex/art:sources": "cosmic_hex/art",
    "//projects/scratchpadd/texture_recipe:sources": "scratchpadd/texture_recipe",
    # (IntegerDivide.hpp, which the recipe drawer uses)
    "//projects/flexmath:fixed_point_sources": "flexmath",
    "//projects/action_log:sources": "action_log",
    "//projects/game_bots:sources": "game_bots",
    "//projects/hex_grid:sources": "hex_grid",
    "//projects/seeded_random:sources": "seeded_random",
    "//projects/scratchpadd/debug_log:sources": "scratchpadd/debug_log",
    "//projects/scratchpadd/storage:sources": "scratchpadd/storage",
    "//projects/scratchpadd/network:sources": "scratchpadd/network",
    "//projects/scratchpadd/input:sources": "scratchpadd/input",
    "//projects/scratchpadd/basis:sources": "scratchpadd/basis",
    "//projects/scratchpadd/messages:sources": "scratchpadd/messages",
    "//projects/scratchpadd/app_ended:sources": "scratchpadd/app_ended",
    "//projects/scratchpadd/handheld_controls:sources": "scratchpadd/handheld_controls",
    "//projects/scratchpadd/scene:sources": "scratchpadd/scene",
    "//projects/scratchpadd/scene/3ds:sources": "scratchpadd/scene_3ds",
    "//projects/scratchpadd/scene/overlay_text:sources": "scratchpadd/overlay_text",
    "//projects/scratchpadd/utilities:sources": "scratchpadd/utilities",
    "@stb//:stb_easy_font.h": "third_party/stb",
    # AudioPadd mixing through the 3DS's DSP, and the game's sounds
    "//projects/scratchpadd/audio:audio_padd_sources": "scratchpadd_audio",
    "//projects/scratchpadd/audio:audio_core_sources": "scratchpadd_audio",
    "//projects/scratchpadd/audio/wav_reader:sources": "scratchpadd_audio_wav", # (IMA-ADPCM)
    "//projects/scratchpadd/audio/3ds/output:ndsp_output_sources": "scratchpadd_audio_3ds/output",
    "@miniaudio//:sources": "third_party/miniaudio",
    "@tinysoundfont//:sources": "third_party/tinysoundfont",
    "//projects/cosmic_hex/handheld:sound_sources": "cosmic_hex/sounds",
    # (the instrument's note, a sound too: GameSoundSamples)
    "//projects/scratchpadd/audio/made_sounds_pcm16:ima_adpcm_sources": "scratchpadd_audio_ima_adpcm",
    "@spdlog//:sources": "third_party/spdlog",
}

# Cosmic Hex on a Nintendo 3DS (../handheld/source/cosmic_hex_on_a_handheld.cpp):
# the agreed rules, the bots, the board in 3D on the top screen, and play
# between devices over Wi-Fi (../net_play). Needs Docker running (see
# //tools/devkitpro); `bazel run` opens it in Azahar, and tools/fbi_install
# installs it on a 3DS. A debug build (-c dbg) serves its log on port 5005,
# the beacon's check of the network in it.
devkitpro_3ds_app(
    name = "cosmic-hex-3ds",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    extra_srcs = SOURCES,
    icon_letters = "CH",
)

# The same app watching four bots by itself (COSMIC_HEX_WATCH_AT_START), for
# unattended runs in an emulator or on a console
devkitpro_3ds_app(
    name = "cosmic-hex-3ds-watch",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = ["COSMIC_HEX_WATCH_AT_START"],
    extra_srcs = SOURCES,
    icon_letters = "CW",
)

# The watching build with what the board's frames cost on the stage
# (COSMIC_HEX_EFFECTS_METER: FrameMeter, the DS's -watch-effects build's
# readout; SELECT turns the board's effects off and on to compare), for
# measuring them on a 3DS
devkitpro_3ds_app(
    name = "cosmic-hex-3ds-watch-effects",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = [
        "COSMIC_HEX_WATCH_AT_START",
        "COSMIC_HEX_EFFECTS_METER",
    ],
    extra_srcs = SOURCES,
    icon_letters = "CE",
)

# The app playing a game between devices by itself, as the desktop app's
# --demo does (COSMIC_HEX_DEMO_HOST, COSMIC_HEX_DEMO_JOIN: DemoRunPadd),
# for Azahar, where nothing may tap for it: the host opens a table with the
# code K7QM and starts once two are in; the joiner picks the first table it
# hears nearby and types K7QM. Its people are then the scripted player.
# With the desktop app on the same network:
#   bazel run -c opt //projects/cosmic_hex/desktop:cosmic_hex -- --demo join --code K7QM
#   bazel run -c opt //projects/cosmic_hex/desktop:cosmic_hex -- --demo host --code K7QM --people 2
devkitpro_3ds_app(
    name = "cosmic-hex-3ds-demo-host",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = ["COSMIC_HEX_DEMO_HOST"],
    extra_srcs = SOURCES,
    icon_letters = "DH",
)

devkitpro_3ds_app(
    name = "cosmic-hex-3ds-demo-join",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = ["COSMIC_HEX_DEMO_JOIN"],
    extra_srcs = SOURCES,
    icon_letters = "DJ",
)

# The app playing itself by the buttons alone (COSMIC_HEX_SCRIPTED_PLAY and
# COSMIC_HEX_SCRIPTED_BUTTONS: the scripted player's buttons only), as the
# DS's cosmic-hex-ds-scripted-buttons, to watch the D-pad's pointer on the
# 3DS's larger touch panel in Azahar
devkitpro_3ds_app(
    name = "cosmic-hex-3ds-scripted-buttons",
    tags = ["blender"],  # (the title screen's rocket: tools/assets)
    srcs = ["Makefile"],
    defines = [
        "COSMIC_HEX_SCRIPTED_PLAY",
        "COSMIC_HEX_SCRIPTED_BUTTONS",
    ],
    extra_srcs = SOURCES,
    icon_letters = "CB",
)
