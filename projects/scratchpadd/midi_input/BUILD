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
# On the web there's no RtMidi -- the browser's MIDI is the Web MIDI API's
# onmidimessage stream -- so the @rtmidi dep is dropped for the web arm and
# src/MidiInputWeb.cpp's bridge (SCRATCHPADD_WEB_MIDI) feeds the port instead.
cc_library(
    name = "midi_input",
    srcs = select({
        "@platforms//os:emscripten": ["src/MidiInputWeb.cpp"],
        "//conditions:default": [],
    }),
    hdrs = ["include/MidiInputPadd.hpp"],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    # SCRATCHPADD_WEB_MIDI turns the header's web bridge on (the WebMidiIn, the
    # webFeed / webMidiEvent entry, the active_ / receivedCount_ statics). It's
    # propagated to consumers -- demo/web/main.cpp's proof needs it to see the
    # bridge's surface. The native arm has no bridge, so it's not defined there.
    defines = select({
        "@platforms//os:emscripten": ["SCRATCHPADD_WEB_MIDI"],
        "//conditions:default": [],
    }),
    deps = select({
        "@platforms//os:emscripten": [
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
