"""sound_pack: a folder of a project's own sound files made into what one
platform plays, as a C++ library (see sound_files, and Cosmic Hex's
//projects/cosmic_hex/sounds for one in use)."""

load("@rules_cc//cc:defs.bzl", "cc_library")

def _packed_source_impl(ctx):
    args = ctx.actions.args()
    args.add(ctx.attr.platform)
    args.add(ctx.attr.symbol)
    args.add(ctx.outputs.out)

    # (each its own argument, so a file's name can have a space in it)
    args.add_all(ctx.files.files)
    ctx.actions.run(
        executable = ctx.executable.packer,
        arguments = [args],
        inputs = ctx.files.files,
        outputs = [ctx.outputs.out],
        mnemonic = "SoundPack",
        progress_message = "Packing the sounds for %s" % ctx.attr.platform,
    )

_packed_source = rule(
    implementation = _packed_source_impl,
    attrs = {
        "files": attr.label_list(allow_files = True),
        "out": attr.output(mandatory = True),
        "packer": attr.label(mandatory = True, executable = True, cfg = "exec"),
        "platform": attr.string(mandatory = True),
        "symbol": attr.string(mandatory = True),
    },
)

def sound_pack(name, files, packer, platform, symbol, visibility = None, testonly = False, **kwargs):
    """A cc_library, `name`, of what `platform` plays with `files`, and its
    source, `name`_source, for builds outside Bazel's C++ rules (the 3DS and
    DS apps). There's one source whatever is in the folder, so a file put
    there needs nothing here changed.

    Args:
      name: the library's.
      files: every file in the folder (a glob that takes any name, so the
        packer can say which it doesn't know).
      packer: the project's own program, which knows its names and limits:
        run as PACKER PLATFORM SYMBOL OUT.cpp FILES...
      platform: which platform's, as the packer names it.
      symbol: what the source defines.
      visibility: the library's and the source's.
      testonly: whether both are only for tests.
      **kwargs: the library's (its deps).
    """
    _packed_source(
        name = name + "_source",
        files = files,
        out = name + "_sounds.cpp",
        packer = packer,
        platform = platform,
        symbol = symbol,
        testonly = testonly,
        visibility = visibility,
    )
    cc_library(
        name = name,
        testonly = testonly,
        srcs = [name + "_source"],
        visibility = visibility,
        **kwargs
    )
