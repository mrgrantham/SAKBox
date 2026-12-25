# SAKBox

A Bazel monorepo of C++26 projects that run on macOS, Linux, Windows, the web, the Nintendo 3DS and the DS. Many projects share it, so tools and libraries get general names and stay free of any one project's needs.

Read first: [`README.md`](README.md) (setup, conventions, platforms), the README of the project you're changing, and [`docs/decisions.md`](docs/decisions.md) before undoing something that looks odd. A project may have a `CLAUDE.md` of its own.

## Build, run, test

```sh
bazel build //projects/scratchpadd/...
bazel test //projects/scratchpadd/...
bazel run //projects/scratchpadd/demo
```

- Keep to `--jobs=6` or fewer: this is someone's working machine.
- The 3DS and DS apps need Docker running (`colima start`).
- After adding files or changing `BUILD` deps: `python3 tools/compile_commands/refresh.py`, or clang-tidy skips the new files.

## Which check, when

| Check | Covers | Doesn't cover | Run it |
| --- | --- | --- | --- |
| `bazel test` on what you changed | This machine | Every other platform | As you work |
| `tools/checks/full_check.sh` | All tests on this machine, Cosmic Hex's console apps and scripted games, the web demo, a build with GCC on Linux | Running the tests on Linux; anything on Windows | Once per branch, before merging (about 25 minutes) |
| `python3 tools/linux_check/check.py gcc` (or `clang`) | Build and tests on Linux, in Docker | Tests that open a window, MIDI | For a quick answer about Linux |
| `python3 tools/vm_check/check.py` with `ubuntu gcc`, `ubuntu clang`, then `windows` | Build and tests there, windows, Vulkan and MIDI too | 3DS and DS apps, models from Blender | All three before merging a change to the build, to ScratchPadd or to code that differs by platform, and once a week (5 to 10 minutes each) |

- Leave `full_check.sh`'s `JOBS` as it is. Its summary is in `/tmp/full_check/summary.txt`. When one step fails, fix it and run that step again, not the whole check.
- A pass on the Mac says nothing about Windows: name the platforms a change was checked on, and those it wasn't.
- The VMs are someone's own: no screenshots of the Windows desktop, and stop only what you started. `vm_check` puts a VM back as it was, unless you pass `--keep-running`.

## Seeing it run

**A visual change isn't done until it has been seen running**, on each platform it changes. Tests don't show what a person sees. Reviewers run the program too, rather than drawing their own version of it.

- **DS and 3DS:** `bazel run` on the app opens it in melonDS or Azahar, which Bazel downloads. Never run two emulators from one checkout at once: they share `.melonds` or `.azahar`.
- **Pictures and video:** Cosmic Hex on a Mac records itself (`--record`, in its `CLAUDE.md`). For an emulator, capture its window alone, never the whole screen.
- Emulators first, then the real console for what only it can tell (speed on a DS, Wi-Fi).

## Rules

- **Tests:** a test that needs a window, Vulkan or MIDI skips with `SKIP_OR_FAIL_WITHOUT`, not `GTEST_SKIP`. Put braces round a gtest macro under an `if` (GCC warns, and warnings are errors).
- **The same on every compiler:** don't draw random numbers in a function call's arguments, whose order the compiler picks. Use braces, or a line each.
- **Formatting:** `python3 tools/clang_format/format.py`, for C++ files only.
- **Docs:** what a project does goes in its README; a real choice goes in `docs/decisions.md`, newest first, with why and what was turned down. Say why, not when.
- **Dependencies:** discuss a new one before adding it.
- **Git:** work on a branch and stage files by path. The pre-commit hook (clang-format, clang-tidy) isn't skipped; it can take minutes. Never commit `.claude/settings*.json` or `.claude/worktrees`. Pushing and merging to `main` wait for the owner's yes.
