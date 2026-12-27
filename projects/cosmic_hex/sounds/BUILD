load("//projects/scratchpadd/audio/sound_files:sound_pack.bzl", "sound_pack")

# The sounds folder: a person's own sounds and tunes for the game, in place of
# the ones it makes (README.md says how). Nothing here needs changing to add
# one: every file is given to the packer, whatever it's called, so a wrong
# name is said. (Not a hidden one, which a Mac makes by itself, nor one in a
# folder inside this one, for keeping what isn't in use.)
FILES = glob(
    ["*"],
    allow_empty = True,
    exclude = [
        ".*",
        "BUILD",
        "README.md",
    ],
)

exports_files(["README.md"])

# What each platform plays (GameSoundSamples::Packs), and the game's own
# sounds alone, as if there were no files here: the tests of those use it,
# so they hold whatever's in the folder
[sound_pack(
    name = name,
    files = files,
    packer = "//projects/cosmic_hex/handheld:pack_sounds",
    platform = platform,
    symbol = symbol,
    visibility = ["//projects/cosmic_hex:__subpackages__"],
    deps = [
        "//projects/cosmic_hex/handheld:sound_table",
        "//projects/scratchpadd/audio/made_sounds_pcm16:made_sounds_ima_adpcm",
    ],
) for name, platform, symbol, files in [
    ("ds", "ds", "kDs", FILES),
    ("3ds", "3ds", "kThreeDs", FILES),
    ("desktop", "desktop", "kDesktop", FILES),
    ("made", "ds", "kMade", []),
]]

# How a file will be heard on each platform, before the game's built:
#   bazel run //projects/cosmic_hex/sounds:hear -- FILE [NAME]
alias(
    name = "hear",
    actual = "//projects/cosmic_hex/handheld:hear",
)
