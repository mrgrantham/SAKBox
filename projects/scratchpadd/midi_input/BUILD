load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# The MidiInput message: all a padd needs to hear MIDI from keyboards
cc_library(
    name = "midi_input_messages",
    hdrs = ["include/ScratchPadd/MidiInput/MidiInput.hpp"],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = ["//projects/scratchpadd/audio:audio_midi_event"],
)

# MidiInputPadd: MIDI from keyboards and controllers, through the ports of
# its platform (MidiPorts.hpp): RtMidi's on desktops, the browser's Web MIDI on
# the web
cc_library(
    name = "midi_input",
    srcs = select({
        "@platforms//os:emscripten": ["src/MidiPortsWeb.cpp"],
        "//conditions:default": ["src/MidiPortsRtMidi.cpp"],
    }),
    hdrs = [
        "include/MidiInputPadd.hpp",
        "include/ScratchPadd/MidiInput/MidiPorts.hpp",
        "include/ScratchPadd/MidiInput/WebMidi.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = [
        ":midi_input_messages",
        "//projects/scratchpadd/audio:audio_messages",
        "//projects/scratchpadd/basis",
    ] + select({
        "@platforms//os:emscripten": [],
        "//conditions:default": ["@rtmidi"],
    }),
)

# MidiInputPadd with the web's port, built on a desktop so its test runs
# there
cc_library(
    name = "midi_input_with_web_port",
    testonly = True,
    srcs = ["src/MidiPortsWeb.cpp"],
    hdrs = [
        "include/MidiInputPadd.hpp",
        "include/ScratchPadd/MidiInput/MidiPorts.hpp",
        "include/ScratchPadd/MidiInput/WebMidi.hpp",
    ],
    strip_include_prefix = "include/",
    deps = [
        ":midi_input_messages",
        "//projects/scratchpadd/audio:audio_messages",
        "//projects/scratchpadd/basis",
    ],
)

# The web's port: messages the page hands it reach listening padds and
# AudioPadd's instrument
cc_test(
    name = "MidiPortsWeb_test",
    size = "small",
    srcs = ["tests/MidiPortsWeb_test.cpp"],
    deps = [
        ":midi_input_with_web_port",
        "//projects/scratchpadd/basis",
        "@gtest//:gtest_main",
    ],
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
