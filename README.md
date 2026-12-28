# SAKBox

A Swiss-Army Knife Toolbox: a Bazel monorepo of C++ projects, examples, and the third-party libraries they use.

## Getting Started

**Prerequisites**

- [Bazelisk](https://github.com/bazelbuild/bazelisk) (recommended), which installs and runs the Bazel version pinned in `.bazelversion` (9.2.0). A plain Bazel 9 install also works.
- A compiler that accepts `-std=c++26`: a recent Xcode on macOS (tested with Apple clang 21), clang 19+ / gcc 14+ on Linux, or clang-cl 19+ on Windows.
  - Clang on Linux needs 19 or later with GCC's standard library (libstdc++ 14): libstdc++ declares `std::expected`, which the repo uses, only when the compiler reports full C++20 concepts (`__cpp_concepts >= 202002L`), and Clang 18 reports less. Ubuntu 24.04 has `clang-19` in its own archive.
  - The repo's own code (`projects/` and `tools/`) builds as C++26 (set in `.bazelrc`); libraries build in the standard their own builds give, usually C++17.
  - The code under `projects/` also builds with `-pedantic-errors` (no compiler extensions), `-Werror` (no warnings), `-Wsuggest-override` (overriding functions must say `override`) and `-Wnon-virtual-dtor` (a class with virtual functions has a virtual destructor); with Clang, also `-Wsuggest-destructor-override` (destructors too) and `-Wdocumentation` (doc comments must match the code). See [Code conventions](#code-conventions).
  - GCC doesn't have the Clang-only checks and rejects them as unknown options, so `.bazelrc` keeps them in a `clang` config: macOS turns it on itself (it always builds with Clang), and on Linux you add `--config=clang` when building with Clang, for example `bazel build --config=clang //...`.
  - These apply to the repo's own code only: external libraries' headers are included as system headers (`--features=external_include_paths`), so their warnings don't count against it.
- On Linux, the system packages listed under [Linux](#linux). On Windows, Visual Studio Build Tools with Clang, Git and Developer Mode (see [Windows](#windows)).
- Optional, for static analysis and formatting: clang-tidy and clang-format (18 or later, for `.clang-format-ignore`), which Xcode doesn't include. On macOS, `brew install llvm clang-format` (Homebrew keeps LLVM off your `PATH`, so your compiler stays Xcode's); on Linux, your distribution's `clang-tidy` and `clang-format` packages. See [Static analysis](#static-analysis), which also covers the optional pre-commit hook that checks both on each commit (`git config core.hooksPath tools/git_hooks`).
- For the 3DS and DS apps only: Docker (on macOS, `brew install colima docker`, then `colima start`). Its devkitPro toolchain and libraries come from devkitPro's Docker image, pinned by digest in `tools/devkitpro/defs.bzl`; nothing is installed on the machine (see [`tools/devkitpro`](tools/devkitpro/README.md)). Without Docker running, those targets fail with a message saying so. `bazel run` opens them in the Azahar (3DS) or melonDS (DS) emulator, which Bazel downloads and sets up too (see [`tools/azahar`](tools/azahar/README.md) and [`tools/melonds`](tools/melonds/README.md)). On a real 3DS, [`tools/fbi_install`](tools/fbi_install/README.md) installs them over Wi-Fi, and [`tools/console_log`](tools/console_log/README.md) reads a debug build's log (`bazel build -c dbg`) back over Wi-Fi.
- For the models from Blender only (`tools/assets`): nothing to install on macOS with Apple silicon or Linux x86-64; Bazel downloads Blender the first time a model is built (see [`tools/blender`](tools/blender/README.md); on Linux it needs the libraries in [Linux](#linux)). Intel Macs and Linux on ARM have no Blender build: point `--action_env=BLENDER` at a Blender, or leave those targets out (they're tagged `blender`).
- For the web build only (`--config=web`, see [`tools/web`](tools/web/README.md)): nothing to install. Bazel downloads Emscripten (the Bazel Central Registry's `emsdk`), with the Python and Node.js it runs on, the first time a web program is built; without `--config=web` the web's programs are skipped. To build with an emsdk of your own, see [Your own emsdk](tools/web/README.md#your-own-emsdk).
- Optional, to check a change on Linux from a Mac: Docker, which [`tools/linux_check`](tools/linux_check/README.md) uses to build and test the repo with GCC or Clang in a Linux container (see [Linux](#linux)); or Parallels Desktop with an Ubuntu or Windows 11 VM, which [`tools/vm_check`](tools/vm_check/README.md) uses the same way, also running the tests that open a window.

All other dependencies are declared in `MODULE.bazel` and downloaded by Bazel on the first build.

**Build, test and run**

``` bash
bazel build //...      # build everything
bazel test //...       # run all the tests
bazel run //projects/examples/precision_flight:precision_flight   # run one target
```

The first build takes a while, mostly to compile OpenCV and SDL2 (and on Linux the X11 and Wayland libraries GLFW and SDL2 build from source); later builds are cached. Arguments for the program go after `--`, e.g. `bazel run //projects/examples/camera:exampleCamera -- 1`.

## Projects

| Project | Description |
| --- | --- |
| [ScratchPadd](projects/scratchpadd/README.md) | Message passing and thread management between subsystems ("padds") of one process, with a scene layer that draws 3D the same way on desktops and (to come) the DS, and an ImGui debug UI. Demo: `bazel run //projects/scratchpadd/demo` |
| [flexmath](projects/flexmath/README.md) | Numeric precision that can change at runtime: fixed-point values, precision groups and powerup-style overrides |
| [Waffles](projects/waffles/README.md) | Mike Gashler's machine learning and data mining library (public domain), built with Bazel here. Includes its command-line tools (`learn`, `cluster`, `plot`, ...) and demos such as `chess` and `caronhill` |
| [Cyclone](projects/cyclone/README.md) | Ian Millington's rigid-body physics engine (MIT), maintained in SAKBox since upstream stopped in 2020. Includes a flexmath build in which every `real` is a `FlexReal`, and demos: `bazel run //projects/cyclone:<demo>` for `ballistic`, `bigballistic`, `blob`, `bridge`, `explosion`, `fireworks`, `flightsim`, `fracture`, `platform`, `ragdoll`, `sailboat` or `stack`. `flightsim_flex` is the flight sim at adjustable precision: `[` and `]` step it, N switches between stochastic, truncating and nearest rounding |
| [Cosmic Hex](projects/cosmic_hex/README.md) | An original space game of exploring, settling and trading on a hex board, 2 to 4 players. So far: the rules as plain C++ (every number in one settings table) and a simulator of bot games for tuning: `bazel run -c opt //projects/cosmic_hex/simulate` |
| [Animation lab](projects/animation_lab/README.md) | Motions made with physics on a desktop (Cyclone: a solved throw, a guided spring, a search for when there is no formula; flat or 3D) and baked into small path and timing curves the consoles play (ScratchPadd's `BakedMotion`) |
| [Game bots](projects/game_bots/README.md) | Computer players for any turn-based game: a random bot and ISMCTS (dice and hidden information, without peeking), difficulty by thinking time and deliberate mistakes, and simulated matches recorded as action logs |
| [Action log](projects/action_log/README.md) | A game as its starting state and the list of what happened (the dealer's rolls and draws included), written as text, replayed and checked with fingerprints: the base for saves, replays, recorded games, network sync and bots |
| [Hex grid](projects/hex_grid/README.md) | Hex-tile board maths: axial coordinates, neighbours, distances, rings, lines, rotation, a hexagon-shaped board, paths around obstacles, and screen layout; integer and the same everywhere, for Cosmic Hex |
| [Seeded random](projects/seeded_random/README.md) | A seeded random number generator (xoshiro128\*\*) that gives the same numbers on every platform, seeds as short codes to share (`K7QM-3XPA`), and named streams; used by Cyclone, by Waffles as an option, and by the games |
| data_dep_retriever | Small helper that finds a binary's data files (shaders, textures, ...) in Bazel's runfiles at runtime |

## Examples

Small programs under `projects/examples/`, mostly one per library. Run any of them with `bazel run <target>`.

| Example | Target | What it does |
| --- | --- | --- |
| [Precision Flight](projects/examples/precision_flight/README.md) | `//projects/examples/precision_flight:precision_flight` | Star Fox-style rail game built on flexmath and ScratchPadd, where powerups change numeric precision. `--autopilot` plays itself |
| Camera | `//projects/examples/camera:exampleCamera` | Live webcam feed with OpenCV and SDL2. M mirrors, Q quits; optional camera index argument |
| OpenGL tutorial | `//projects/examples/opengl_tutorial:opengl_tutorial` | GLFW/GLEW scene with a textured, lit pyramid; WASD and Space move the camera |
| [Models from Blender](projects/examples/blender_model/README.md) | `//projects/examples/blender_model` | Two models made in Blender, exported and cooked by the build ([`tools/assets`](tools/assets/README.md)), each beside the DS's version: one made by hand in Blender, one simplified by the build to its budget. Bazel downloads Blender (`//tools/blender`) |
| [Cyclone in padds](projects/examples/cyclone_padds/README.md) | `//projects/examples/cyclone_padds` | Cyclone's ragdoll with its physics and its window in separate ScratchPadd padds: fixed steps and sub-steps set by sliders, drawn blended between snapshots |
| Shader playground | `//projects/examples/shader_playground:shader_playground` | Shadertoy-style fragment shaders rendered through ScratchPadd |
| ImGui + SDL2 | `//projects/examples/imgui_sdl2:exampleImguiSDL2` | Dear ImGui's demo window on SDL2 and OpenGL 3 |
| SDL2 | `//projects/examples/sdl2:exampleSDL2` | Opens an SDL2 window and renders a blank streaming texture (a starting template) |
| PNG | `//projects/examples/png:examplePng` | libpng's `pngtest`: reads a PNG and writes it back out |
| Logging | `//projects/examples/logging:spd_example`, `:greet` | spdlog and fmt basics |
| Backtrace | `//projects/examples/backtrace:exampleBacktrace` | Prints a stack trace with backward-cpp |
| Tabulate | `//projects/examples/tabulate:exampleTabulate` | Formatted terminal tables |
| YAML table | `//projects/examples/yamltable:exampleYaml` | Parses YAML with rapidyaml and yaml-cpp and prints a table |
| [3DS read-controls](projects/examples/read-controls/README.md) | `//projects/examples/read-controls:read-controls` | Nintendo 3DS homebrew: shows the buttons pressed and the circle pad's position. Builds `read-controls.3dsx` and `read-controls.cia` using the devkitPro toolchain from `//tools/devkitpro`, which needs Docker; `bazel run` opens it in the Azahar emulator, which Bazel downloads (`//tools/azahar`); [`tools/fbi_install`](tools/fbi_install/README.md) installs it on a 3DS over Wi-Fi |
| [DS ScratchPadd demo](projects/scratchpadd/README.md#on-the-nintendo-3ds-and-ds) | `//projects/scratchpadd/ds/demo:scratchpadd-ds-demo` | Nintendo DS homebrew: the same padds on the DS (calico's threads), with AudioPadd on its hardware sound channels; SELECT shows every padd's controls as tabs. Built with the same Docker image; `bazel run` opens it in melonDS, which Bazel downloads (`//tools/melonds`) |
| [Cyclone on a DS](projects/cyclone/README.md#on-the-nintendo-ds) | `//projects/cyclone/ds:cyclone-ds-ragdoll` | Nintendo DS homebrew: Cyclone's ragdoll in a padd, timed, drawn with ScratchPadd's scene layer (the DS's 3D hardware) blended between steps; in real time at 30 steps a second, but for a few seconds lying awake before it sleeps. A resets it, X changes the sub-steps, Y switches between 30 and 60 steps a second, B turns blending off and on, SELECT shows every padd's controls as tabs |
| [Cyclone on a 3DS](projects/cyclone/README.md#on-the-nintendo-3ds) | `//projects/cyclone/3ds:cyclone-3ds-ragdoll` | Nintendo 3DS homebrew: the same ragdoll app as the DS's, Cyclone in float, drawn with ScratchPadd's scene layer (its 3DS backend, in stereo with the 3D slider), knocking through AudioPadd. `bazel run` opens it in Azahar; [`tools/fbi_install`](tools/fbi_install/README.md) installs it on a 3DS |
| [Models from Blender on a DS](projects/examples/blender_model/README.md#on-a-ds) | `//projects/examples/blender_model/ds:blender-model-ds` | Nintendo DS homebrew: the Blender example's models as the build cooked them for the DS, drawn with ScratchPadd's scene layer: a lit ship with its vertex colours, a solid and a translucent rock, lines and labels, and what each frame draws against the DS's limits. A shows the ship as a wireframe. Needs Blender, as the models do |
| [Models from Blender on a 3DS](projects/examples/blender_model/README.md#on-a-3ds) | `//projects/examples/blender_model/3ds:blender-model-3ds` | Nintendo 3DS homebrew: the Blender example's scene drawn by the scene layer's 3DS backend, in stereo with the 3D slider, with what each frame drew and how long it took. `bazel run` opens it in Azahar |
| [3DS ScratchPadd demo](projects/scratchpadd/README.md#on-the-nintendo-3ds-and-ds) | `//projects/scratchpadd/3ds/demo:scratchpadd-3ds-demo` | Nintendo 3DS homebrew: padds on their own threads, talking by messages, with AudioPadd playing through the 3DS's DSP (A, B, X play sounds; Y a tune; SELECT shows every padd's controls as tabs on the bottom screen). Built and run like read-controls |
| [3DS audio demo](projects/scratchpadd/README.md#audio) | `//projects/scratchpadd/audio/3ds/demo:scratchpadd-audio-3ds-demo` | Nintendo 3DS homebrew: ScratchPadd audio through the 3DS's DSP, playing a tune and chimes by itself, with the output's figures on screen. Built and run (`bazel run`) like read-controls |
| [3DS audio self-test](projects/scratchpadd/README.md#audio) | `//projects/scratchpadd/audio/3ds/selftest:scratchpadd-audio-selftest` | Nintendo 3DS homebrew: runs the ScratchPadd audio core's checks on the 3DS and times a mix, showing the results on screen and writing them to the SD card. Built and run (`bazel run`) like read-controls |
| [3DS scene benchmark](projects/scratchpadd/scene/3ds_benchmark/README.md) | `//projects/scratchpadd/scene/3ds_benchmark:scene-3ds-benchmark` | Nintendo 3DS homebrew: how many triangles the 3DS's GPU draws a frame at 60 and 30 fps, unlit and lit, small and large, mono and stereo, for the scene layer's 3DS budgets. Results on screen and the SD card. Built like read-controls |

## Third Party

`third_party/` holds Bazel build files for libraries that aren't in the [Bazel Central Registry](https://registry.bazel.build/); `MODULE.bazel` points each one at its upstream source. Libraries that are in the registry (fmt, googletest, Catch2, GLFW, GLEW, SDL2, OpenCV, zlib, libpng, yaml-cpp, rapidyaml, ...) are plain `bazel_dep`s, built by Bazel on every platform; nothing is built with CMake. OpenCV carries one patch (`third_party/opencv_clang_cl_arm64.patch`): its SIMD code for newer ARM features gets its `-march` flags for clang-cl too, which it lacked. glslang (compiled as C++17, as its own builds are) and SPIRV-Cross, which the scene layer's Metal backend translates shaders with, are among the former; Apple's metal-cpp is a `bazel_dep`.

## Editor Setup

Editors that use clangd (VS Code's clangd extension, CLion, Neovim, ...) need a `compile_commands.json` to know the include paths and C++26 flags Bazel uses. Generate it with:

``` bash
python3 tools/compile_commands/refresh.py
```

Re-run it after adding source files or changing BUILD deps, then restart clangd. The generated files are git-ignored.

To format C++ files with clang-format in the repo's style (see [Code conventions](#code-conventions)), run from the repo root:

``` bash
python3 tools/clang_format/format.py              # the C/C++ files you've changed (staged or not, and new files)
python3 tools/clang_format/format.py --all        # every C/C++ file under projects/
python3 tools/clang_format/format.py FILE ...     # just these files
python3 tools/clang_format/format.py --check      # list what needs formatting, change nothing (add --all for everything)
```

It leaves files in `.clang-format-ignore` alone. `clang-format -i FILE` does the same for one file. Editors that use clangd (VS Code, CLion, Neovim) read `.clang-format` too, so their Format Document or format-on-save gives the same result.

## Code conventions

**Comments and READMEs say why, with the measurement**, not when: "copied a word at a time (byte by byte took up to 30 ms on a DS)", not "(round 105)". The decisions that shape the project, with what was turned down, are in [`docs/decisions.md`](docs/decisions.md).

**Virtual functions use exactly one of `virtual`, `override` or `final`** (as the C++ Core Guidelines, C.128, and Google's style guide recommend):

| Write | When |
| --- | --- |
| `virtual` | Only where a virtual function is introduced, in the class that first declares it, including a base class's destructor: `virtual ~Base() = default;` |
| `override` | On every function that overrides one, destructors included: `void draw() override;`, `~Derived() override;` |
| `final` | Rarely, instead of `override`, to stop further overriding |

Never `virtual void draw() override;`: an override is already virtual, and the extra `virtual` hides whether a function is new or overriding. `override` also makes the compiler check that the function really overrides something, so a mistyped signature is an error rather than a function that's silently never called.

The build enforces it for everything under `projects/`: `-Wsuggest-override` makes an unmarked override an error, and with Clang `-Wsuggest-destructor-override` does the same for destructors. clang-tidy's `modernize-use-override` also flags a redundant `virtual` (see [Static analysis](#static-analysis)).

**Names follow these rules**, which clang-tidy checks (`readability-identifier-naming` in `.clang-tidy`; Waffles keeps its own, except SAKBox's tests of it):

| What | Style | Example |
| --- | --- | --- |
| Enumerators | PascalCase, no prefix | `Kind::PlayStation`, `Shading::Lit`, `Button::FaceBottom` |
| Named constants (`constexpr`, and global, static and class constants: fixed for the program's run) | `k` then PascalCase | `kGroups`, `kStickFull`, `Vector3::kGravity`, `Assets::kRock` |
| Private members | a trailing underscore | `workQueue_` |

An enumerator is always written after its enum's name, so it needs no mark; a constant often stands alone, so the `k` says it's fixed. ALL_CAPS is for macros only (the C++ Core Guidelines, Enum.5 and ES.9): enumerators in capitals collide with libraries' macros, as libnds' and libctru's `KEY_A` or Windows' `ERROR`. Leading underscores are never used: a name starting with an underscore and a capital, or containing two underscores, is reserved for the compiler and standard library everywhere, and one starting with an underscore at global scope. Generated constants follow the rules too: the asset cook's (`Assets::kRockTriangles`) and `embed_file`'s (`symbol = "kQuestrial"`).

**A class with virtual functions has a virtual destructor** (or a protected one, if it's never deleted through the base), as the C++ Core Guidelines (C.35) recommend: otherwise deleting a derived object through a base pointer, or destroying it where only the base is known, skips the derived part. The build's `-Wnon-virtual-dtor` makes a missing one an error under `projects/`, at the class itself. Clang has another check, applied where such an object is destroyed rather than where the class is declared, which only fired on Linux, where GCC's standard library destroys `std::variant` members that way; this one reports it everywhere.

**Doc comments must match the code they describe.** With Clang, the build's `-Wdocumentation` makes it an error (GCC has no such check), under `projects/`, for a Doxygen-style comment (`/** */` or `///`) to name a parameter the function doesn't have, to give a `@return` for a function returning `void`, or to contain broken HTML (write `\<pre\>` for a literal tag). It checks only the comments that exist: it doesn't require one on every function or every parameter, so a sentence saying what a function does and why is enough. When you rename or remove a parameter, update its `@param` too.

**C++ files are formatted with clang-format** in the repo's style (`.clang-format`): LLVM style with 100-column lines, which is how most of the code was already written.

- **Waffles keeps its own style** (tabs, braces on their own lines), set in `projects/waffles/.clang-format`. clang-format uses the nearest `.clang-format` above a file, so SAKBox's Waffles tests, which have their own in `projects/waffles/tests/`, use the repo style.
- **Third-party code kept as published** (libpng's `pngtest.cpp`, libctru's `read-controls` example, and the libraries bundled inside Waffles) is listed in `.clang-format-ignore`, so clang-format leaves it alone.
- **Where a layout matters more than the rule,** such as a table aligned in columns by hand, put `// clang-format off` and `// clang-format on` around it, each alone on its line (clang-format doesn't recognise the marker with text after it), with the reason in a comment above.
- **To format,** run `python3 tools/clang_format/format.py`, which formats the files you've changed ([Editor Setup](#editor-setup) has its options); the pre-commit hook checks it ([Checking each commit](#checking-each-commit)).

**Text files use LF line endings.** `.gitattributes` has Git store and check out every text file with LF on every platform, so an editor or script that rewrites a file can't change its endings. Git detects binary files and leaves them alone.

**Bazel libraries are named after what they hold.** A library built from one main source file is named after that file, spelled as it is: Waffles' `WImagePng.cpp` is `:WImagePng`, its `Gui.cpp` is `:Gui`. A library of many files is named after its folder (`:WClasses`, `:flexmath`), or, when that name is the folder's program, after what the files are together (`:flight_padds`, `:demo_padds`). Don't shorten a name to a category (`:png`, `:gui`): it hides what's inside and can be mistaken for a third-party library (`@libpng`).

**Command-line options: use [CLI11](https://github.com/CLIUtils/CLI11).** When a program needs options, add it from the Bazel Central Registry (`bazel_dep(name = "cli11", version = ...)` in `MODULE.bazel`; no `third_party/` file needed) in the same change as the program that uses it, rather than ahead of time. It's header-only with no dependencies, binds options straight to variables, and handles subcommands, validation and help text. For a program with only a few flags, cxxopts (also in the registry) is lighter. (Boost.ProgramOptions was a dependency of ScratchPadd until 2026-10, with nothing using it.)

**Test files are named `<Source>_test.cpp`**, after the file they test and spelled as it is: `FlexReal_test.cpp` tests `FlexReal.hpp`, `WMatrix_test.cpp` tests `WMatrix.h`, `core_test.cpp` tests Cyclone's `core.h`. A test of something that isn't one file (threading, the README's examples) is named after that: `Threading_test.cpp`, `Examples_test.cpp`. Its Bazel target has the same name (`:FlexReal_test`). This is the googletest and Bazel convention; it also sorts a test next to the code it tests. Libraries kept as published (libpng's `pngtest.cpp`, Waffles' own `src/test/`) keep their names.

**A test that needs something a machine may not have skips with `SKIP_OR_FAIL_WITHOUT`**, from [`projects/expected_capabilities`](projects/expected_capabilities/include/ExpectedCapabilities/ExpectedCapabilities.hpp), not `GTEST_SKIP`. Examples are a window, Vulkan, MIDI or a Metal device: `SKIP_OR_FAIL_WITHOUT("display", "no window to draw in: " + display.error())`. Without it the test skips, unless `SAKBOX_EXPECT` (a comma-separated list passed with `--test_env`) names the capability, in which case it fails instead.
- The checks set `SAKBOX_EXPECT` to what their machines have: `display,vulkan,midi` in both VMs, `vulkan` in the Docker containers. On a Mac, `.bazelrc` sets `display,vulkan,midi,metal` for every `bazel test`; for a run without a desktop (over SSH, say), pass `--test_env=SAKBOX_EXPECT=` to expect nothing.
- That catches a test skipping where it should run. A skipped test still counts as passed, so Bazel's summary hides it.
- The names in use are `display`, `vulkan`, `midi` and `metal`.
- Use `GTEST_SKIP` only for what a platform can't do at all, such as `sha2_test`'s 4 GiB length where `unsigned long` is 32 bits.

## Static analysis

[clang-tidy](https://clang.llvm.org/extra/clang-tidy/) checks the code for likely bugs, avoidable slowness and outdated C++, using the checks chosen (with the reasons for leaving some out) in [`.clang-tidy`](.clang-tidy). Among them is the Clang static analyzer (`clang-analyzer-*`), which follows each path through a function: use after free, null dereferences, leaks on an early return, values used uninitialised, division by zero, dead stores.

``` bash
python3 tools/compile_commands/refresh.py          # once, and after BUILD changes
python3 tools/clang_tidy/run.py                    # all the repo's own code
python3 tools/clang_tidy/run.py projects/cyclone   # one project
python3 tools/clang_tidy/run.py --fix projects/cyclone   # apply clang-tidy's fixes
python3 tools/clang_tidy/run.py --checks='-*,modernize-use-nullptr' --fix   # one check only
```

What it covers:

- **Every project of the repo's own** (`DEFAULT_PATHS` in `run.py`), and `tools/assets`. It skips `projects/examples/png/src/pngtest.cpp` (libpng's own test program, kept as published).
- **Tests are checked in a second pass** without `bugprone-unchecked-optional-access`: a test uses an optional after `ASSERT_TRUE(x)`, which ends the test if it's empty, but the check can't see that.
- **Only the repo's own files' findings count:** the analyzer follows paths into third-party and system headers, and those are dropped.
- **Waffles isn't yet under the analyzer** (`projects/waffles/.clang-tidy`): its first run found about 100 paths in Waffles' older code, to be gone through on their own.

It prints each finding once (a header's findings aren't repeated per file that includes it), then a count per check, and exits 1 if there are any. It finds clang-tidy on your `PATH`, in Homebrew's LLVM, or at `$CLANG_TIDY`. If a header can't be found, it stops and asks you to rebuild instead of listing findings: Bazel removes a dependency's headers from its output when a later build doesn't need them, and a file analysed without its headers gives wrong findings. Rebuild what you're checking (`bazel build //...`, or one project's targets) and run it again. Its findings are advice, not part of the build: review fixes before committing them, and rebuild and test afterwards.

### Sanitizers

The tests can run under AddressSanitizer and UndefinedBehaviorSanitizer (desktops; `.bazelrc`'s `asan-ubsan` config):

``` bash
bazel test --config=asan-ubsan //...
```

- **AddressSanitizer** stops a test at a read or write out of bounds, or after a free. (Leaks aren't checked: macOS has no leak checker on Apple silicon.)
- **UndefinedBehaviorSanitizer** stops it at signed overflow, a shift too far, a misaligned read or a bad cast: the bugs that behave on a Mac and not on an ARM console.
- Each stops at the first problem, with where it happened.
- Time limits are five times Bazel's usual under them (Waffles' whole suite takes about 7 minutes).

### Heap budgets

A console has a few hundred KB of heap to spare; a desktop has gigabytes, so running out never shows there. ScratchPadd's `MemoryStats::HeapBudget` holds a test to a console's share: while one is alive, allocating past its bytes fails with `std::bad_alloc`, as it would on a DS out of memory ([ScratchPadd's README](projects/scratchpadd/README.md#packages)). Cosmic Hex's `BoardPicture_test` holds the zoomed map to the DS's budget this way.

### Checking each commit

A git pre-commit hook in `tools/git_hooks/` checks that the C++ files you commit are formatted, then runs clang-tidy on them. Turn it on once per clone:

``` bash
git config core.hooksPath tools/git_hooks
```

Then each `git commit` checks the staged C++ files under `projects/`: it stops the commit if any isn't formatted as clang-format would write it (listing them; `python3 tools/clang_format/format.py` fixes them, and files in `.clang-format-ignore` pass), or if clang-tidy finds anything in them (in the projects the runner covers), listing the findings. Problems elsewhere don't block it. A staged header is checked through its project's source files, since clang-tidy only sees headers as part of a file that includes them. It takes about half a second for a source file and a few seconds for a header in a big project.

- It checks the files as they are on disk, so stage everything you mean to commit.
- `git commit --no-verify` skips it for one commit.
- Without clang-format installed, it skips the formatting check and says so. Without clang-tidy installed or a `compile_commands.json`, or with a stale build (headers missing), it says so and lets the commit through. A new source file isn't in `compile_commands.json` until you rerun `tools/compile_commands/refresh.py`; the hook tells you when it skips one.

### Before merging

The Mac's build and tests don't see everything: GCC warns about things Clang doesn't, Linux links each library on its own (a library calling code no target on the link line has fails there, and not on a Mac), and Windows has its own rules. So:

- **`tools/checks/full_check.sh [OUT_DIR]`** before every merge: the tests, the consoles' apps, Cosmic Hex's scripted play, and everything built with GCC on Linux in Docker (`tools/linux_check`'s `--build-only`, run beside the scripted play), with a summary in `OUT_DIR/summary.txt`. It also builds the web demo single-threaded and threaded (`--config=web`, `--config=proxy`) and runs its smoke test on each in the machine's Chrome or Chromium (Node and Playwright come through Bazel; without a browser the test skips: see `tools/web/README.md`). The Linux build needs Docker running; `LINUX=0` leaves it out, and `WEB=0` leaves out the web.
- **The VM checks** (`tools/vm_check`: `check.py ubuntu gcc`, `check.py ubuntu clang`, `check.py windows`) before merging anything that touches the build: `BUILD` files, `.bazelrc`, `MODULE.bazel`, toolchains, `tools/`, or which libraries depend on which. They run the window, Vulkan and MIDI tests the container can't, and Windows; on Ubuntu they also build the web and run its smoke test.
- **The VM checks once a week** too, changed build or not, so what comes in some other way (a test that only fails on Linux or Windows, an update to the VM's system) is found within the week rather than piling up.

### git blame past mechanical changes

`.git-blame-ignore-revs` lists commits that change many lines without changing what they do, such as renaming Waffles' `G` prefix to `W`, so `git blame` shows who last really changed each line. GitHub reads it itself; for a local checkout, turn it on once per clone:

``` bash
git config blame.ignoreRevsFile .git-blame-ignore-revs
```

Add a commit to it when it's a rename or reformatting of that kind (its full hash, with its title as a comment above), in a commit of its own after it.

## Platform Notes

Development and testing happen on **macOS** (Apple Silicon, Xcode).

**After updating Xcode**, builds can fail with `I/O exception during sandboxed execution: Running '.../xcode-locator <old version>' failed with code 1`: Bazel still has the old Xcode version recorded. `bazel fetch --configure --force` makes it look again (`bazel shutdown` alone isn't enough).

### Linux

Tested on 2026-10-21 with GCC 14 and with Clang 18 (`--config=clang`, on GCC 14's standard library, as Ubuntu sets it up), each on ARM64 in Docker: everything builds and all the tests pass, except the 3DS apps, which need Docker themselves (not available inside the container). Since the repo uses `std::expected`, Clang needs 19 (see the prerequisites); on 2026-12-06 everything built in Docker with GCC 14 and with Clang 19. Results that are exact on one platform can differ slightly on another; see [Floating-point results across platforms](#floating-point-results-across-platforms).

To repeat the check from macOS (or anywhere with Docker), use [`tools/linux_check`](tools/linux_check/README.md):

``` bash
python3 tools/linux_check/check.py gcc     # or clang
```

It builds and tests the repo inside a Linux container and prints Bazel's summary, including any test cases that skipped inside tests that passed (see [`tools/build_summary`](tools/build_summary/print_build_summary.py)). Give Docker enough memory (Colima: `colima start --memory 8`) or Bazel runs out.

The container has no display or MIDI system, so the tests that open a window are left out and the MIDI input test skips. It does have Vulkan (Mesa's lavapipe), so a Vulkan test that skips there fails instead (see [`SKIP_OR_FAIL_WITHOUT`](#code-conventions)). With Parallels Desktop, [`tools/vm_check`](tools/vm_check/README.md) runs the same build in an Ubuntu VM with a desktop, and those tests run too (tested on 2026-12-06 on Ubuntu 24.04 ARM64, with GCC 14 and Clang 19: everything builds and all the tests pass, but the two Metal tests, which skip off a Mac):

``` bash
python3 tools/vm_check/check.py ubuntu gcc   # or clang
```

Building with Clang on Linux yourself, add `--config=clang` (`bazel build --config=clang //...`) for the Clang-only checks (see the prerequisites in [Getting Started](#getting-started)); with GCC, nothing extra is needed. Bazelisk provides Bazel for x86-64 and ARM64 (including 64-bit Raspberry Pi OS). The windowing and OpenGL examples need the X11 and Mesa development packages, and ScratchPadd's MIDI input (RtMidi) needs ALSA's:

``` bash
sudo apt install libxinerama-dev libxrandr-dev libxcursor-dev libxi-dev \
                 libglu1-mesa-dev libgl1-mesa-dev libegl1-mesa-dev libasound2-dev
```

The Vulkan backend (`--//projects/scratchpadd/scene/desktop:backend=vulkan`, see [ScratchPadd](projects/scratchpadd/README.md)) loads Vulkan when the program runs, so it builds without these, but runs with Vulkan's loader and a driver. Mesa's drivers include lavapipe, which draws on the CPU where the GPU has no Vulkan driver (as in a VM or a container):

``` bash
sudo apt install libvulkan1 mesa-vulkan-drivers
```

Controllers are read through evdev ([`input`](projects/scratchpadd/input/README.md)), which needs read access to `/dev/input`: be in the `input` group (`sudo usermod -aG input $USER`, then log in again). Windows reads them through XInput, part of Windows, which sees Xbox pads (a PlayStation pad there needs Steam or DS4Windows).

`alsa/asoundlib.h: No such file or directory` means `libasound2-dev` is missing.

`Could NOT find OpenGL` means `libgl1-mesa-dev` is missing; `Could NOT find OpenGL (missing: EGL)` means `libegl1-mesa-dev` is. Package names can differ slightly between Ubuntu and Raspberry Pi OS.

Models from Blender ([`tools/assets`](tools/assets/README.md)) build on x86-64 only, as blender.org builds no Blender for Linux on ARM; Bazel downloads Blender, which needs these even run headless:

``` bash
sudo apt install libxkbcommon0 libxkbcommon-x11-0 libsm6 libice6 libxrender1 libxfixes3 \
                 libxxf86vm1 libwayland-client0 libdecor-0-0
```

### Windows

Builds with **clang-cl** (Clang with MSVC's command line and libraries), from Visual Studio 2022 Build Tools. Tested on 2026-12-06 on Windows 11 for ARM64, in a Parallels VM: everything builds, and the tests pass, the window tests too. What it needs:

- Visual Studio 2022 Build Tools with "Desktop development with C++", its ARM64 (or x64) tools and its Clang ("C++ Clang Compiler for Windows"), which brings clang-cl. Bazel finds them; set `BAZEL_VC` and `BAZEL_LLVM` if they're somewhere else.
- Git for Windows: Bazel runs its build steps' shell commands with Git's bash (set `BAZEL_SH` to its `bash.exe`).
- Python (for the repo's tools), and Bazelisk.
- **Developer Mode** on (Settings, System, For developers): it lets an ordinary account make symbolic links, which Bazel's runfiles (the files a test reads) and rules_python's tools are made of.
- Short paths: Windows' limit is 260 characters, so point Bazel's output somewhere short, `bazel --output_user_root=C:\b test //...`.
- Programs and tests with "setup", "install", "update" or "patch" anywhere in their names (`Setup_test`, `GameSetup_test`) don't run: Windows takes an executable with such a name and no manifest for an installer and asks for elevation (error 740). Name them otherwise (Cosmic Hex's rules test their setup in `GameStart_test`).
- "undeclared inclusion(s)" for a header that has just moved to another library: Bazel leaves the old copy in its output, and Windows, where it has no sandbox, finds that one. `bazel clean` clears it (`tools/vm_check` does so by itself).

`.bazelrc` turns on its `clang_cl` config on Windows: the clang-cl toolchain (`//tools/windows:clang_cl`), the few flags clang-cl spells its own way (`/clang:-std=c++26` for the repo's own code, `-Werror=pedantic` in place of `-pedantic-errors`), `M_PI` and the other maths constants (`_USE_MATH_DEFINES`), runfiles, and the Clang-only checks. Code that divides 128-bit integers (flexmath's `FlexPoint`) links Clang's runtime helpers, which lld-link doesn't add itself (`//tools/windows:clang_builtins`).

Everything builds on Windows. The MIDI input test plays on a loopback pair made with [Windows MIDI Services](https://aka.ms/midi)' console, which needs Windows 11 24H2 or later and its tools (`tools/vm_check`'s `--setup` installs them); without them it skips.

To check a change on Windows from a Mac with Parallels, see [`tools/vm_check`](tools/vm_check/README.md): `python3 tools/vm_check/check.py windows`.

### Floating-point results across platforms

Left to themselves, the same code gives slightly different floating-point results on different platforms, so an exact value recorded on one (a test's expected number, a hash of a rendered image) can fail on another. The repo's build deals with the two main causes, so the physics (Cyclone, and flexmath's `FlexReal`) gives the same results to the last bit on macOS and Linux, with Clang or GCC, on ARM64 or x86-64.

**Why results differ:**

- **Fused multiply-add.** Clang turns `a * b + c` into one fused instruction, rounded once (`-ffp-contract=on` is its default). GCC in strict ISO mode, as here (`-std=c++26`), keeps a separate multiply and add, rounded twice. Both are allowed by the language, but the last bit differs.
- **The maths library.** `sin`, `cos`, `exp`, `pow`, `atan2` and the like come from the platform (Apple's libm, glibc on Linux, Microsoft's CRT), and aren't required to be correctly rounded, so each gets the last bit wrong on different inputs. On CORE-MATH's lists of hard inputs, Apple's libm gives a different double from the correctly rounded one for a quarter of `sin`'s and one in twelve of `pow`'s. `sqrt` and the basic arithmetic are exact under IEEE 754 and don't vary.
- **Code generation** may also differ (the order of operations once vectorised, for example), though without `-ffast-math` compilers keep to the source's order.

Most code never notices a last-bit difference, but chaotic simulations amplify it. The Waffles jumper demo's simulation, when it ran on Bullet, gave a jump height of 0.6288 with Apple clang and 0.6318 with GCC 14 on Linux, and 0.6229 with Apple clang with fused multiply-adds off: fusion alone changed the result, and the maths library (or code generation) accounted for the rest.

**How the build makes them match:**

1. **No fused multiply-adds anywhere:** `build --copt=-ffp-contract=off` (and `--host_copt`, for tools run during the build) in `.bazelrc`, external libraries included. Never use `-ffast-math`, which allows reordering.
2. **Correctly rounded maths functions:** `//projects/flexmath:correctly_rounded` (`<CorrectlyRounded.hpp>`) gives [CORE-MATH](https://core-math.gitlabpages.inria.fr/)'s `sin`, `cos`, `exp`, `log`, `pow`, `atan2`, `asin` and `acos`. Correct rounding has one right answer for every input, so every platform agrees. Cyclone's `real_sin` and friends (`precision.h`) and `FlexReal`'s `flex_sin` and friends use them. See [flexmath's Determinism](projects/flexmath/README.md#determinism).
3. **A pinned result checks it:** the Waffles jumper's test expects the hand-made policy's jump height to the last bit (`0x1.e31ed4f90cc96p-2`, 0.4718 m), and passes on macOS with Apple clang and on Linux with GCC 14 and Clang, on ARM64 and on x86-64 (`tools/linux_check`, whose `--x86-64` runs it under Docker's emulation).

What it doesn't cover:

- **Code calling `std::sin` and the like directly** gets the system's functions: Waffles' learners, ScratchPadd, the demos' drawing. Use `CorrectlyRounded.hpp` where results must match across machines.
- **The DS and 3DS builds** (devkitPro's Makefiles, not Bazel) keep their own compiler settings and newlib's maths; Cyclone's single-precision build, which the DS uses, calls `sinf` and friends.
- **Windows:** CORE-MATH uses `__int128`, which MSVC lacks (see [flexmath's Portability](projects/flexmath/README.md#portability)).

It costs a little speed: unfused arithmetic is slightly slower, and correctly rounded functions can be slower than the system's.
