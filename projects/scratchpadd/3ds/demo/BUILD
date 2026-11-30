load("//tools/devkitpro:defs.bzl", "devkitpro_3ds_app")

# ScratchPadd on a Nintendo 3DS: padds on their own threads, talking by
# messages, with AudioPadd playing through the 3DS's DSP. Needs Docker
# running (see //tools/devkitpro); `bazel run` opens it in Azahar.
# Two builds of one source: the demo, and its -activity build, which opens
# the bottom screen's panel on the Activity tab from the start (to see its
# pixel graphs in an emulator without pressing anything)
[devkitpro_3ds_app(

    name = name,
    srcs = ["Makefile"] + glob(["source/**"]),
    extra_srcs = {
        "//projects/scratchpadd/debug_log:sources": "scratchpadd/debug_log",
        "//projects/scratchpadd/storage:sources": "scratchpadd/storage",
        "//projects/scratchpadd/network:sources": "scratchpadd/network",
        "//projects/scratchpadd/input:sources": "scratchpadd/input",
        "//projects/scratchpadd/basis:sources": "scratchpadd/basis",
        "//projects/scratchpadd/messages:sources": "scratchpadd/messages",
        "//projects/scratchpadd/handheld_controls:sources": "scratchpadd/handheld_controls",
        "//projects/scratchpadd/utilities:sources": "scratchpadd/utilities",
        "//projects/scratchpadd/handheld:sources": "scratchpadd/handheld",
        "//projects/scratchpadd/audio/made_sounds_pcm16:sources": "scratchpadd_audio_pcm16",
        "//projects/scratchpadd/audio:audio_padd_sources": "scratchpadd_audio",
        "//projects/scratchpadd/audio:audio_core_sources": "scratchpadd_audio",
        "//projects/scratchpadd/audio/wav_reader:sources": "scratchpadd_audio_wav", # (IMA-ADPCM)
        "//projects/scratchpadd/audio/3ds/output:ndsp_output_sources": "scratchpadd_audio_3ds/output",
        "@miniaudio//:sources": "third_party/miniaudio",
        "@tinysoundfont//:sources": "third_party/tinysoundfont",
        "@spdlog//:sources": "third_party/spdlog",
    },
    defines = defines,
) for name, defines in [
    ("scratchpadd-3ds-demo", []),
    ("scratchpadd-3ds-demo-activity", ["SAKBOX_OPEN_ACTIVITY"]),
]]
