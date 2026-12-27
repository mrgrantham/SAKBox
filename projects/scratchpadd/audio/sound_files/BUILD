load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# A project's own sound files made into what each platform plays, as it's
# built: WAV and MIDI files read (a person's, so nothing in them trusted),
# resampled, matched to the project's names, and written as C++ for the
# project to compile. On the build machine only; a project's own program
# gives it the names and the limits (Cosmic Hex's: //projects/cosmic_hex/sounds).
cc_library(
    name = "sound_files",
    srcs = [
        "src/CppSource.cpp",
        "src/Recording.cpp",
        "src/SoundFolder.cpp",
        "src/TuneFile.cpp",
    ],
    hdrs = [
        "include/ScratchPadd/Audio/SoundFiles/CppSource.hpp",
        "include/ScratchPadd/Audio/SoundFiles/Recording.hpp",
        "include/ScratchPadd/Audio/SoundFiles/SoundFolder.hpp",
        "include/ScratchPadd/Audio/SoundFiles/TuneFile.hpp",
    ],
    strip_include_prefix = "include",
    visibility = ["//visibility:public"],
    deps = ["//projects/scratchpadd/audio:audio_midi_event"],
)

# Sound files made in code, for the tests of what reads them, here and in
# the projects that use it
cc_library(
    name = "test_files",
    testonly = True,
    hdrs = ["tests/SoundTestFiles.hpp"],
    strip_include_prefix = "tests",
    visibility = ["//visibility:public"],
)

cc_test(
    name = "Recording_test",
    size = "small",
    srcs = ["tests/Recording_test.cpp"],
    deps = [
        ":sound_files",
        ":test_files",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "TuneFile_test",
    size = "small",
    srcs = ["tests/TuneFile_test.cpp"],
    deps = [
        ":sound_files",
        ":test_files",
        "//projects/scratchpadd/audio:audio_midi_event",
        "@gtest//:gtest_main",
    ],
)

cc_test(
    name = "SoundFolder_test",
    size = "small",
    srcs = ["tests/SoundFolder_test.cpp"],
    deps = [
        ":sound_files",
        "@gtest//:gtest_main",
    ],
)
