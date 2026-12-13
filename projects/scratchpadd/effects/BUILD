load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")

# Small effects on a 3D board (Effects/*.hpp): a pool of particles with a
# fixed budget (ParticlePool), puffs of dust made of them (Puffs), and soft
# shadow blobs under what stands or flies over a table (ShadowBlob). No
# allocation once made, and nothing drawn here: an app draws what they say
# with its renderer.
cc_library(
    name = "effects",
    srcs = [
        "src/Puffs.cpp",
        "src/ShadowBlob.cpp",
    ],
    hdrs = [
        "include/ScratchPadd/Effects/ParticlePool.hpp",
        "include/ScratchPadd/Effects/Puffs.hpp",
        "include/ScratchPadd/Effects/ShadowBlob.hpp",
    ],
    strip_include_prefix = "include/",
    visibility = ["//visibility:public"],
    deps = ["//projects/scratchpadd/scene"],
)

# The sources, for the consoles' Makefile builds (the 3DS's Cosmic Hex, and
# the DS's measuring build)
filegroup(
    name = "sources",
    srcs = glob(["include/**", "src/**"]),
    visibility = ["//visibility:public"],
)

[cc_test(
    name = name,
    size = "small",
    srcs = ["tests/%s.cpp" % name],
    deps = [
        ":effects",
        "@gtest//:gtest_main",
    ],
) for name in [
    "ParticlePool_test",
    "Puffs_test",
    "ShadowBlob_test",
]]
