# Log: an app's log, kept where it can be read afterwards

An app opens a log `Session` in `main`, before its padds start. Every ScratchPadd logger then writes to a **file in the app's log folder**, named after the app (`<app>.log`, the five runs before kept as `<app>.1.log` to `<app>.5.log`). Each platform adds more:

| Platform | Besides the file | Log folder | How to read it |
| --- | --- | --- | --- |
| Desktops | The terminal, as always; and in a debug build (any build without `NDEBUG`, Bazel's default), kept in memory and served over the network as a 3DS's is, on the first free port of 5005 and 5009 to 5017 (so several apps can serve at once; 5006 to 5008 are left to [the network's other parts](../network/README.md), or a second app's log would keep a game on the computer from hosting), when the app lists a `NetworkPadd` | `~/Library/Logs/<app>/` on a Mac, `$XDG_STATE_HOME/<app>/` on Linux, `%LOCALAPPDATA%\<app>\logs\` on Windows | The terminal, or the file, or from another machine: `python3 tools/console_log/console_log.py --address HOST --port PORT`, the port the log's first line names (`logging to 192.168.4.20:5005, ...`) |
| 3DS | Kept in memory (the last 64 KB) and served over Wi-Fi on port 5005 by [`NetworkPadd`](../network/README.md) (a `StreamService`), while the padds run; the app lists a `NetworkPadd` | `sdmc:/3ds/<app>/logs/` | `python3 tools/console_log/console_log.py --3ds ADDRESS` ([`tools/console_log`](../../../tools/console_log/README.md)): what came before it connected, then each line as it's logged. Or the file, off the SD card |
| DS | Nothing (a DS Lite can't join a WPA2 network) | `fat:/data/<app>/logs/` | Off the flashcart's card |

The folders are [storage's](../storage/README.md#where-an-apps-files-go). The app's name is its BUILD target's (`AppInfo`), so `cyclone-ds-ragdoll` logs to `fat:/data/cyclone-ds-ragdoll/logs/cyclone-ds-ragdoll.log`. The first line says which app and build wrote it: `Cyclone ragdoll (cyclone-ds-ragdoll, debug build): logging to ...`.

The desktop apps open a session in every build. The console apps do so in a **debug build** (`bazel build -c dbg`), and show where on their screen. A release build on a console logs nothing: the screens are the app's, and a log costs a console time.

**All logging goes through here:** an app's logs, diagnostics included, are written with ScratchPadd's loggers into this `Session` (and so through [storage's](../storage/README.md) `AppendFile` and `StoragePadd`), on every platform, rather than to files of their own. A case this can't handle yet is a reason to extend it, planned for every app, not to work around it.

## In an app

```cpp
#include <ScratchPadd/DebugLog/Session.hpp>         // //projects/scratchpadd/debug_log
#include <ScratchPadd/Storage/StoragePadd.hpp>      // //projects/scratchpadd/storage:storage_padd

int main() {
#if defined(SAKBOX_DEBUG)       // (on a console; a desktop app opens one always)
  ScratchPadd::DebugLog::Session log;               // before the padds start, for the app's life
  logWhere = log.where();                           // to show
#endif
  {
    // (StoragePadd: the log written when nothing else has work)
    ScratchPadd::SystemImplementation<..., ScratchPadd::Storage::StoragePadd> system;
    ...
  }
}
```

- **A console app's Makefile** takes the sources:
  - in `extra_srcs`: `"//projects/scratchpadd/debug_log:sources": "scratchpadd/debug_log"` and `"//projects/scratchpadd/storage:sources": "scratchpadd/storage"`, and on a DS `"//projects/scratchpadd/ds/platform:sources": "scratchpadd_ds/platform"` with `scratchpadd_ds/platform/src` in `SOURCES` (std::chrono's clock: without it a DS's log times are garbage, so storage won't link without it);
  - in `SOURCES`: `scratchpadd/debug_log/src/server scratchpadd/debug_log/src/session scratchpadd/storage/src`;
  - in `INCLUDES`: `scratchpadd/debug_log/include scratchpadd/storage/include`.

  It also needs the build's switches before `CXXFLAGS := $(CFLAGS)`: `CFLAGS += $(if $(SAKBOX_DEBUG),-DSAKBOX_DEBUG)` and `CFLAGS += $(SAKBOX_DEFINES)`, the second giving the app its name and title ([`tools/devkitpro`](../../../tools/devkitpro/README.md)). A DS app links `-lfat`.
- **Options** (`SessionOptions`, e.g. `Session({.level = spdlog::level::debug, .writeEvery = 8})`):
  - `level`: info and above by default. Debug adds a line for every message a padd sends, which costs a console time to format, and on a DS a card write each.
  - `terminalLevel` (desktops): the lowest level the terminal shows, `level` unless given. Precision Flight and the Cyclone padds example show only warnings, keeping the terminal for their own events, while the file gets everything.
  - `writeEvery`: how many lines are written to the file together, 1 by default. StoragePadd's "log batch" control changes it while the app runs. Warnings and errors are written at once either way. 1 loses nothing to a power-off or a hang; more costs fewer card writes for a chatty log, and can lose the last few info lines.
  - `keepRuns`: the runs kept beside it, 5 by default.
  - `folders`: somewhere else for the file (tests).
  - `serve` (desktops): serve the log over the network too. On in a debug build unless given (`kServeByDefault`); `log.servedAt()` says where (`"192.168.4.20:5009"`), or `""`. A 3DS always serves; a DS can't. The desktop apps that open a session list a `NetworkPadd` for it: the ScratchPadd demo, Precision Flight, Cyclone in padds, the Blender model and the shader playground.
- **How the file is written:** it's an [`AppendFile`](../storage/README.md#files-that-grow-appendfile), registered as a storage source. Logging a line only adds it to the file's batch in memory. StoragePadd writes the batches on its own thread, when nothing else has work. Warnings, errors, and lines whose batch has waited 2 s are written at once by the thread logging them, so a busy app can't keep its log from the card. Before the padds start and after they stop, the thread logging writes each batch. Every 16 syncs, and when it closes, the file gets a line of what the syncs cost, as a `[Storage]` logger's: `16 syncs so far: 7.1 ms each, 24.2 ms at worst; StoragePadd's writes waited 3 ms at worst to run; 0 written at once`.
- **How it routes:** `Session` points every ScratchPadd logger (`Logger::routeTo`) at its file and the rest, instead of or as well as the terminal: loggers made before it as well as after. When it ends, logging goes back to the terminal.

## When an error stops the app: `LastWords`

A debug build opens `LastWords` after its `Session`, for the app's life (`const ScratchPadd::DebugLog::LastWords lastWords;`), so an error that stops the app says why:

- **What stopped it:** an exception nothing caught (`std::terminate`: its type and `what()`, a `std::bad_alloc` being the heap run out) or `abort()`. A padd's thread catches nothing, so an exception in a handler ends the app; on a DS that switched it off without a word (melonDS goes back to its start screen).
- **The memory then:** the heap in use, free and in how many pieces, the room left, the last allocation the heap refused (its bytes, and where it was asked for: return addresses for `arm-none-eabi-addr2line -f -C -i -e APP.elf`, from the counting allocator in a debug build), and each measured stack's depth (`StackDepth`, painted on each padd's thread in a debug build, and Cosmic Hex's main thread).
- **Where:** a critical line in the log (written at once), and on a DS on its bottom screen too, where it stays: the thread takes the highest priority and keeps the CPU, so nothing draws over it. A DS's CPU exceptions (a data abort: a bad pointer, a stack run into something else) show libnds' own screen with the registers.
- **Room for the words:** 16 KB of heap is kept back and let go first, as the heap may be what ran out.

## Parts

| Target | What |
| --- | --- |
| `:log_server` | `LogBuffer` (a log kept in memory, the oldest lines dropped past its capacity, read from where each reader left off) and `LogServer` (a `LogBuffer` served to whoever connects to its port, several readers at once: what's kept, then each line as it comes), for a program without padds. `LogServer` is the [network library](../network/README.md)'s `StreamService` on a `Network::Loop` of its own, so it serves wherever that library runs (macOS, Linux, Windows, the 3DS; not a DS), the same way an app's `Session` serves through `NetworkPadd`. No padds or spdlog. The 3DS benchmark and the audio self-test use them to serve their results once they're done (`:server_sources`, with `//projects/scratchpadd/network:sources`) |
| `:debug_log` | `Session` and `LogBufferSink` (an spdlog sink into a `LogBuffer`) |

| Test | Covers |
| --- | --- |
| `Session_test` | On a desktop: every logger's lines in a file named after the app in the log folder, warnings included; the file registered as a storage source while the session lasts; the next run starting afresh with the last kept beside it; served by default in a debug build, on the next free port when 5005 is taken, never one the network's other parts use, and a reader (NetworkPadd's loop) getting what came before and then each line |
| `LogBuffer_test` | Readers getting what's new since their last read, the oldest whole lines dropped, a reader waiting for the next line, and every ScratchPadd logger routed into it and back |
| `LogServer_test` | On this machine: a reader getting what's kept and then each line, a second reader at the same time getting it all, and a port in use reported |

Checked in melonDS (the Cyclone ragdoll's log in `fat:/data/cyclone-ds-ragdoll/logs/`, written by StoragePadd), in Azahar (the 3DS demo's both at `sdmc:/3ds/scratchpadd-3ds-demo/logs/` and over Wi-Fi), and on a Mac (`~/Library/Logs/cyclone_padds/`, with the terminal showing only warnings; and the ScratchPadd demo's log read with `tools/console_log --address 127.0.0.1`).
