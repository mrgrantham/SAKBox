load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# The MidiInput message: all a padd needs to hear MIDI from keyboards
cc_library(
    name = "midi_input_messages",
    hdrs = ["include/ScratchPadd/MidiInput/MidiInput.hpp"],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = ["//projects/scratchpadd/audio:audio_midi_event"],
)

# MidiInputPadd: MIDI from keyboards and controllers, with RtMidi (desktops).
# On the web there's no RtMidi (Web MIDI is future work, see the doc), so the
# @rtmidi dep is dropped for the web arm.
cc_library(
    name = "midi_input",
    hdrs = ["include/MidiInputPadd.hpp"],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = select({
        "//tools/web:web": [
            ":midi_input_messages",
            "//projects/scratchpadd/audio:audio_messages",
            "//projects/scratchpadd/basis",
        ],
        "//conditions:default": [
            ":midi_input_messages",
            "//projects/scratchpadd/audio:audio_messages",
            "//projects/scratchpadd/basis",
            "@rtmidi",
        ],
    }),
)

cc_test(
    name = "MidiInputPadd_test",
    size = "small",
    srcs = ["tests/MidiInputPadd_test.cpp"],
    data = ["tests/tsan_suppressions.txt"],
    # Used when the test is built with ThreadSanitizer (see the file)
    env = {"TSAN_OPTIONS": "suppressions=projects/scratchpadd/midi_input/tests/tsan_suppressions.txt"},
    deps = [
        ":midi_input",
        "//projects/expected_capabilities",
        "//projects/scratchpadd/audio",
        "//projects/scratchpadd/basis",
        "@gtest//:gtest_main",
        "@rtmidi",
    ],
)
