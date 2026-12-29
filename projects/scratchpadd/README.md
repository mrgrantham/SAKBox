# ScratchPadd

ScratchPadd organizes a program as a set of independent subsystems, called **padds**, that talk to each other only by sending messages. Each padd has its own work queue and, by default, its own thread, so a padd's state is only ever touched by one thread and needs no locks.

It suits programs made of loosely coupled parts that run at different rates: for example a display that draws at 60 fps, a simulation that steps on a timer, and a control panel that tweaks both.

```
            ┌───────────────── System ──────────────────┐
  send() ──►│ queue for each padd that handles the type │
            └──────┬──────────────┬──────────────┬──────┘
                   ▼              ▼              ▼
              DisplayPadd     StoryPadd      AudioPadd
              (main thread)   (own thread)   (own thread)
```

## Quick Start

A padd subclasses `ScratchPadd::Base`. This one sends a message every second:

```cpp
#include <ScratchPadd/ScratchPadd.hpp>
using namespace std::chrono_literals;

class Ticker : public ScratchPadd::Base {
public:
  Ticker(ScratchPadd::System *system) : Base(system) {}
  std::string name() override { return "Ticker"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }

  // Call repeat() every second, on this padd's thread.
  std::optional<std::chrono::duration<double>> repeatInterval() override { return 1s; }
  void repeat() override {
    send(ScratchPadd::MessageType::Text{"tick " + std::to_string(++ticks_)});
  }

private:
  int ticks_ = 0;
};
```

And this one prints the `Text` messages it receives, by registering a handler for that type:

```cpp
class Printer : public ScratchPadd::Base {
public:
  Printer(ScratchPadd::System *system) : Base(system) {
    receive<ScratchPadd::MessageType::Text>([this](const ScratchPadd::MessageType::Text &text) {
      logger().info("received {}", text.contents);
    });
  }
  std::string name() override { return "Printer"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
};
```

A system is built from a list of padd types and runs until something calls `stop()`:

```cpp
int main() {
  const std::unique_ptr<ScratchPadd::System> system = ScratchPadd::SystemBuilder<Ticker, Printer>();
  system->instantiate(); // constructs every padd
  system->start();       // runs until system->stop() is called
}
```

Every padd must implement `name()` (unique within the system) and `generateControls()`, and have a constructor that takes a `ScratchPadd::System *`. These examples are compiled and run by `basis/tests/Examples_test.cpp`.

To see a bigger system, run the demo: a window with a small lit scene, the Dear ImGui demo, and a control panel for `StoryPadd`'s controls (edits are logged; `chapter` counts up by itself, and ticking `showExtra` adds an `extra` control), plus a demo-defined `Triangle` message logged by another padd. Close the window to quit.

```bash
bazel run //projects/scratchpadd/demo
```

[`shader_playground`](../examples/shader_playground) is another complete ScratchPadd app, and [Cyclone in padds](../examples/cyclone_padds/README.md) runs a physics simulation on its own thread, sending snapshots to a window padd that draws them blended at the screen's rate.

## Concepts

### Lifecycle

`instantiate()` constructs the padds and then reads their configuration once: `name()`, `repeatInterval()`, `runs()`, `finishesMessages()` and `generateControls()`. Changing what those return later has no effect. In particular `name()` is called once: after that, use `paddName()`, which returns the cached name without calling it again (a `name()` built on `__CLASS_NAME__` demangles the class name on each call). In a padd's constructor, which runs before `instantiate()` reads the name, `paddName()` is still `"Unnamed Padd"`, so call `name()` there. The system itself uses `paddName()`, and a message's type name (`typeName()`, logged by `send()`) is worked out once per type, so sending a message doesn't call either.

After that, each padd goes through these hooks. All except the constructor are optional overrides:

| Hook | When | Thread |
| --- | --- | --- |
| constructor | `instantiate()` | the thread calling `instantiate()` |
| `prepare()` | start of `start()` (or `startWorkers()`), before any padd thread exists | the thread calling `start()` |
| `starting()` | when the padd's work loop starts | the padd's thread |
| `repeat()` | every `repeatInterval()`, if set, on a fixed timeline: the n-th tick is due n intervals after the start, so a late one doesn't make the next later, and ticks missed while the device was busy are skipped rather than run in a burst | the padd's thread |
| `receive<T>()` handlers | for each message of type T | the padd's thread |
| `finishing()` | when the padd's work loop ends | the padd's thread |
| `cleanup()` | at shutdown, after every padd's `finishing()` | the thread calling `start()` |

A message still waiting for a padd when it stops, or sent to it as the others finish, is dropped, unless the padd's `finishesMessages()` returns true (read once by `instantiate()`, false by default): then each is handled, the last of them once every padd has finished, just before its own `cleanup()`, on the thread shutting the system down. A later one is refused, and `sendTo()` logs it. `StoragePadd` does this, so a save asked for on the way out is written.

Use `prepare()`/`cleanup()` for setup that must happen in order across padds, and `starting()`/`finishing()` for setup that belongs on the padd's own thread (an OpenGL context, for example).

**`start()` runs the system on the calling thread** until `stop()`, then shuts it down: it's `startWorkers()`, then the main-thread padds' loop, then `shutdown()`. Every platform calls it on its main thread, except the web. A platform that owns its loop (the web's `requestAnimationFrame`) drives the system itself instead:

```cpp
system.startWorkers();   // once: prepare(), the padds' threads, main-thread padds' starting()
system.pass();           // each tick: every main-thread padd's queued work, once, without waiting
system.shutdown();       // on close: stops every padd (stop() included), finishing(), cleanup()
```

- **All three on one thread,** the one that called `startWorkers()`, which becomes the system's main thread.
- **Never together with `start()`**, which runs them itself. A debug build asserts on misuse: `start()` or `startWorkers()` twice or both, `pass()` before `startWorkers()`, `shutdown()` twice.
- **A job a main-thread padd queues for itself runs on the next `pass()`,** so a frame that queues the next frame draws once a tick.
- `Driven_test` drives a system this way, with a padd on a thread of its own beside the main-thread ones.

### Threads

A padd says how its work runs by what its `runs()` returns, a `ScratchPadd::Runs` (in `ScratchPadd/Threads.hpp`): in the main thread's loop, or on a thread of its own at a priority next to the main thread's.

| `runs()` returns | The padd runs |
| --- | --- |
| `Runs::OnMainThread` | in the thread that called `start()`, at its priority. Use this for anything that must run on the main thread, like windowing on macOS, and a console's screens and buttons. All main-thread padds share one loop: each pass runs every one's queued work, in the order the padds are listed, then sleeps until work is pushed to any of them |
| `Runs::Urgently` | on a thread of its own, ahead of the main thread: short, time-critical work (`AudioPadd`: mixing late is a gap in the sound) |
| `Runs::Steadily` (the default, where there are threads) | on a thread of its own, just behind the main thread, so the screens and buttons come first |
| `Runs::WhenIdle` | on a thread of its own, only when nothing else has work |

A padd with a thread of its own processes its work queue there: incoming messages and `repeat()` calls, one at a time, in order. A padd with nothing to do allocates nothing.

```cpp
class DisplayPadd : public ScratchPadd::Base {
public:
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; } // windowing
  ...
};
class AudioPadd : public ScratchPadd::Base {
public:
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::Urgently; }
  ...
};
```

`runs()` is read once, when the system is built. A padd that doesn't override it gets `kDefaultRuns`, which suits the platform (below). A padd on the main thread can't ask for a priority of its own, as it shares the main thread's loop: one enum for both means there's no such combination to write.

**What the priorities do.** Each padd's thread sets its priority as it starts (`ScratchPadd::Platform::setThisThreadPriority`, in `utilities`' `ThreadPriority.hpp`), with the platform's own call, and logs what it got (`AudioPadd has its own thread and runs urgently: user-interactive`). The timer thread behind each `repeat()` runs ahead of the main thread too, so a tick is queued on time.

| | `Urgently` | `Steadily` | `WhenIdle` |
| --- | --- | --- | --- |
| DS (calico) | main thread's priority − 1 | main + 1 | main + 2 |
| 3DS (libctru) | main − 1 | main + 1 | main + 2 |
| macOS | user-interactive | user-initiated | utility (quality-of-service classes) |
| Windows | above normal | normal | below normal |
| Linux | nice −5, which needs privileges: otherwise refused, and the thread stays at 0 | nice 0 | nice 5 |

On a console that decides what runs: a thread runs until it waits, and only a higher one can interrupt it (neither the DS's calico nor the 3DS's kernel shares the CPU between threads of the same priority, and every `std::thread` on a 3DS starts on its application core). Without priorities a busy padd (a ragdoll's physics with many contacts) kept the main thread, and with it the buttons, waiting. `System::start()` reads the main thread's priority, and the others are set next to it. On a desktop it's a hint to a scheduler that shares several cores out anyway, and matters only when they're busy.

**Platforms without threads.** Some C++ libraries are built without threads (for some bare-metal targets, say). `Threads.hpp` works out at compile time whether the C++ library has them, as `SCRATCHPADD_HAS_THREADS` (1 or 0; `ScratchPadd::kHasThreads` in code): 0 where libstdc++ lacks `_GLIBCXX_HAS_GTHREADS` or libc++ has threads turned off, on the web built without `-pthread` (`--config=web`: Emscripten's libc++ reports threads either way, but a `std::thread` fails when it starts), and wherever `SCRATCHPADD_NO_THREADS` is defined. (The 3DS and the DS have threads: see [On the Nintendo 3DS and DS](#on-the-nintendo-3ds-and-ds). So does the web's `--config=proxy`: see [On the web](#on-the-web).) Where it's 0:

- `Runs::Urgently`, `Steadily` and `WhenIdle` don't exist, so **a padd whose `runs()` returns one doesn't compile** (the compiler says `no member named 'Steadily' in 'ScratchPadd::Runs'`). A padd can't ask for a thread the platform can't give it.
- `kDefaultRuns` is `Runs::OnMainThread`, so a padd that doesn't override `runs()` builds and runs on either kind of platform.
- `repeat()` has no timer thread: the main-thread loop queues it when it's due, on each `pass()` and in `start()`'s loop (which waits only until the next is due).
- `RunsUnthreaded_test` and `DrivenUnthreaded_test` build with `SCRATCHPADD_NO_THREADS` and check these.

`start()` blocks until `stop()` is called. `stop()` only requests shutdown and returns immediately, so it is safe from any thread, including from inside a padd: the demo's `DisplayPadd` calls `system_->stop()` when its window closes. `start()` then shuts down on its own thread, in order: every padd stops (background padds run `finishing()` on their own threads), main-thread padds run `finishing()`, and every padd runs `cleanup()`. `start()` returns once that is done. A padd stopped while it was still starting (another stopped the system from its `starting()`) stays stopped: its `repeat()` timer isn't started and it doesn't turn itself back on. Tests start the system on a separate thread and call `waitForStart()` to wait until every padd is running.

**Padds don't poll.** A padd with nothing to do sleeps, using no CPU, and wakes the moment work is pushed to it: a message, a `repeat()` tick, or `stop()`. Work runs in the order it was pushed, and a job can push more work (to its own padd too). For periodic work use `repeatInterval()`. At most one `repeat()` waits in a padd's queue: a tick that comes while one is still waiting is dropped, so a `repeat()` slower than its interval runs as often as it can, and messages wait behind at most one (`ASlowRepeatDoesNotBuildABacklog`). Ticks used to queue up behind a slow `repeat()`, more the longer it ran, and on a DS a ragdoll's A button waited seconds behind them. Long work is best split into jobs that each `push()` the next, so messages run between them: the DS ragdoll takes each physics step as a job of its own. For work that should run as often as something else allows, such as drawing at the display's refresh rate, have each run `push()` the next one, as `DisplayPadd` does below.

### Messages

Any copyable struct can be a message. Define it in your own code, register a handler for it with `receive<T>()`, and send it with `send()`:

```cpp
struct GatePassed { int gate; };

// In a padd's constructor: runs on this padd's thread for every GatePassed
receive<GatePassed>([this](const GatePassed &event) { logger().info("gate {}", event.gate); });

// In any other padd
send(GatePassed{3});
```

- `send(contents)` delivers to every *other* padd that has a handler for the type; `sendIncludeSender(contents)` includes the sender. Padds without a handler never see the message, not even in their queue. A broadcast that no padd handles is logged as a warning the first time for its type (later ones of that type are dropped without one, since some broadcasts, such as a padd's control snapshots with no panel open, are routinely unheard); `SystemImplementation::unhandledMessageTypes()` lists those types.
- Register handlers in the constructor or `prepare()`, or change them while the padd runs (see below).
- A message is created once and shared by every receiver, so handlers get it as a `const` reference.
- To send one prepared message several times, wrap it once with `makeMessage(contents)` and pass the resulting `ScratchPadd::Message`. `messageAs<T>(message)` unwraps it, or returns null if it holds another type.

**Changing handlers while running.** A running padd can start handling a type with `receive<T>()` and stop with `stopReceiving<T>()` (which returns `false` if it had no handler for T). Call them on the padd's own thread, for example from a handler or `repeat()`; a handler may even replace or remove itself.

```cpp
// A padd that listens for one GatePassed, then ignores the rest
receive<GatePassed>([this](const GatePassed &event) {
  logger().info("first gate: {}", event.gate);
  stopReceiving<GatePassed>();
});
```

- Whether a padd gets a message is decided when the message is sent. Messages sent before `receive<T>()` never arrive; those already queued when `stopReceiving<T>()` runs are dropped when their turn comes, and the handler that was removed never runs again.
- Senders check a padd's handlers from their own threads, so the handlers are guarded by a read-write lock: sending takes a shared lock, changing them an exclusive one. Each handler is held by `shared_ptr`, so a handler runs after the lock is released and can't be destroyed while it runs.
- `Base` registers handlers for the control messages itself; stopping those would stop the padd answering control panels.

**Sending to one padd.** `sendTo` sends a message to one padd and no other. Name the padd by its class (each class appears once in a system), or get an address once and keep it:

```cpp
sendTo<DisplayPadd>(Text{"hello"});                 // by class
PaddAddress story = addressOf("StoryPadd");          // by name, looked up once (from prepare() on)
sendTo(story, GatePassed{3});                        // no lookup at all
```

- It returns `false`, sending nothing, if there's no such padd, the padd has no handler for the type, or it has handled its last message (`finishesMessages()`, above); each is logged as an error. An empty `PaddAddress` (from a failed lookup) is `false`.
- A padd can send to itself (`sendTo(address(), ...)`); the message is queued like any other.
- Messages from one padd to another arrive in the order they were sent, whichever way they're sent.
- There's no "include the sender" version: a direct send names its one receiver.
- By class it's one hash lookup of the class's `type_index`; with a kept address, none. Names are only compared by `addressOf(name)`, which is why to keep the address rather than look it up per message.

**Who sent a message.** A handler can take the sender's address as a second argument, and reply to it:

```cpp
receive<Ping>([this](const Ping &ping, PaddAddress from) { sendTo(from, Pong{ping.id}); });
```

- Every send records its sender, broadcasts included. A message sent from outside any padd (`System::sendIncludeSender(nullptr, ...)`) has an empty `from`.
- One-argument handlers (`[](const Ping &ping) {...}`) are unchanged; `receive` works out which kind it was given when it compiles.
- The sender travels with each delivery, not inside the message, since one message (from `makeMessage`) can be sent more than once, by different padds.
- `reply(from, contents)` answers only if the sender handles the answer's type, and otherwise sends nothing, without an error. A padd that answers whoever asks uses it, so askers that don't care about the answer needn't handle it. (`sendTo` logs an error for a padd that doesn't handle the type, since a direct send is meant to arrive.) `AudioPadd` answers this way.

**Padds only talk through messages.** A padd's state belongs to its own thread, so other code may not call into a padd; it sends the padd a message. This is enforced, not just a convention:

- *At compile time.* What a padd does is protected in `Base`: `receive`, `send`, `sendTo`, `reply`, `push`, and its controls (`control`, `setControl`, `addControl`, `removeControl`, `updateControl`). C++ only lets a class use protected members of objects of its own class, so one padd can't call another's even through a pointer to it. Running a padd (`run`, `stop`, `deliver`, `initialize`...) is private to `Base` and the system. What stays public only reads a padd or waits for it: `paddName()`, `isRunning()`, `pendingWorkCount()`, `workLoopPasses()`, `waitForStart()`, `waitForStop()`, `waitForWorkCompletion()`.
- *Addresses can't be opened.* A `PaddAddress` can be copied, compared, sent to and named, but has no way to get at the padd behind it. The system hands out padds only as addresses.
- *At run time.* The control methods check they're on the padd's own thread (while it runs: from `starting()` to `finishing()`), and throw `std::logic_error` naming the padd and method if not. Call `assertOnPaddThread("method")` at the top of your own padd methods that touch its state.
- *What it can't stop.* C++ can't stop a deliberate workaround (a pointer kept in a global, a cast), and public methods you add to your own padd class are yours to guard: keep them private, or check the thread.
- `Messages_test` checks the compile-time rules when it compiles, so loosening one fails the build.

**Tests** reach inside padds through `ScratchPadd::PaddTestAccess` (`ScratchPadd/Testing.hpp`): sending as if from a padd, queueing work on it, and its controls. `onPaddThread(padd, work)` runs `work` on the padd's own thread and returns its result, for reading a running padd's controls. A test's own padd class can also make a protected method public with a `using` declaration.

The library defines only general-purpose messages in [`messages/include/ScratchPadd/Messages/`](messages/include/ScratchPadd/Messages/): `Text` (a string) and the three control messages below. The demo's `Triangle` (`demo/include/DemoMessages.hpp`) is an example of an app-defined message.

### Shared state

Messages are for things that happen: each is queued and delivered, none lost. Some data is instead a current value, read when it's needed: the controller as a frame starts, the world as the physics last left it. A queue of old values arriving after the frame has begun is the wrong shape for that, so a padd can publish shared state: the latest value of a type, which any padd reads whenever it likes. Nothing queues, and no one is woken.

```cpp
struct Gamepad { std::uint32_t held; float stickX, stickY; };   // a plain struct

// The publisher, on its own thread
publishState(Gamepad{...});

// Any reader, on its own thread: a copy of the newest, its version, and when it was published
const auto [pad, version, published] = currentState<Gamepad>();   // a ScratchPadd::State<Gamepad>
if (version == 0) { /* nothing published yet: pad is a default Gamepad */ }
```

- **Found by its type.** Publishing a `Gamepad` and asking for a `Gamepad` meet in the same place, with nothing to register. An app sharing several of one type names them: `publishState(pose, "ragdoll")`, `currentState<Pose>("ragdoll")`; each type and name is its own state.
- **A plain struct:** trivially copyable and default-constructible (checked when compiling), copied whole each time it's published or read, so a reader keeps its copy as long as it likes.
- **Versions** count the publishes: 0 is never published, then one more each time. A reader that compares versions knows whether anything changed since its last read; one that read rarely just gets the newest. **`published`** is when (`steady_clock`), for how old a value is, or blending the last two; two publishes can share a clock tick, so compare versions, not times, to tell if it changed.
- **One publisher each:** the first padd to publish a state owns it for as long as the system runs; another's `publishState` is refused (logged once), changes nothing, and returns `false`.
- **Both are called on the padd's own thread,** as its controls are: a background padd's thread, or, for a main-thread padd, the main thread. The system owns the states, so they outlive its padds. Each copy in or out is made under a short lock, so a publisher waits at most for one reader's copy; that's cheap for the small structs this is for, and the same code runs on the DS.
- **Which to use:** a message for something that happens and mustn't be lost (a button pressed for a menu, a sound to load); shared state for a current value read when needed. A padd that sleeps until something arrives can't use shared state, as nothing wakes it: send it messages.

### Device profile

[`device_profile`](device_profile/README.md) says what this device is and can do, and how an app should run on it (its scene, physics, texture and audio budgets, and its controllers), in one place instead of an `#if` in each app: `currentProfile()` anywhere, and `DeviceProfilePadd` for a debug build's Profile tab that adjusts and saves it.

### Controllers

[`input`](input/README.md) reads the controller on every platform into one struct, `Input::Gamepad`: GameController on a Mac, XInput on Windows, evdev on Linux, the 3DS's and DS's own buttons, with a desktop's keyboard laid on. Add `Input::GamePadd` to the system and it publishes the pad as shared state; any padd reads it as its frame starts:

```cpp
const Input::Gamepad pad = currentState<Input::Gamepad>().value;
const Input::Edges pressed(lastPad_, pad);    // pressed since the last frame
lastPad_ = pad;
if (pressed.pressed(Input::Button::FaceBottom)) jump();   // labelled pad.labelOf(...): "A", "Cross", "B"...
```

Face buttons are named by where they are (Nintendo's A is `FaceRight`, Xbox's A `FaceBottom`), and `labelOf` gives the name on the pad in hand. Menus use roles instead: `Input::Role` (Confirm, Back, Option1, Option2), and `buttonFor(role, kind)` (or `pad.buttonFor(role)`) gives the button that plays each on that kind of pad: Nintendo's Confirm is the right face button and Back the bottom, Xbox's, PlayStation's and the keyboard's the other way round; Option1 is the left face button and Option2 the top on all of them; `swapConfirmBack` turns Confirm and Back round (older Japanese PlayStation games). Gameplay keeps to positions or its own actions. On desktops the window's padd publishes the keyboard (`DisplayPadd` does), mapped onto the pad: WASD the left stick, IJKL the face buttons, and so on.

### Controls

A padd can describe values it wants to be adjustable at runtime by returning them from `generateControls()`:

```cpp
ScratchPadd::ControlValueMap generateControls() override {
  return {
      {"speed", ScratchPadd::ControlType::Double(1.0, std::make_pair(0.0, 10.0))},
      {"enabled", ScratchPadd::ControlType::Boolean(true)},
  };
}
```

The control types:

| Type | What it is |
| --- | --- |
| `Double`, `Integer` | A number, each with an optional range |
| `Boolean` | On or off |
| `String` | Free text, or one of an optional list of allowed values |
| `Info` | Text the padd writes for panels to show, such as where its log is going, which a panel can't change (a change sent from one is refused, and the panel told the value) |
| `Graph` | A short history of a number for panels to draw, shown and never edited ([below](#graphs)) |

**Tables:** information written in lines of tab-separated columns (`"Padd\tRuns\nGamePadd\tOnMainThread"`, the first line its header) is shown as a table: an ImGui table on a desktop, and on a handheld ruled in text (`Padd | Runs`, a `---+---` rule under the header), or its columns just lined up if ruling it won't fit the screen.

**On a handheld's panel:**

- information too long for its row wraps onto the rows below;
- the chosen row is coloured by whether it can be changed: bright green for a setting, bright yellow for information (and the chosen tab yellow); everything else is the console's own white;
- L and R go round the tabs, past the last to the first.

#### Graphs

`ControlType::Graph(length, style, range, unit)` keeps the latest `length` values (60 by default):

- drawn as a line or as bars (`Graph::Style`);
- on a fixed scale (`{{0, 100}}` for a percentage) or, with none, fitted to the values shown;
- the latest written with its unit (`"%"`, `" ms"`).

The padd adds each measurement with `addToGraph(name, value)`, which sends the snapshot so panels redraw (`addToGraphs` adds to several with one snapshot, and `addControls` adds several controls with one). Only its values travel in a change, so its length, style, scale and unit stay as the padd made them.

How each platform draws one:

- **A desktop panel** draws it with [ImPlot](https://github.com/epezent/implot) (`@implot`, v1.1): a line or bars on a scale with ticks, in the theme's colour, its name and latest value as the plot's title, the x axis as long as the graph keeps (so a new graph fills in from the left), and hovering shows a value. `DebugUi::Ui` makes ImPlot's context with ImGui's.
- **On a DS or 3DS, with pixel graphs on** (`ControlTabs::setPixelGraphs`, drawn by `ConsolePanel.hpp`'s `GraphPixels`: `draw(tabs, graphs)`), each graph gets a row with its name and latest value and is drawn in the three rows below, in cyan: on the DS on a bitmap layer behind the bottom screen's text (BG 3, mode 5, in VRAM C from 64 KB), on the 3DS straight into the bottom screen's framebuffer. `GraphPlot.hpp` works out the pixels (the same everywhere, tested on desktops).
- **Without pixel graphs,** a handheld panel writes the latest value and the last 12 as characters from low to high (`19 [ ..:--==+**#]`, the consoles' fonts being ASCII).

The DS and 3DS demos draw them; their `-activity` builds (`scratchpadd-ds-demo-activity`, `scratchpadd-3ds-demo-activity`) open the panel on the Activity tab, to see the graphs in an emulator without pressing anything. `ControlTabs::openOn(padd)` opens a panel on a padd's tab, now or when it arrives; the remote controls app gets it in `ControlsText` (kind `G`).

**`AboutPadd`** (`ScratchPadd/AboutPadd.hpp`, in `basis`) is an About tab built from `Info` controls: the app's title, name, build and platform (`AppInfo`), and a table, "Running padds", of each padd and its `Runs` (`OnMainThread`, `Urgently`, `Steadily`, `WhenIdle`). List it first in a system and its tab comes first on a handheld's panel. It runs on the main thread and does nothing else. The DS and 3DS demos, the Cyclone ragdoll and the desktop demo have one.

**Message statistics** (`ScratchPadd/MessageStats.hpp` and `MessageStatsPadd.hpp`, in `basis`) show what an app's messages cost, to measure before optimising anything:
- **Every system has a `MessageStats`** (`system.messageStats()`). For each message type it counts how many were sent and how many jobs they made (one per padd that received one), with the type's size and whether it's trivially copyable. For each padd: every job it ran, by kind (message handlers, its `repeat()`, and other work it pushed for itself), each kind's count, time in all and longest run; its deepest queue; and the longest a job waited to start (for `repeat()`, how late it ran).
- **Each reader has its own counts.** Anything that wants the numbers makes a `MessageStats::Reader`; its `take()` returns the counts since its own last `take()` and starts them again, so a tab taking every 5 seconds and a graph taking every second don't reset each other. Counting is on while any reader exists, and off (one atomic load per message and job) when none do.
- **It's off until turned on.** Off, it costs one atomic load per message. On, each count takes a lock, so it's for debug builds.
- **`MessageStatsPadd` turns it on** by being listed (it reads with a `Reader` of its own). Its tab shows the busiest types and padds over the last 5 seconds, as tables (each padd's jobs a second, time busy, the share of it in `repeat()`, its longest job, deepest queue and longest wait), and the log gets the busiest of each minute. A type sent 100 times a second or more is marked as a candidate for a stream if it's trivially copyable, or for pooling if not (see the roadmap).
- **`ActivityPadd`** (`ScratchPadd/ActivityPadd.hpp`, in `basis`) shows the same counts as graphs (`ControlType::Graph`), a value a second and the last minute kept: the messages sent each second, and for each padd how busy it was (its share of the second running jobs of every kind) and the longest a job waited for it. A padd's graphs appear the first second it runs a job, all of them added in one snapshot. It reads with a `Reader` of its own and runs when idle. "Busy" is time running jobs, waits inside them included: a screen padd whose frame waits for the display's refresh shows 100%. The desktop, DS and 3DS demos list it.
- **Its Counting switch** turns it off and on while the app runs. It counts from the start in debug builds (`SAKBOX_DEBUG` on the consoles, no `NDEBUG` on desktops) and starts off in other builds, so every app can list it. The DS and 3DS demos, the Cyclone ragdoll and the desktop demo do. Runs `WhenIdle`.

Read a control's current value on the padd's own thread with `control<C>(name)` (or `controlValue(name)`, whatever its type), and override `controlChanged(name, previous)` to react when one is edited from a panel. `previous` is its value before the edit, so a padd can tell what changed: AudioPadd plays a chord when it's unmuted, but not when it's muted.

```cpp
double speed = control<ScratchPadd::ControlType::Double>("speed").value;

void controlChanged(const std::string &name,
                    const ScratchPadd::ControlTypeVariant &previous) override {
  if (name == "speed") { /* use the new speed */ }
}
```

`generateControls()` gives the controls a padd starts with. To change them while it runs, call these on the padd's own thread:

| Call | Does |
| --- | --- |
| `setControl(name, value)` | Sets a control's value, by the same rules as an edit from a panel (clamped to its range, an allowed string, the same type). Returns `false`, changing nothing, if the value isn't allowed or there's no such control. |
| `addControl(name, control)` | Adds a control, or replaces the one with that name, range and all. A padd that had none gets a panel. |
| `removeControl(name)` | Removes a control. Returns `false` if there was none. Removing the last one removes the padd's panel. |

```cpp
void repeat() override {
  setControl("chapter", ScratchPadd::ControlType::Integer(++chapter_)); // panels show it now
}
```

Each sends a fresh `ControlSnapshot`, so panels show the change straight away. None calls `controlChanged()`, which reports edits made from a panel; the padd already knows about its own changes. The demo's `StoryPadd` uses all three.

**The control panel.** `DisplayPadd` shows every padd's controls in its window, one ImGui panel per padd: sliders for ranged numbers, input boxes for unranged ones, checkboxes, and a combo box or text field for strings. A padd gets a panel just by returning controls from `generateControls()`.

Behind the panel are three messages; `Base` handles the owner's side automatically:

1. **Discover.** The panel broadcasts a `ControlRequest` (`DisplayPadd` does this once its window is up). Every padd with controls replies to the panel that asked, and only that panel, with a `ControlSnapshot`: its name and all its controls. To ask one padd, send the request to it with `sendTo`.
2. **Edit.** When the user edits a widget, the panel sends a `ControlChange` (the control's name and the new value) straight to the padd the snapshot came from: the snapshot handler takes the sender's address, and the panel keeps it.
3. **Apply and confirm.** The owner enforces its own rules: numbers are clamped to the control's range, strings must be one of the allowed values, and the type must match; only the value is taken, so a change can't alter a range. If the change is valid it's stored and `controlChanged()` is called. Either way the owner replies to every panel with a fresh snapshot, so they all show the value the owner actually holds (a clamped number snaps back, for example).

The panel only ever holds copies from snapshots, and each owner changes its own values on its own thread, so no locking is needed. A snapshot with no controls (sent when a padd removes its last one) removes that padd's panel (`DebugUi::ControlPanels` closes it). `messages/tests/Controls_test.cpp` covers the round trip, range enforcement, rejection and who replies.

### Logging and Timing

Every padd has a `logger()` (spdlog) named after the padd. The `PADDLOG_INFO`, `PADDLOG_ERROR`, ... macros log through the current thread's logger, and `PADDLOG_INTERVAL` rate-limits a log line. `ScratchPadd::Timer` measures durations and averages intervals, and `SCOPED_METHOD_TIMER()` logs how long the enclosing function took.

Loggers write to the terminal, and wherever `Logger::routeTo` says, for every logger, made before or after. Every line looks the same wherever it goes (`Logger::kLinePattern`, spdlog's pattern language): the time, the level and the logger's name in brackets in columns, so the messages line up:

```
11:57:35.855 info     [RagdollPadd]        Base() Destroying: RagdollPadd
11:16:45.758 warning  [scratchpadd]        No padd handles ControlSnapshot ...
```

`%N` in the pattern is ScratchPadd's own flag, the bracketed name padded as a whole (spdlog's `%-20n` would pad inside the brackets); a name too long for its column is kept whole. On a console, whose screens are the app's, a debug build (`bazel build -c dbg`) sends them off the device with a [`debug_log`](debug_log/README.md) session: over Wi-Fi from a 3DS, read on the Mac with [`tools/console_log`](../../tools/console_log/README.md), and to the SD card on a DS.

## Scene layer

The `scene` package (`ScratchPadd/Scene/Scene.hpp`) draws 3D the same way on every platform: meshes loaded once and drawn by handle, each with a transform and a material, a camera, up to four directional lights, fog, lines, and an overlay of text and rectangles in screen points. Each platform has a backend, chosen when a program is built: on desktops Metal (`scene/metal`, Macs), OpenGL 3.3 (`scene/gl`) or Vulkan (`scene/vulkan`, chosen with a build flag), WebGL 2 on the web (`scene/webgl`), and the Nintendo DS's 3D hardware (`scene/ds`). Its design is in [`scene/DESIGN.md`](scene/DESIGN.md).

```cpp
namespace Scene = ScratchPadd::Scene;

// In a main-thread padd's starting() (windows must open on the main thread on macOS)
display_ = std::make_unique<Scene::Display>(1280, 800, "My window"); // isOpen(), error() if not
renderer_ = std::make_unique<Scene::Renderer>(*display_);
box_ = renderer_->load(Scene::MeshBuilder().box({}, {0.5f, 0.5f, 0.5f}, {200, 120, 60}).data());
push([this] { drawFrame(); });

// Each frame queues the next; endFrame waits for the screen's refresh, so it
// draws at the screen's rate with no timer and no spinning
void drawFrame() {
  if (!display_->isOpen()) { system_->stop(); return; }
  display_->pollEvents();
  Scene::Environment environment{.background = {20, 20, 30}};
  environment.addLight({.direction = {-0.4f, -1, -0.3f}, .colour = {200, 200, 200}});
  renderer_->beginFrame({.eye = {0, 2, 6}}, environment);
  renderer_->draw(box_, Scene::Transform::rotation({0, 1, 0}, angle_), {});
  renderer_->overlay().text(10, 10, "Hello", {255, 255, 255});
  renderer_->endFrame();
  push([this] { drawFrame(); });
}
```

- **Materials are what the DS does in hardware:** lit or unlit, a colour multiplying the mesh's vertex colours, opacity in 32 steps (`alpha`, 0-31), and wireframe. A mesh whose vertex colours are see-through (alpha below 255) is translucent whatever its material, its alpha times the material's (on the DS, a polygon's alpha is its corners' average). Translucent meshes are kept to the end of the frame and drawn farthest first, without hiding what's behind them.
- **Fog** (`Environment::fog`) fades what's far into its colour, `1 - exp(-density x distance)`, and the background as if it were at the far plane, as the DS's hardware does (with fog the background's colour, as usual, the background is unchanged). Desktops measure distance from the eye, the DS along the view (its fog goes by depth), so the DS fogs a little less at the screen's edges.
- **Meshes made in code** come from `MeshBuilder`: flat-shaded triangles, quads and boxes, each face with its own normal. **Meshes made in Blender** come cooked by the build, a version for each platform, checked against its budget and simplified to fit if the rule says so ([`tools/assets`](../../tools/assets/README.md)): `renderer.load(Assets::kRock)`.
- **Culling.** Every backend culls back faces in its hardware (the GPU's cull mode; the DS's `POLY_CULL_BACK`, the 3DS's `C3D_CullFace`): a triangle's front is the side its corners go round counter-clockwise, as `MeshBuilder` makes them and Blender exports them. A mesh drawn from both sides, a single sheet seen from behind, is `doubleSided`: in its material (`Material::doubleSided`), or in its `MeshData`, which the cook sets for a model from Blender that isn't closed (its edges each on two triangles) unless Blender's Backface Culling is ticked on its material ([`tools/assets`](../../tools/assets/README.md)). Wireframes, lines and the overlay are never culled. Each backend also skips a draw whose mesh is wholly out of view (`ScratchPadd/Scene/Culling.hpp`: a bounding sphere made when it's loaded, against the camera's six planes; the 3DS's widened for its stereo eyes), before it costs anything, and counts it in `lastFrame().culled`.
- **Views:** `Renderer::beginView(camera, viewport)` draws what follows with its own camera in a part of the screen (`Viewport`, fractions of it from the top left; `pixelsOf` rounds side-by-side views to meet exactly), until the next view or the frame's end: two views of one scene, split screen, picture-in-picture. Each view's translucent meshes are drawn in it, `toScreen` is the current view's, and the overlay stays the whole screen. Every backend has them: Metal, OpenGL and Vulkan (a uniform slice and set for each view, up to 8 a frame), the DS (its hardware viewport, the lights set again for each view) and the 3DS (each view's draws kept and replayed in its viewport, for each eye; its line shader told the view's size). Views drawn over another share its depth, for now. `Renderer_test` checks two views on each desktop backend; the Blender example shows them (DOWN).
- **Transforms** are 3 x 4 affine matrices (`Transform`): rotation and scale, then position, composed with `*`. Their numbers are `Scalar`: `float` on desktops, Q16.16 fixed point on the DS (flexmath's `FlexPoint16`, what Cyclone runs in there).
- **The overlay** draws rectangles and 2D lines over the 3D, then text over them in the platform's font ([`scene/overlay_text`](scene/overlay_text), `Font.hpp`): filled into a bitmap layer on the DS, drawn as textured triangles with the shapes on desktops and the 3DS, at the same refresh as the frame's 3D. `Overlay::textWidth`, `lineHeight` and `inkOf` measure in that font, at the text's scale, so wrapping and centring follow it. `Overlay::clipText` cuts the text added after it to a rectangle (a number rolling up into a window), on every backend. `Overlay::mark` with `moveSince` slides what was drawn after the mark as one (a panel sliding), and `scaleSince` scales it about the top left by a whole step, its text and clips with it, centred text still centred (a font's widths are whole pixels at each size) (a layer laid out in units of its own, drawn bigger: a desktop's UI size). `Overlay::paragraph` wraps text to a width in that font, at the spaces; the wrapping itself is `wrapText` (`TextWrap.hpp`), which takes any measure, so text drawn into pictures can wrap the same way. `Renderer::toScreen` turns a 3D point into the overlay's points, which draws 3D lines over everything: the Cyclone padds window shows the ragdoll's joints through its bones that way.
- **Lines stacked so they never overlap** (`LineStack.hpp`): `stackDown` from a top, `stackUp` to a bottom and `stackAround` a middle give each line's box, each line as tall as the platform's font draws it at its scale (`Overlay::lineHeight`) with a gap between; `textCentred` on a box's `middle()` puts the letters inside it. Lines placed by fixed offsets overlapped on the 3DS, whose screen is shorter for its width than the DS's and whose font's lines are taller. A test can pass a font's own `lineHeight` to lay out for another screen.
- **The DS's font is Silkscreen,** a pixel font at its own 8 pixels (capitals 5 pixels tall, lines 9 apart), drawn at half multiples of its pixels (the half at or below the scale, at least 1, `Font::pixelHalves`; at a half size its pixels alternate one and two screen pixels, `Font::sized`: its letters are as wide and as large as stb_easy_font's were at the same scale, so text is never wider, nor smaller, than it was laid out for): each letter's lit pixels are kept as runs along its rows (2.2 KB), filled into the text layer and a `Canvas` in whole numbers, with no texture (the DS's texture memory is full).
- **The 3DS's and desktops' font is Orbitron** (SemiBold), a smooth font: its letters baked at the overlay scales the 3DS's screens use (1, 1.25, 1.5625, 2, 2.5 and 3.125; 9 pixels to the em at 1, lines 12 apart) into one 512 x 256 alpha atlas (128 KB), drawn as textured quads on whole points, the nearest size scaled for other scales; a `Canvas` blends its letters in by their alpha. Every backend draws the shapes from the atlas's solid corner, so the overlay is still one draw.
- **A desktop has its own copy of Orbitron** (`Font::orbitronDesktop`, `Font::platform()` off the consoles): the 3DS's six sizes, the same advances and the same letters pixel for pixel (read back from `OrbitronFont.cpp`), and five bigger ones (4, 5, 6.25, 8 and 10) in a 1024 x 1024 atlas (1 MiB in the program; as an RGBA texture with its smaller copies about 5.3 MiB of the GPU's). What's measured is as before; only big words' pictures change. A backend gives `overlayVertices` the screen's pixels a point (the Metal, OpenGL and Vulkan ones: the display's pixel width over its width, a Retina screen's 2), and each letter's picture comes from the size baked nearest the pixels it's drawn at (`Font::layOut`'s `pixelsPerPoint`), in the same place at the same size. The consoles' sources leave it out (`overlay_text`'s `sources`), so neither console builds it.
- **Orbitron's small letters are spaced apart** (`Font::tracking`): a point between letters up to the 3DS's top screen's scale (1.5625), less as they grow, none from 2.5 (titles); `width`, `layOut` and so `ink` all count it, so what's measured is what's drawn. Silkscreen keeps its own one-pixel gap: a pixel more at 1x made its words a fifth wider on a screen whose layouts are already tight.
- **Every printable ASCII character is in both;** any other is drawn as '?'. `Font::silkscreen()` and `Font::orbitron()` measure and lay out text in either on any platform (a test on the Mac checking the DS's words fit; `Canvas::useFont` draws in one).
- **A test can take the platform's font as another's** while a `Font::PlatformAs` lives: the overlay's measures, layouts made with them and a Canvas made meanwhile all follow, so a test on the Mac lays out and draws a DS's screen as the DS does, in Silkscreen. They nest, each putting back the one before.
- **The fonts' letters are C++ data** (`SilkscreenFont.cpp`, `OrbitronFont.cpp`, `OrbitronDesktopFont.cpp`), written by `overlay_text/make_fonts.py` from the fonts in [`third_party/fonts`](../../third_party/fonts) (SIL Open Font License, each with its `OFL.txt`); run it again after changing a size, naming the fonts to write (`silkscreen`, `orbitron`, `desktop`; all three when none is named; it needs Pillow; the build needs neither). Another FreeType rounds Orbitron's advances and letters a little differently, so `desktop` alone keeps the consoles' as committed. Each console links only its own font's data: the linker drops the other's.
- **`Renderer::lastFrame()`** gives what the last frame drew, counted as the DS counts it (its quads and strips: see below; the 3DS counts the triangles it draws), with its draws (each mesh drawn, and each `drawLines`) and the meshes culled as out of view; `lastFrameTimes()` how long it took, the GPU's and CPU's milliseconds and the overlay's share of the CPU's, where the backend measures them (the 3DS; the DS its CPU's and overlay's, which it draws on the CPU); and `capabilities()` what the backend can't do: the DS's 2048 polygons a frame.
- **On desktops, `Display` is a GLFW window** with the keyboard and mouse: `keyDown`, `keyPressed` (each press once), `mouseDown`, `mousePressed` (a button that went down since the last poll: a trackpad's tap goes down and up between two polls, which `mouseDown` misses), `scrolled` (the wheel's or two fingers' scroll since the last poll, in notches; not yet on the web), the cursor, the time, and its size in points and pixels. The keyboard's keys include Home. While ImGui wants the keyboard or mouse (typing in a field), the display tells the app they're taken.
### On the DS

[`scene/ds`](scene/ds). `Display` is the top screen, with a 2D bitmap layer over the 3D for the overlay's text (256 colours, in VRAM bank E, redrawn only when the text changes); the bottom screen stays the app's console.

- **Video memory:** textures (pictures, and toon shading's colours) have VRAM banks B and A, mapped as texture slots 0 and 1: 256 KB (with B alone, 128 KB, the last pictures an app loaded got none). Bank C is the bottom screen's, D the screenshots'.
- **Texture memory is handed out once, in turn** (`TextureMemory`: none across the two banks' boundary), and a picture past the end loads as no texture, silently: an app that ran out lost its toon textures (models drawn grey) and its last pictures. `Renderer::setTextureBudget(TextureMemory::ds())` holds a desktop renderer to the same, so a test can check a DS app's pictures fit (Cosmic Hex's `GamePictures_test`); `Renderer::textureMemory()` says what's used.
- **Textures are written between frames** (`replace`, and a toon texture made on a mesh's first draw): the banks are taken from the 3D hardware only for the copy, in the lines between the screen's last and the hardware starting its next frame. Taken while it drew, the lines drawn meanwhile showed jittery stripes.
- **Meshes are drawn as quads and strips** where they can be (`ScratchPadd/Scene/Primitives.hpp`): two triangles in one plane make a quad, one polygon where they were two, and the rest are chained into strips, which share their vertices. A model from Blender comes with them, cooked and counted by the build; a mesh made in code gets them when it's loaded (a box is 6 quads). Desktops draw the same triangles and count them as the DS would.
- **Display lists:** meshes become display lists when they're drawn, a few per mesh (lit or unlit, the material's colour, the ambient light), one list for each alpha its polygons have.
- **Limits:** a debug build stops with a message on a frame that overflows the DS's polygon or vertex memory; the build's [`scene` rule](../../tools/assets/README.md) checks a scene's models before that.

The Cyclone ragdoll and the [Blender models example](../examples/blender_model/README.md) run on it. A DS app builds it from its Makefile, with these `extra_srcs`, `scratchpadd/scene/src scratchpadd/scene_ds/src` in `SOURCES`, and their `include` folders (and `flexmath/include`) in `INCLUDES`:

```python
"//projects/flexmath:fixed_point_sources": "flexmath",
"//projects/scratchpadd/scene:sources": "scratchpadd/scene",
"//projects/scratchpadd/scene/ds:sources": "scratchpadd/scene_ds",
```

```cpp
Scene::Display display;   // the top screen (3D, and the overlay's text layer)
consoleDemoInit();        // the bottom screen's console, for printf
Scene::Renderer renderer(display);
```

### On the 3DS

[`scene/3ds`](scene/3ds), with citro3d. `Display` is the top screen; the bottom screen stays the app's console.

- **Stereo** while the 3D slider is up: each eye apart by a third of the slider, objects as far as the camera's target at the screen's depth, the overlay at the screen's depth.
- **Meshes** are vertex buffers in linear memory, drawn by 16-bit indices (a mesh of more than 65,536 vertices, in turn).
- **Textures are loaded last row first** (`TextureTiles.hpp`): the GPU counts a texture's rows from the bottom, so loading an image's rows in reverse makes its t the scene's v (from the top) with no change to the texture coordinates. Textured meshes and the overlay's font atlas share it; without it the pictures were drawn upside down. A picture goes straight from the app's pixels into the texture's memory, and no other copy of it is kept.
- **Lighting is per vertex,** in the vertex shader, as on the DS (per pixel would halve how many pixels a frame can fill: [`3ds_benchmark`](scene/3ds_benchmark/README.md)); **fog is per pixel,** the GPU's fog table from `exp(-density x depth)`.
- **Lines and wireframes:** the GPU draws only triangles, so lines are quads that a vertex shader widens to a pixel on the screen, for each eye. A wireframe's lines are made once, the first time a mesh is drawn as one, edges in the same place joined, and drawn unlit.
- **Draws are kept during the frame** and drawn at its end, once for each eye: solid, then lines, then translucent farthest first, then the overlay.
- **Meshes and textures share the GPU's memory** (linear memory): `load` gives no mesh or no texture when there's no room for it, and what draws it draws nothing. What's unloaded is freed once the GPU has finished the last frame that can draw it, without the app waiting, so it takes its room a frame or two longer, or until a load needs it. A picture replaced (`replace`, all of it or a band) is written over the one before; while the GPU may still be drawing that for the last frame, it goes in another texture of its size instead (`Spares.hpp`), which takes its place: a picture replaced every frame swaps between two, and the spare is freed once a frame goes by without it. With no room for one, `replace` waits for the GPU.
- **Counts:** `lastFrame()` counts triangles and draws (each once, though stereo draws them twice), and `lastFrameTimes()` the GPU's and CPU's time. The build's `scene` rule checks a scene's models against 45,000 triangles.

The Cyclone ragdoll and the Blender models example run on it. A 3DS app builds it from its Makefile, with these `extra_srcs`; `scratchpadd/scene/src scratchpadd/scene_3ds/src scratchpadd/overlay_text/src` in `SOURCES` (devkitPro's rules assemble its shaders from there); their `include` folders in `INCLUDES`; and `-lcitro3d` in `LIBS`:

```python
"//projects/scratchpadd/scene:sources": "scratchpadd/scene",
"//projects/scratchpadd/scene/3ds:sources": "scratchpadd/scene_3ds",
"//projects/scratchpadd/scene/overlay_text:sources": "scratchpadd/overlay_text",
```

```cpp
gfxInitDefault();
Scene::Display display;             // the top screen (citro3d)
consoleInit(GFX_BOTTOM, nullptr);   // the bottom screen's console, for printf
Scene::Renderer renderer(display);
```

#### Debugging on the 3DS

A shader can't log, and a hung GPU says nothing, so the backend has a debug mode ([`Debug.hpp`](scene/3ds/include/ScratchPadd/Scene/3DS/Debug.hpp)); the Blender example's 3DS app shows it with SELECT:

- **A watchdog** (`Debug::Watchdog`), a thread of its own: if `endFrame` hasn't finished in two seconds, the GPU has hung, and it writes which draws the GPU was sent last (each eye's meshes, wireframes, lines, the overlay) on the bottom screen and in `sdmc:/scene-3ds-hang.txt`.
- **Find a hang:** each frame sends only its first few draws, one at first, one more every half second, so the frame that hangs the GPU ends with the draw that does it, and the watchdog names that draw (the panel shows how many are sent). (At first each draw was sent alone and waited for, `C3D_FrameSplit` then waiting for the GPU's signal: on a New 3DS that wait itself never ended, as citro3d takes the same signal.)
- **Leaving parts out:** meshes, translucent ones, lines, wireframes, the overlay, fog and stereo, each off and on, to narrow down what's wrong in one build; and culling (back faces and meshes out of view), off to see what it saves or find a mesh wound the wrong way.
- **Views,** the vertex shader's output switched by a uniform (a few instructions a vertex, no branch): as usual, the normals as colours, the lighting alone, the vertex colours alone, and overdraw (each pixel brighter each time it's drawn, a twelfth at a time, with no depth test: the 3DS's limit is the pixels it fills).
- **A probe:** a cross on the top screen, moved with the circle pad, and the pixel under it read back from the screen's framebuffer (a frame or two old), decoded as the view has it (a normal's x, y and z, the light, how many times it was drawn).
- `Debug::Panel` shows them on the bottom screen's console, with the last frame's triangles, draws and GPU and CPU time.

Other tools:

- **Azahar's debugging widgets** (Citra's: Pica Command List, Pica Breakpoints, Pica Vertex Shader, which steps through a shader at a breakpoint, and Pica Surface Viewer) show what the GPU was sent and what a shader does, though not how the hardware differs: the geometry shader that hung a New 3DS ran in Azahar.
- **On the console,** Luma3DS's Rosalina menu has a GDB server (Debugger options), which `arm-none-eabi-gdb` can attach to over Wi-Fi to see where the CPU is: a CPU waiting for the GPU is a GPU hang.

### On desktops

An app depends on `//projects/scratchpadd/scene/desktop` and includes `ScratchPadd/Scene/Desktop/Display.hpp`; the build picks the backend.

| Backend | Where | How to choose it |
| --- | --- | --- |
| Metal (Apple's metal-cpp) | A Mac's default | `--//projects/scratchpadd/scene/desktop:backend=metal` (or `=auto`) |
| OpenGL 3.3 | The default elsewhere | `=opengl` (on a Mac too) |
| Vulkan | Any desktop | `=vulkan` |

- **They all draw the same frames:** the renderer test checks the same pixels on each. On screen, macOS shows a Metal window's colours as sRGB, converted to the display, and an OpenGL window's unconverted, so on a wide-gamut screen OpenGL's look a little more saturated.
- **Vulkan is loaded when the program runs,** so it builds anywhere, but runs only where there's Vulkan:
  - on a Mac through MoltenVK (Vulkan on Metal), which Bazel downloads with the program, so nothing needs installing;
  - on Linux with Vulkan's loader and a driver (`libvulkan1` and `mesa-vulkan-drivers`, the top-level README's Linux notes; Mesa's lavapipe draws on the CPU where the GPU has no Vulkan driver);
  - on Windows with the GPU maker's driver, or Microsoft's OpenCL, OpenGL and Vulkan Compatibility Pack (Mesa's Dozen, Vulkan on Direct3D 12).
  
  Without Vulkan the window doesn't open, and `Display::error()` says why.
- **Desktop-only extras** are in `ScratchPadd/Scene/Desktop/Desktop.hpp`, defined by every desktop backend (an app that uses them builds only for desktops):
  - vertex snapping to a grid (`Desktop::setVertexSnap`, Precision Flight's render precision);
  - `Desktop::ShaderPanel`, a Shadertoy-style GLSL shader drawn into a texture of its own (`iTime`, `iResolution`, `iMouse`, `uniform_color`) to show in an ImGui window (`imageId()`), as the shader playground does. The Metal and Vulkan backends compile it to SPIR-V when it's loaded (glslang), Metal then translating it to Metal's shading language (SPIRV-Cross); `ok()` and `error()` say if it couldn't;
  - `Desktop::readPixel`, a hidden window's last frame, for tests, and `Desktop::readFrame`, the whole of it at once, every pixel (`console_screens`' one window shows a hidden stage's frames with it, and records its own);
  - `Desktop::sampleNearest`, a texture drawn with nearest-neighbour sampling: scaled up, its texels stay sharp squares (a console's screen at a whole-number scale).
- **After each frame:** `Display::afterEachFrame` runs something once its renderer has finished a frame (a hidden display's frame can be read back by then): `console_screens` shows the stage's frame in its one window from there, so the window keeps up with every frame the app draws, the startup splash's too.
- **Several windows at once:** each `Display` has a `Renderer` of its own, and they can be drawn in any order (`console_screens`' hidden stage and the window showing it).

### On the web

[`scene/webgl`](scene/webgl), with Emscripten: the OpenGL backend's renderer (`scene/gl:renderer`, its shaders read as GLSL ES 3.00) on a WebGL 2 context on the page's canvas. An app depends on `//projects/scratchpadd/scene/desktop` as on a desktop, which picks it on the web. The demo's web build ([`demo/web/main.cpp`](demo/web/main.cpp)) shows what runs:

- **A system the page owns,** driven off `requestAnimationFrame` (`startWorkers()`, then `pass()` each frame: see [Lifecycle](#lifecycle)), as `start()` would block the page's loop.
- **Two builds,** both run by the smoke test, and a `static_assert` in the demo checks which has threads:
  - `--config=web`: on the page's thread, with no threads ([Platforms without threads](#threads)): every padd runs there by default, and `repeat()` comes from `pass()`.
  - `--config=proxy`: with threads (`-pthread`), `main()` on a worker that owns the canvas (`PROXY_TO_PTHREAD`), so a padd can have a thread of its own (the demo's `MidiInputPadd` does). The page must be served with COOP/COEP, as `//tools/web:serve` does.
- **The scene and ImGui,** the debug UI's windows drawn over it and used with the mouse and keyboard.
- **Input from the page:** its key and pointer events, through the input's web snapshot ([`input`](input/README.md#each-platform)): the pad (a few keys as buttons), the Display's keys, presses (`keyPressed`) and cursor, and ImGui's.
- **MIDI from the page** (`MidiInputPadd`'s web port, through Web MIDI), sent on the bus as on a desktop; a device plugged in while the page is open is found as the browser reports it.
- **Files** in Emscripten's file system, and **the audio engine** mixing on an `OfflineOutput`.

What doesn't yet: sound out (the mix isn't played), the network (as on a DS), files kept after the page closes (the file system is in memory), the browser's Gamepad API, and resizing or a HiDPI canvas.

To build and see it:

```bash
bazel build //projects/scratchpadd/demo:web-wasm --config=web
bazel run //tools/web:serve --config=web       # serves it and prints the URL to open
bazel run //tools/web:serve --config=proxy     # the build with threads
```

- **`--config=web`:** the web's programs build only with it, so `bazel build //...` skips them.
- **Nothing to install:** `MODULE.bazel` takes emsdk from the Bazel Central Registry, and Bazel downloads Emscripten the first time a web program is built.
- **The smoke test** (`//tools/web:web_smoke`) loads it in a headless browser and checks each of the above; it needs Node.js, Playwright and a Chromium. See [`tools/web`](../../tools/web/README.md).

## Debug UI

The `debug_ui` package puts Dear ImGui on a desktop `Display`, with ScratchPadd's look, for panels, sliders and stats over the scene, with ImGui's renderer for the build's desktop backend (Metal, OpenGL 3 or Vulkan). On the web it's ImGui's OpenGL 3 renderer without GLFW (`src/ImGuiWeb.cpp`), given the page's mouse and keys each frame. It's never compiled for the DS.

```cpp
ui_ = std::make_unique<ScratchPadd::DebugUi::Ui>(*display_); // after the renderer
// each frame, after pollEvents and before any ImGui window:
ui_->newFrame();   // ImGui is drawn last, when the renderer ends the frame
```

- **Control panels:** `DebugUi::ControlPanels` shows every padd's controls in one **Controls** window, a tab for each padd (see [Controls](#controls) above), in the order the padds first answered; drag a tab to move it. A tab is labelled with the padd's name less "Padd", as on a handheld. A window padd sends a `ControlRequest`, hands each `ControlSnapshot` to `show()`, and draws the window each frame; edits go straight back to the padd each came from. The window opens at the bottom left unless the padd places it (`ControlPanels(send, ImVec2(1, 0))`: the top right, as the Cyclone padds example and Precision Flight do).
- **`DisplayPadd`** is a window for any system: a small lit scene, every padd's control panel, and ImGui's demo window. The ScratchPadd demo uses it.
- ImGui keeps no `imgui.ini`, so panels open in the same places each time.

### The look

Every ScratchPadd window uses one look for Dear ImGui (`ScratchPadd/DebugUi/Theme.hpp`), which `DebugUi::Ui` sets when it starts ImGui (`Theme::Colors::Dark`, or `Light` if asked):

| | |
| --- | --- |
| Colors | A mid-century palette: walnut, charcoal and cream, with teal title bars, orange for sliders, check marks and pressed buttons, and mustard for headers and selections. `Dark` is walnut with cream text; `Light` is cream and sand with dark text. Each is one `Palette` of 13 colors in `Theme.cpp`, from which every one of ImGui's colors is set, so changing the look means changing those. Windows are opaque, so panels that overlap don't show through each other. |
| Spacing | Roomy: 12 by 10 px around a window's contents, 8 by 5 inside frames, 10 by 7 between items; corners rounded 4 px (windows 6) |
| Titles | **Futura** Medium, 20 px (larger than the text's 15 px, because Futura's lowercase letters are short and Questrial's tall: at 17 px titles looked smaller than the text), where the system has it (macOS's own, `/System/Library/Fonts/Supplemental/Futura.ttc`, read when the program starts; Futura's license doesn't let it be shipped), and otherwise **Jost** Medium, a free font made in Futura's spirit |
| Text | **Questrial**, 15 px: a free geometric sans of the same family, chosen over Jost, Poppins and Didact Gothic because it stays legible at small sizes (its lowercase letters are taller) |

- **Titles in the title font:** ImGui draws a window's title with whatever font is current when the window begins, so `Theme::beginWindow(name, open, flags)` begins it with the title font and then goes back to the text font. Use it in place of `ImGui::Begin()` (and still call `ImGui::End()`). `Theme::heading(text)` writes a heading inside a window in the title font, and `Theme::titleFont()` gives the font itself. ScratchPadd's control panels, the shader playground, Precision Flight and Cyclone in padds use them; windows that call `ImGui::Begin()` directly (the ImGui demo's) get text-font titles.
- **Fonts are compiled in.** Jost and Questrial (both under the SIL Open Font License) are downloaded by Bazel, pinned by checksum in `MODULE.bazel`, and turned into C++ arrays by [`tools/embed_file`](../../tools/embed_file/README.md) when the debug UI is built, so a program never has to find a font file. Their licenses are downloaded with them and travel in the runfiles of every program that uses the debug UI.
- **Sizes stay sharp on high-resolution screens:** ImGui 1.92 and later draw fonts at the screen's own resolution, so nothing needs scaling by hand.

## Audio

`AudioPadd` plays sounds and music for the other padds, which ask it with messages. It runs on macOS, Linux and Windows through the system's sound device, on the Nintendo 3DS through its DSP, and on the Nintendo DS on its hardware sound channels (see [On the Nintendo 3DS and DS](#on-the-nintendo-3ds-and-ds)). `AudioPadd.hpp` picks one of two implementations, with the same name and messages: `AudioPadd/MixingAudioPadd.hpp` mixes in software with the audio engine (desktops and the 3DS; its output, `PlatformAudioOutput`, is the sound device or the 3DS's DSP), and `AudioPadd/HardwareChannelsAudioPadd.hpp` plays each sound on one of the DS's 16 channels. Everything below is the mixing one; the DS's differences are in that section.

```cpp
#include <ScratchPadd/Audio/Messages.hpp> // from //projects/scratchpadd/audio:audio_messages
using namespace ScratchPadd::Audio;

// In prepare(): find AudioPadd once (an empty address if the system has none)
audio_ = addressOf("AudioPadd");

// Load a file, or samples made in code, once
sendTo(audio_, LoadSound{.name = "door", .path = "sounds/door.wav"});
// Then play it, as often as wanted
sendTo(audio_, PlaySound{.name = "door", .settings = {.volume = 0.8f, .pan = -0.3f}});
sendTo(audio_, PlayMusic{.path = "music/theme.mp3", .settings = {.loop = true}});
```

| Message | Does | Answer |
| --- | --- | --- |
| `LoadSound{name, path}` | Loads a WAV, FLAC or MP3 file as a named sound, replacing any of that name | `SoundLoaded{name, ok, error}` |
| `LoadSoundSamples{name, samples, rate, channels}` | Loads samples made in code (a `shared_ptr` to interleaved floats, so sending copies nothing) | `SoundLoaded` |
| `LoadSoundPcm16{name, samples, rate, channels}` | The same with 16-bit samples, such as the sounds made in code rendered when the program is built (`MadeSoundsPcm16`): no float work, for the DS | `SoundLoaded` |
| `LoadSoundImaAdpcm{name, bytes, rate}` | IMA-ADPCM in the DS's layout (`ImaAdpcm.hpp`), mono: bytes that last as long as the sound is loaded (compiled in), which the DS plays from where they are; decoded as they load elsewhere | `SoundLoaded` |
| `LoadMadeSound{name}` | A sound made in code by its name (`MadeSounds::made`), made as it loads at the mixer's own rate in float: no coding's noise, no resampling. The DS's AudioPadd answers that it can't (float takes it seconds: render them when the program is built) | `SoundLoaded` |
| `UnloadSound{name}` | Unloads a sound; its voices stop at once | |
| `PlaySound{name, settings, tag}` | Plays a loaded sound (`tag`: a number of your own, to stop it by; none unless given) | `Playing{name, voice, ok, error}`, then `VoiceFinished{name, voice}` when it ends |
| `PlayMusic{path, settings}` | Streams a music file, decoded as it plays | `Playing`, then `VoiceFinished` |
| `StopVoice{voice}`, `SetVoice{voice, settings}` | Fades one voice out, or changes how it plays | |
| `StopTagged{tag}` | Fades out every sound played with `tag` (a scene's, as it's cut short), with no need to have kept their voices. Whoever played it: two padds using the same tag stop each other's sounds, so give each padd tags of its own | |
| `StopMusic{}`, `StopAll{}` | Fades out all music (MIDI files too), or everything | |
| `PlayMidi{path, settings}` | Plays a MIDI file (`.mid`) on the instrument; one at a time | `Playing`, then `VoiceFinished` |
| `PlayMidiSequence{name, sequence, rate, settings}` | The same for a sequence made in code (a `shared_ptr`, its frames counted at `rate` a second), such as a game's tunes | `Playing`, then `VoiceFinished` |
| `PlayMidiEvent{event}` | Plays a MIDI event on the instrument now, e.g. `MidiEvent::noteOn(0, 60, 100)` | |
| `LoadSoundFont{path}` | Plays MIDI with a SoundFont's instruments from now on | `SoundFontLoaded{path, ok, error}` |
| `UseBuiltInInstrument{}` | Goes back to the built-in instrument | |

- `settings` (`VoiceSettings`): `volume` (1 is as recorded), `pan` (a balance: -1 is left only, 0 both sides as recorded, 1 right only), `pitch` (playback speed: 2 is an octave up and half as long), and `loop`. A volume, pan or pitch that isn't a number (NaN or infinity) is refused, saying why, and a voice set to one plays on as it was: mixed, it would silence every other sound. A group's volume or the master's that isn't one is refused too, and stays as it was.
- Answers go back to the padd that asked, with `reply()`: handle `Playing`, `VoiceFinished` or `SoundLoaded` to hear them, or don't. They come in the order things were asked. The demo's `StoryPadd` plays a tune on a vibraphone, a note a chapter, and a chime made in code every fifth, without listening for answers.
- Controls: `master`, `sounds` and `music` volume (0 to 1), `mute`, and `previews`. Sounds and music are mixed in two groups, each with its own volume under the master volume.
- **A change from a control panel is heard** at its new level, so whoever's adjusting it hears the result without anything else playing: a note for `master` and `sounds`, a chord on the instrument for `music`, and a bright chord for unmuting (muting is heard as the silence). A swipe changes a control many times a second, so a preview starts at most every 0.3 s, and the one playing carries on at the volumes as they change. Instrument notes are played on MIDI channel 16, which apps leave alone, so a preview can't cut off one of their notes. `previews` off turns them off. Both AudioPadds play them, from the same rules ([`AudioPadd/ControlPreview.hpp`](audio/include/AudioPadd/ControlPreview.hpp)).
- Padds that only send these messages depend on `:audio_messages`, not the engine. AudioPadd itself is in `:audio`.
- Sound files are found from the working directory, like any other file. Loading decodes the whole file (and converts it to the output's rate) on AudioPadd's thread, so load sounds before they're needed. Music is decoded half a second ahead as it plays, so it can be long.

**MIDI.** MIDI files and events play on one instrument:

- **The built-in instrument** (`BuiltInSynth`) needs no files, so MIDI works everywhere from the start. Each of General MIDI's 16 instrument families (pianos, organs, guitars, strings, brass, synths, ...) has its own simple tone and envelope, and channel 10 plays synthesized drums. It follows volume, expression, pan, sustain, pitch bend (two semitones), all-notes-off and all-sound-off. It's for sketching and for the 3DS; it doesn't sound like real instruments.
- **A SoundFont** (`.sf2`, or the Ogg-compressed `.sf3` on desktops) sounds like one, played with [TinySoundFont](https://github.com/schellingb/TinySoundFont) (MIT). No SoundFont is in the repo. The demo uses [FluidR3Mono](https://github.com/musescore/MuseScore/tree/v3.6.2/share/sound) (MIT, General MIDI, 24 MB), which Bazel downloads only when the demo is built (`@fluidr3_mono_soundfont`, pinned by checksum; its license is downloaded beside it). Loading reads every sample into memory as floats: FluidR3Mono takes about 4 s and 250 MB, and AudioPadd's thread does nothing else meanwhile (sounds and MIDI already playing carry on; streamed music can run dry). On a 3DS, use the built-in instrument or a small `.sf2`.
- A MIDI file is read into a sequence when played and timed on the audio thread, in 32-frame steps, so each event lands within a millisecond of its time whatever AudioPadd is doing. Its `settings`: volume and pan as for any voice (applied to the instrument), `pitch` is speed, `loop` starts it over. Events and files play in the Music group.
- **A tune starts with its channels as new**, and again each time round: volume, expression, pan, bend, pedal, instrument and bank as on an instrument just turned on, whatever the tune before (or an event) left there. As it ends, stops or comes round, its notes are let go, and what still rings dies away as it was, untouched by what follows. The channels it doesn't play on are left alone, for a keyboard, say.
- Levels: a chord at velocity 100 peaks around half of full scale on the built-in instrument. SoundFonts play 4 dB down, so FluidR3 averages about as loud (its instruments' own levels vary by over 15 dB; the limiter catches the loudest).
- To hear the instruments, `bazel run //projects/scratchpadd/audio:render_instrument_samples` writes WAV files to `.audio-samples/` in the repo (git-ignored): each of the 16 families playing an arpeggio and a held chord, and the drums, on the built-in instrument and on FluidR3.
- The instrument plays up to 48 notes at once (`EngineConfig::instrumentNotes`); more take over the oldest or quietest. Everything either instrument needs is allocated when it's made, so playing allocates nothing on the audio thread (TinySoundFont's voices and channels too; the tests check it).

**How it works.** The engine (`audio/core`) is two halves joined by two wait-free queues:

- The *mixer* runs on the sound device's thread and only mixes: it never locks, allocates, frees memory or waits, since a late buffer is heard as a click. It reads commands (play, stop, set, volumes) from one queue and reports voices that ended on the other.
- The *engine* runs on AudioPadd's thread and does the slow work: decoding and resampling files when they're loaded (with [miniaudio](https://miniaud.io)), decoding music ahead into a ring buffer, and freeing memory once the mixer says it's done with it. AudioPadd calls its `update()` every 20 ms.
- **When every voice is busy** (`EngineConfig::maxVoices`, 32 by default), a new sound takes over the one that matters least: the lowest priority (`VoiceSettings::priority`, `kNormalPriority` unless set; a touch's answer at `kTopPriority`), then the quietest, then the oldest. It fades out over one block and is reported finished; a new sound that matters less than all of them is refused instead. Music and MIDI are never taken over, and take over a sound when they need a voice. The rule is `whichGivesWay` (Voice.hpp), the same on the DS's hardware channels. So a burst of sounds keeps the ones that matter, as game audio does. `EngineConfig::whenVoicesFull = WhenVoicesFull::Refuse` refuses every new sound instead. (Found with the Cyclone demos' knocks: refusing kept the burst's first, quiet hits and lost the loud ones after.)
- **Sounds made in code** (`ScratchPadd::Audio::MadeSounds`, the `:audio_made_sounds` library, which needs nothing else): a chime, a knock, a blast, a note, a shot, a zap, a whoosh and a crackle; a game's small sounds, short to keep a DS's memory and gentle (a tap, a refusal's "no", dice shaken, a die's knock as a soft, a firm and a hard hit, a card's flick, a result's ping: Cosmic Hex's); others of several parts, about half a second each and as gentle (four drops, a flame catching, four glass rings, three wooden plucks, chips of stone landing, a quick run up: its planets turned over); dice made as struck things sound (`dieKnock`, `diceShaken`: modal synthesis, a push half a sine as long as the two touch ringing a `DiceTable`'s modes, each a two-pole resonator, so a harder hit, touching for less time, is brighter; plastic dice on a felt tray, `kFeltTray`, the game's, and on a wooden table, `kWoodenTable`); each by its name too (`made`); and two loops, an engine and wind, each peaking at 0.9, to play without sound files. A loop's end runs on into its start without a click (made a little long, with the extra faded into the start), so it plays seamlessly with `loop` set, and played faster it sounds faster. The demo's StoryPadd, the 3DS demo, the Cyclone demos and Precision Flight use them.
- **A limiter on the whole mix** keeps it from clipping: where sounds add up past full scale (a loud SoundFont instrument, many sounds at once), it turns the mix down at once, then gives the gain back over about 0.1 s. Below full scale the mix passes through untouched. `MixerStats::limitedBlocks` counts the blocks it acted on.
- A sound of one channel is kept as one (every sound made in code is) and read for both sides as it's mixed, so it takes half of what stereo does.
- Sounds are resampled once, when loaded, so mixing is a copy, or a linear interpolation for a pitched voice. Volume and pan changes, and stops, ramp over one block (up to 1024 frames) rather than jump, so they don't click.
- `Output` is where the mix goes: `DeviceOutput` plays through miniaudio's device (Core Audio, PulseAudio/ALSA/JACK, WASAPI; with no sound device it falls back to miniaudio's silent null device, so the engine still runs), and `OfflineOutput` mixes only when asked, which the tests use to check exact samples. Tests swap AudioPadd's output with `AudioPadd::outputFactory()`.
- **On a 3DS**, `NdspOutput` ([`audio/3ds/output`](audio/3ds/output/include/ScratchPadd/Audio/NdspOutput.hpp)) plays through the DSP with libctru's ndsp, at the DSP's own rate (about 32,728 Hz, so nothing is resampled on the way out), in four 512-frame buffers (16 ms each, 64 ms in all). The DSP's callback only wakes a mixing thread, one priority step above the app's, which refills the buffers the DSP has finished, as SDL's 3DS audio does; it counts underruns and times each mix. Whoever owns the engine calls `Engine::update()` regularly: AudioPadd does every 20 ms, as on desktops, and an app using the engine directly (the audio demo below) does each frame. ndsp needs the DSP's firmware at `sdmc:/3ds/dspfirm.cdc`, dumped from the console with DSP1; without it the engine reports so and stays silent (`update()` then takes what it's asked in the audio thread's place, so commands don't pile up and unloaded sounds are freed).
- `MixingScope` (`RealTime.hpp`) marks the audio thread while it mixes, and allocations made there are counted: TinySoundFont's report themselves, and tests report every `new`. The tests check the count stays at zero.
- The core is plain C++ with no other ScratchPadd dependency, and doesn't throw or need RTTI, so it builds for the 3DS. Two 3DS apps check it there:
  - **[`audio/3ds/selftest`](audio/3ds/selftest/BUILD)** runs the core's checks on the console's own CPU and times a mix: 16 pitched voices take 94 ms per second of audio in the Azahar emulator, and 16 notes of the built-in instrument 113 ms. It shows the results on the top screen, writes them to `scratchpadd-audio-selftest.txt` on the SD card, and once the tests are done serves them over Wi-Fi (port 5005: `tools/console_log`, [`debug_log`](debug_log/README.md)). `bazel run //projects/scratchpadd/audio/3ds/selftest:scratchpadd-audio-selftest` builds it (needs Docker: [`tools/devkitpro`](../../tools/devkitpro/README.md)) and opens it in the Azahar emulator, which Bazel downloads; the results file is then in `.azahar/user/sdmc` ([`tools/azahar`](../../tools/azahar/README.md)).
  - **[`audio/3ds/demo`](audio/3ds/demo/BUILD)** plays through the DSP by itself: a tune on the built-in instrument and a chime every two seconds, with the output's figures on the top screen (buffers queued and mixed, underruns, mix time, voices, notes) and in `scratchpadd-audio-3ds-demo.txt` on the SD card. In Azahar it plays with no underruns, mixing each 15.6 ms buffer in under 2 ms. `bazel run //projects/scratchpadd/audio/3ds/demo:scratchpadd-audio-3ds-demo` opens it.

miniaudio (public domain or MIT-0), TinySoundFont (MIT) and stb_vorbis (public domain or MIT) are downloaded by Bazel; nothing needs installing. On Linux it finds PulseAudio or ALSA when the program runs, so no development packages are needed to build.

### MIDI input

`MidiInputPadd` (`//projects/scratchpadd/midi_input`) plays MIDI keyboards and controllers, on desktops, with [RtMidi](https://github.com/thestk/rtmidi) 6.0.0 (MIT-style, downloaded by Bazel): Core MIDI on macOS, ALSA on Linux, Windows MIDI on Windows.

- **Its ports are its platform's** (`MidiPorts.hpp`): RtMidi's on desktops (`src/MidiPortsRtMidi.cpp`), and on the web the browser's one stream (`src/MidiPortsWeb.cpp`), which the page feeds through the `webMidiEvent` export. On the web the port is open while a device is connected: the page tells `webMidiInputs` how many on each Web MIDI `statechange`, and the padd looks again then, instead of every second. With threads those exports run on the browser's own thread, so a lock has a port close only between them. The build picks one, so the padd is the same on both.

- It listens on every MIDI input port, and opens ones plugged in later within a second (it looks again every second, by port name), letting go of ones unplugged. Its `ports` control lists them. To listen on only some, set `MidiInputPadd::portFilter()` (a test of each port's name) before the system starts. MIDI ports belong to the whole machine, not one program, so the tests use it to hear only their own virtual keyboard: Bazel runs tests side by side, and without it each would play the others' notes.
- Each note, controller or other channel message is broadcast as `MidiInput{event, port}` (`:midi_input_messages`), for any padd to handle, and, with the `playThrough` control on (the default), played on AudioPadd's instrument with `PlayMidiEvent`. The demo includes it, so a keyboard plugged in plays the demo's instrument (FluidR3Mono once loaded).
- System messages (clock, SysEx, active sensing) are left out.
- RtMidi calls back on its own thread; the callback only queues the event for the padd's thread.
- An open port's errors are logged, not thrown: on Windows, closing a port that was unplugged fails, and RtMidi would otherwise throw from its destructor, ending the program.
- On a machine with no MIDI system (Linux without ALSA's sequencer, as in a container) it logs that once and carries on; its tests are skipped there.
- Building on Linux needs ALSA's development package, `libasound2-dev` (see the top-level README's Linux notes).

## On the Nintendo 3DS and DS

Padds run on both as on desktops, threads and all. devkitPro gives the C++ library real threads on each: libctru's on the 3DS, and calico's on the DS (calico is devkitPro's system library under libnds), so `std::thread`, mutexes and condition variables work and a padd can have a thread of its own, at the priority its `runs()` asks for (on a console it decides what runs: see [Threads](#threads)). Two things don't work on the DS: a timed wait (`condition_variable::wait_for` returns at once, so `EventTimer` sleeps in slices there), and `std::thread::detach()`, which ends the app (melonDS powers off; a DS Lite with an R4 hung on a white screen), so keep a thread and join it. The two demos are the same three padds; [`handheld/include/HandheldDemo.hpp`](handheld/include/HandheldDemo.hpp) holds what they share, and each adds a `ScreenPadd` for its own screens and buttons:

| Padd | Runs on | Does |
| --- | --- | --- |
| `GamePadd` | the main thread | reads the buttons, the circle pad and the touch screen and publishes them as shared state ([`input`](input/README.md)) |
| `ScreenPadd` | the main thread, where devkitPro's examples run the frame loop (and, on the 3DS, the HOME Menu's checks) | the frame loop: reads the pad GamePadd published and sends each face button pressed as a message; shows what the other padds send it. Each frame queues the next, and waiting for the screen's refresh paces them at 60 a second |
| `SoundBoardPadd` | its own thread | gives AudioPadd a chime, a knock and a blast, plays them for A, B and X, and a tune for Y; shows a timer and logs AudioPadd's answers (the chime plays by itself once all three have loaded, so the log shows sound works without a button) |
| `AudioPadd` | its own thread | plays them: through the 3DS's DSP, or on the DS's hardware channels |

```bash
bazel run //projects/scratchpadd/3ds/demo:scratchpadd-3ds-demo   # needs Docker running; opens Azahar
bazel run //projects/scratchpadd/ds/demo:scratchpadd-ds-demo     # opens melonDS
```

They build like any 3DS or DS app here (`.3dsx` and `.cia`, or `.nds`; see [`tools/devkitpro`](../../tools/devkitpro/README.md)). In the emulators the padds report their threads, the timer counts, the three sounds load and the chime plays, at 60 frames a second. START quits. [Cyclone's DS app](../cyclone/README.md#on-the-nintendo-ds) runs the ragdoll's physics in a padd the same way.

**Every padd's controls, on the bottom screen.** Both demos show the padds' text on the top screen; SELECT shows the controls on the bottom screen (the touch screen), and hides them again: a row of tabs across the top, one for each padd with controls (AudioPadd's volumes and mute, here; the [Cyclone ragdoll on a DS](../cyclone/README.md#on-the-nintendo-ds) has three), and the chosen tab's controls listed under it with their values.

| Button | Does |
| --- | --- |
| L, R (or tap a tab) | The tab to the left or right |
| Up, down (or tap a row) | The control above or below |
| Left, right | Steps the chosen control: a number through its range (a twentieth of it at a time; 0.1 without a range), an integer by one, a string through its allowed values (round and round), a boolean off or on. Free text is shown but not edited. |
| A (or tap a boolean's row) | Toggles a boolean |
| Swipe a row left or right | Steps its control a step for each text column the stylus moves (8 pixels), back again as it comes back: a number crosses its whole range in about 20 columns (an integer with a range more than 20 wide steps by a twentieth of it, rounded down), a string goes through its allowed values. Booleans are tapped, not swiped. |
| SELECT | Shows or hides the panel; while it's shown, the buttons are its, not the app's |

It speaks the same controls protocol as the desktop's panels: the screen padd sends a `ControlRequest`, shows each `ControlSnapshot` as a tab, and sends each edit straight to its padd as a `ControlChange`; the padd's reply confirms it.

- **The layout, the tabs and the stepping** are `HandheldControls::ControlTabs` (`handheld_controls`), the same on both and tested on desktops; its input comes from the pad (`panelInputFrom(before, now)`, also tested on desktops).
- **`ConsolePanel.hpp` prints its lines,** the same code for both, as libnds' and libctru's consoles take the same escape codes. It handles two differences between the consoles:
  - libnds counts a cursor position's rows and columns from 0, libctru (as ANSI does) from 1;
  - writing a console's last column moves its cursor to the next line (and on the bottom row scrolls the screen), so the panel is a column narrower than the console (`usableColumns`).
- **`printLine(row, columns, format, ...)`** prints an app's own text the same way on either console (rows from 0, cut so it never wraps or scrolls); the demos and the Cyclone ragdoll use it.
- **It's redrawn only when something on it changes,** as formatting numbers is float work, slow on the DS.

How the builds differ from a desktop's:

- **The sources are staged into devkitPro's `Makefile`**, from filegroups next to each package: `basis:sources`, `messages:sources`, `utilities:sources`, `handheld:sources`, `handheld_controls:sources`, `app_ended:sources`, `input:sources`, `audio:audio_padd_sources` with `audio:audio_core_sources` (3DS) or `audio:audio_core_without_engine_sources` (DS), `audio/made_sounds_pcm16:sources`, and spdlog's (see each demo's `BUILD`).
- **RTTI and exceptions stay on.** devkitPro's templates turn both off; ScratchPadd needs RTTI (each message's type) and exceptions (a control of the wrong type), so the demos' `Makefile`s leave them on, and compile as C++26 (`-std=gnu++26`).
- **Logging is off** (`spdlog::set_level(spdlog::level::off)`): the screens are the app's. spdlog itself builds and runs on both.
- **The sounds are made when the app is built,** as making them on the DS, in software float, took 24 seconds (with the screens blank meanwhile):
  - **On the 3DS,** compiled in (`audio/made_sounds_pcm16`): a program on the build machine writes the sounds made in code as 16-bit samples, `tools/embed_file` compiles them in, and the sound board loads them with `LoadSoundPcm16`. The tune is a note every 250 ms from the sound board's `repeat()`.
  - **On the DS,** as files in its file system (below): `handheld:write_demo_files` writes the three sounds as WAV files, one in each format the DS's AudioPadd reads (`sounds/chime.wav` 16-bit, `knock.wav` 8-bit, `blast.wav` IMA-ADPCM), and the tune as a MIDI file (`music/tune.mid`), which AudioPadd plays looping. `DemoFiles_test` checks they read back as the DS reads them.

**The DS needs more.** Its CPU is an ARM9 at 67 MHz with no floating-point hardware and no atomic instructions, and calico leaves out two things the C++ library relies on. [`ds/platform`](ds/platform/BUILD) fills them in, and DS apps stage it into their build:

- **`std::atomic`** (`src/atomics.c`): GCC turns atomic operations into calls to libatomic's functions on this CPU, and devkitARM has no libatomic for the DS. These are those functions, each made atomic by turning interrupts off for its few instructions (the DS has one core, and calico switches threads only on an interrupt).
- **A clock** (`src/clock.c`): calico doesn't provide newlib's `clock_gettime()` hook, so `std::chrono::steady_clock` read garbage and every timed wait went wrong. This provides it from calico's tick counter (about 523 kHz), starting the counter if nothing has yet (calico starts it lazily, and until then it reads 0). The wall clock is the DS's real-time clock carried forward by the same ticks, as the real-time clock counts only whole seconds, and newlib times condition-variable waits against it.
- **Timers sleep in slices** (`EventTimer.hpp`): calico has no timed wait on a condition variable (its `CondVar` has only an untimed wait), so `std::condition_variable::wait_for` returns at once there. On the DS, the thread behind each `repeat()` sleeps in 5 ms slices instead, checking for `stop()` between them.
- **No time slicing:** calico runs the highest-priority thread that's ready, and doesn't share the CPU between threads of the same priority, so a padd doing long work holds it until it waits. Padds wait whenever they're idle, so ordinary apps are fine (the main thread, which draws, still takes over each frame), but long work in a padd keeps the others waiting.
- **AudioPadd plays on the hardware channels** (`AudioPadd/HardwareChannelsAudioPadd.hpp`): the engine mixes in float, far too slow there. Sounds are kept as the hardware plays them, mono: 16-bit, 8-bit, or IMA-ADPCM, each played on one of the 16 channels at its rate times its pitch, with its volume and pan (and the group, master and mute controls; one softer than the hardware's softest, 1 of 127, plays at that, so settings turn a sound down but never off, and only 0 is silent); with every channel busy, the sound that matters least gives way (the same rule as the engine's voices, `whichGivesWay`; music files are never taken over), or the new one isn't played and `Playing` says so. `VoiceFinished` is worked out from a sound's length. Sounds stopped by their tag (`StopTagged`) fade over 0.06 s, a step each 10 ms, as a channel stopped at once clicks. MIDI events play `MadeSounds::note` at each note's pitch, and a knock on the drum channel, at the sequence's own priority (a game's music below its sounds); a note rings out its decay. The two are rendered when the program is built as IMA-ADPCM (`MadeSoundsImaAdpcm`: 14,756 bytes, a quarter of 16-bit's 58,982) and played from the program, never copied. What the padd does with each message is `HardwareChannelsPlayer`'s, told the time at each call, so it also runs on a clock of its own (`scripted_play --listen`, its tests). The channels are played through `SoundChannels`: libnds's on a DS (`LibndsChannels`), a recording on desktops (`RecordingChannels`), so the padd runs on the Mac for tests (`:hardware_channels_audio_padd`); a recording given a clock frees its channels as their sounds play out, as the hardware does, and mixes itself down to stereo samples as the DS's channels would play them (`mixDown`). SoundFonts aren't supported (too big, and played in float), and are answered with why.
- **IMA-ADPCM in the DS's layout** (`ImaAdpcm.hpp`, in `audio/wav_reader`): our own encoder and decoder, integer only: a 4-byte header (the first sample, the first step's index), then two samples a byte, whole words. `render_made_sounds RATE --ima-adpcm` writes sounds made in code that way when a program is built, and `LoadSoundImaAdpcm` loads bytes that stay where they are (compiled in): the DS's hardware plays them as they are; the mixing AudioPadd decodes them as they load.
- **Files, from the app's file system.** A DS cartridge carries a file system (NitroFS) in its `.nds`: `devkitpro_nds_app`'s `nitro_files` packs files into it when the app is built, the app mounts it with `nitroFSInit(nullptr)` (in libfat, so the `Makefile` links `-lfat`), and reads them as `nitro:/path`. The DS's AudioPadd then takes:
  - `LoadSound`: a WAV file, read with integer arithmetic only (`audio/wav_reader`): 8-bit PCM (kept 8-bit, which the hardware plays as it is, at half the memory), 16-bit PCM, or IMA-ADPCM (a quarter of 16-bit's size on the cartridge, decoded to 16-bit when loaded). Stereo is mixed down to mono. A cut file plays as far as it goes.
  - `PlayMusic`: a WAV file in the music group, loaded whole (there's no streaming), so keep music short.
  - `PlayMidi`: a MIDI file, one at a time, on the instrument above (and `PlayMidiSequence`, the same for a sequence made in code, its frames at a rate of its own). Its notes are played by AudioPadd's `repeat()`, every 10 ms, so each may be up to 10 ms late. `pitch` is its speed, and `loop` starts it over. (MP3 and FLAC aren't read: decoding them in software would take the CPU the app needs.)
- **The app is small enough:** the demo's `.nds` is about 900 KB with its files (about 50 KB of them), of the DS's 4 MB.

### Performance on the consoles

What makes code fast on a DS (and a 3DS) is mostly what it avoids. Each rule here was measured (with `FrameProfile` in melonDS and on hardware), and each is written where it's used, with why; this is the list in one place.

| The DS hasn't... | So | Where |
| --- | --- | --- |
| floating-point hardware: every `float` sum is a library call | maths in whole numbers or fixed point: the scene's `Scalar` is flexmath's Q16.16 on the DS; text is Silkscreen's pixels placed in whole numbers (`Font::pixelRectangles`, the DS renderer's text layer); triangles are filled in 1/256ths of a pixel; places that never change are worked out once (Cosmic Hex's `BoardPieces` keeps each hex's centre and corners) | `scene/include/.../Types.hpp`, `overlay_text`, `scene/ds/src/Renderer.cpp`, Cosmic Hex's `BoardPicture` and `BoardPieces` |
| a divide instruction | the hardware divider and square-root unit (flexmath's `FixedPointNds.hpp`), and fewer divides: a vector squared directly when its numbers are in range, a length worked out once, no divides for an unscaled mesh | flexmath, `Vector3::length`, the DS renderer's `drawNow` |
| fast main memory | pixels moved as words, not bytes (`Scene::Colour` is word-aligned), two pixels to a store when copying to the screen (`ConsoleScreens`); nothing drawn or copied that hasn't changed (the 3D's last frame shown again by itself, the text layer's changed rows, Cosmic Hex's map redrawn only where pieces changed) | `Scene::Colour`, `console_screens`, Cosmic Hex's `BoardPicture` |
| much memory (4 MB; a Cosmic Hex game leaves about 460 KB to grow into) | no buffer a frame: reused lists (`thread_local` in `overlayVertices` and `Font::ink`), a frame arena for the bots, drawing over another picture rather than copying it (`Canvas::over`); a screen's pictures in the DS's own 16-bit pixels, half of 32 (`ScreenPixel`) | `overlay_text`, `frame_arena`, `canvas` |
| a second CPU core for the app | the bots think while the screen waits for its refresh; work that would stall a frame is done before it's needed (Cosmic Hex draws every picture from its recipe at the start, then fades the title in) | Cosmic Hex's app (`starting()`) |
| time to spare in physics | the contacts' sweeps stop once nothing changes (Cyclone's `sweepTolerance`) and the dice step 30 times a second | Cyclone, Cosmic Hex's `DiceTray` and `PlatformProfile` |

Hot functions are marked `[[gnu::hot]]`, which the DS builds put in ITCM, its fast instruction memory. The 3DS has floating-point hardware and more memory, so most of these matter less there, but the same code runs on both.

## Packages

- **`//projects/scratchpadd/basis`**: The core: `Base`, `System`, `SystemBuilder` (which returns the system as a `std::unique_ptr`), `AboutPadd`, `MessageStats` with `MessageStatsPadd`, `MemoryStats` (allocations, and by padd with the most each has had in use, with the counting allocator, and the heap's own figures; the last allocation the heap refused, and in a debug build where it was asked for) and `StackDepth` (how deep each of a DS's threads' stacks has gone: painted when the thread starts, read later; a debug build paints each padd's thread). Depend on this; it includes `messages` and `utilities`
- **`//projects/scratchpadd/messages`**: The message wrapper (`Message`, `makeMessage`; `makeMessageBy` and `Base::sendMade`, contents built in the message itself, for big ones on a small stack: copies of a game state on a DS thread's stack overflowed it), `Text`, and the control types
- **`//projects/scratchpadd/motion`**: Things moving over time, the same on every platform: curves (`Linear`, `EaseIn`, `EaseOut`, `EaseInOut`, `Gentle` (smootherstep: softer at both ends, Cosmic Hex's tiles lifting off the board), `Pull`, speeding up then braking evenly, the Cosmic Hex dice glass's, `Settle`, a small overshoot (follow-through), and `Anticipate`, a small pull back first (a wind-up)), `arc` (a curved path between two points, its middle pushed out), `Showing` (something shown since a moment, on any clock), `Track`s carrying a value (a float or an array of them) along a curve on the caller's clock (the game's `GameClock`, so pausing freezes them), `Script`s timing steps one after another or together, and `FixedSteps` for a physics simulation stepped at a fixed rate under a varying frame rate (Gregory vol. 1 8.5, vol. 2 13.6 and 13.7.3); and `BakedMotion`, a motion made in the animation lab played back: its path (points evenly spaced along it, a Catmull-Rom curve through them) and its timing (how far along at evenly spaced moments) kept apart
- **`//projects/scratchpadd/buttons`**:
  - Buttons on a touch screen, worked by touch or by the pad, drawn on a `Canvas`: a `Buttons::Panel` of them, each with a place, words or an icon, usable or dimmed (and its own face colour if it should stand out)
  - a touch finds the button under it
  - the D-pad moves a focus to the nearest usable button that way (preferring those within 45 degrees of it: on a staggered keyboard, right goes along the row)
  - a pressed button glows a moment (a see-through white over its inside, in and out over a quarter of a second, on the caller's clock: `press(id, now)`, `setTime`, `pressing`), with a message in a band when it has something to say
  - a toggle that's on (`Button::on`) keeps an outline in the highlight colour, which means chosen or on, never just touched
  - raised by default (`Style::bevel`, `Bevel::Raised`): the top and left edge a little lighter than the edge colour, the bottom and right the face darkened, and a dark drop (`Style::drop`, `dropPixels`, 2) under the face; pressed, it sinks a pixel and the two edges swap. All of it inside the button's area, in whole pixels (crisp at 1x on a DS), so touches and `areas()` don't change; `Bevel::Flat` is the old face and edge all round. `Panel::faceOf` says where the face is, for drawing over it
  - `areas()` says what it draws on. With Input's menu roles the same menus work on every pad. Cosmic Hex's board buttons, title and pause menus and setup are built on it
- **`//projects/scratchpadd/canvas`**: A picture drawn in pixels by the CPU, for a screen with no 3D of its own, such as a console's bottom screen (from Cosmic Hex): rectangles, outlines, words in the overlay's font (centred by the letters' own pixels), sprites blended over by their alpha, and `Canvas::over` to draw on another picture's pixels without copying them
  - **Its pixels are the platform's screen pixels** (`Pixel.hpp`: `ScreenPixel`): on a DS its own 16 bits (`Pixel16`: five bits each of red, green and blue, red lowest, bit 15 opaque, as its bitmaps and textures hold them), half the memory of 32; elsewhere 32-bit colours (`Scene::Colour`), as before. Drawing takes colours either way; a 16-bit pixel is read as a colour (`toColour`: five bits to eight, so read and written again it's the same pixel), mixed and written back (`toPixel16`: each channel's top five bits, opaque from half alpha). `BasicCanvas` draws in either kind on any platform (the 16-bit tests run on a Mac)
  - **Sprites in either kind:** a 32-bit sprite blends by its alpha, its edges smooth; a 16-bit one (a picture drawn ahead in the screen's own pixels, half the memory) is there or not at each pixel, and dimmed by an opacity as a whole. `pixelsOf` and `coloursOf` convert a picture
- **`//projects/scratchpadd/console_screens`**: The calls an app makes that differ between the DS and the 3DS (from Cosmic Hex): `Graphics` (their graphics set up), `openStage` (the top screen's Display), `keepRunning()`, `waitForTheRefresh()`, and `BottomScreen`, which puts a picture on the bottom screen (the DS's 16-bit bitmap: a picture in its own 16 bits copied as it is, its rows two pixels a word, or 32-bit colours made 16 bits on the way; the 3DS's framebuffer) and says where it's touched. Header only: the consoles' Makefiles build it (add `scratchpadd/console_screens` to the app's sources in its BUILD)
  - **On a desktop** (`:desktop`, `DesktopScreens.hpp`, the Mac for now): the same calls show both screens in one window, the mouse on the touch screen the stylus and the keyboard laid onto the pad, so a console app runs on a Mac with nothing of its own changed but where it opens its stage (Cosmic Hex's desktop app). The stage is drawn hidden and read back after each frame (`Desktop::readFrame`); each screen is a texture sampled nearest-neighbour (`Desktop::sampleNearest`) at a whole-number scale
  - **Recording** (`:frame_recorder`, `FrameRecorder.hpp`): what a window draws as numbered PNGs in a folder (made if it isn't there), ten a second or at another interval, compressed and written on a thread of its own. None's lost to lateness: a picture drawn late is kept for each frame it's late for, so a recording lasts as long as what it's of. Each is written straight to its place, not synced or put there after as a save is. A disk that can't keep up leaves pictures out (the one before in their place), never holding up the app; a write that fails ends the recording, said once by its file's name, with no half of it left. It knows nothing of screens or consoles
  - **The layout** (`:screen_layout`, `ScreenLayout.hpp`, plain arithmetic tested without a window): one screen big and the other small beside or under it with a Swap button (the two centred along the big one's side), or both side by side, at the largest whole-number scale that fits, centred in a border; what a press does (swap, or touch the touch screen at its pixel). Only the person changes it: the button, a click on the small touch screen, X (swap), V (side by side) and C (hide the small one)
  - **The small screen's size** (`SmallSize`): half the big one's scale (the default), the same, or a whole number of points to a console pixel; never bigger than the big one. `smallSizeNamed` reads "half", "same" or "1" to "8"
  - **Remembered between runs** (`Window::remember`, a file in the app's files folder, and `remembered(window)` to open as it was): which layout and the UI size once one's chosen (`layout desktop`, `ui-size 1`), the two screens' layout, the small screen's size and the window's size and place, as lines of words (`RememberedWindow.hpp`: `big top`, `small-scale half`, `size 1144,496`, ...), kept when the window closes; a line not understood leaves its setting as it was, and a place on no screen is ignored. A recording keeps nothing
  - **The app's own layout** (`Window::layout` `WindowLayout::Desktop`, `DockLayout.hpp` and `DockedWindow`): the stage is the window itself, drawn at its own size, and the touch screen a panel docked down its right edge at the UI size (`Window::uiSize`, 1 or 2 points a pixel; none chosen, by the screen it opens on: `uiSizeFor`, 2 where its work area is at least 2400 x 1300 points, a new window then `newWindowSize(2)`, 2304 x 1240; a recording's 1), drawn into the stage's own frame (`endStageFrame`, before it ends: a texture on a quad in a view, with the dock's ground behind it). Which panels the dock holds and in what order is the `DockPlan` alone (the touch screen first, then any the app presents beside it: `presentPanel`, `docksPanels`), so they can be rearranged without touching the drawing or the mouse. The app asks `stageArea` each frame where its stage goes: its size in its own units (the board's points over the UI size), the scale, and the view its 3D goes in (a console's: its whole screen at its size). Below 1100 x 700 points the dock folds: the board takes the whole window and a Panels tab at its top right opens the panels over its edge, under what the app draws in that corner itself (`Window::cornerKept`, in its units: `DockPlan::cornerKept`). The mouse on the panel is the stylus; elsewhere it's the app's (`pointer`, in the board's units, with the wheel's scroll; none while recording, its window hidden). While the app wants its touch screen read (`touchOverStage`: Cosmic Hex's results) it goes over the board's middle at the UI size instead of the dock, where it fits there (`DockPlan::touchOverBoard`); the app dims its board itself. Recording reads the window's frames back at its size in points. A panel's texture is sent between the stage's frames (a texture replaced mid-frame waits on Metal for the frame, which waits for it)
  - **Recorded as shown or stacked** (`Window::recordAs`): the window's frames, or the two screens stacked as a 3DS has them (the touch screen centred under the top one, each console pixel two of the frame's)
  - `Window::record` writes the window's frames instead, drawn hidden and read back
- **`//projects/scratchpadd/banner`**: A moment's message across the middle of a screen (`Banner`): a band fading in and out, its words sweeping in, holding and sweeping out, timed by Motion; several messages in turn on one band (slides), one of which can wait until what it asks for is done (`release()`: a prompt held still, `waiting()`; `then()` adds one to a banner still showing, `hurry()` skips to it); `Banner::draw` on an overlay, just above its middle or where the style's `top` says, its words cut at the screen's sides; `remaining(now)` for what waits on it. Cosmic Hex's turn banners
- **`//projects/scratchpadd/picture_slot`**:
  - A texture kept for pictures that come and go (`PictureSlot`): a close-up drawn sharp when shown, into the same texture each time (`Renderer::replace`), only when it isn't there already
  - for the DS, which never gives texture memory back. It can draw a picture a band of rows at a time, each band sent as it's done (`Renderer::replace`'s first row; `TextureRecipe::draw`'s `Rows`), so a big picture never has to be in memory whole: a DS draws a 128-pixel close-up 16 rows at a time
  - elsewhere the band is the whole picture. Its blank texture is made with no buffer (`Renderer::load` of an image with no pixels)
- **`//projects/scratchpadd/effects`**: Small effects on a 3D board, with no allocation once made and nothing drawn by themselves (an app draws what they say with its renderer):
  - **`ParticlePool`**: a fixed number of particles reused through a free list (Nystrom, *Game Programming Patterns* ch. 19, Object Pool), each live one moved on once a frame by its own `update` (ch. 10, Update Method), let go when it says it's done; full, `spawn()` gives nothing and the effect has fewer. Spawning, updating and letting go never allocate (`ParticlePool_test` counts the heap's allocations)
  - **`Puffs`**: puffs of dust made of motes in a pool: a burst thrown out low and evenly round where something touched a table (each puff a little turned), slowing as the air takes them (the drag's exact path, so the same at any frame rate), swelling and thinning, gone within its life; `PuffLook` says how many, how fast, how long and how big. The same puff is the same every time (no randomness)
  - **`ShadowBlob`**: soft round shadows under what stands or flies over a table (a blob shadow, Gregory, *Game Engine Architecture* 4th ed. vol. 2, 12.5, contact shadows): `SoftDisc`, a disc solid in the middle and clear at its rim (vertex alphas, drawn translucent), and `shadowUnder`, where it lies (right under the thing, a hair above the table) and how dark, wider and fainter the higher the thing, none past a height. The same disc turned to the camera (`facing`) draws a mote of dust. Cosmic Hex's desktop board (its dice's and ships' dust, its pieces' shadows) and its 3DS's (a ship's dust, the shadows) use it; a DS's program has it only in Cosmic Hex's measuring build (the consoles' Makefile builds stage it: `:sources`)
- **`//projects/scratchpadd/still_frames`**: When a screen can hold its last frame (`StillFrames`): never while anything moves or changes, and one frame more after a move, so no animation leaves a trace; the DS's 3D hardware redraws its last frame by itself, leaving the CPU to other work
- **`//projects/scratchpadd/on_screen_keyboard`**: Typing a short text on a touch screen or with a pad (`OnScreenKeyboard`): a field above QWERTY keys on the Buttons library; a touch types, the D-pad moves, Confirm types the focused key, Back deletes, Done (Start) finishes; the first letter a capital, Shift for the next; a most length; with digits (`Keys::WithDigits`: a row of digits above the letters and a dot beside Space) for a code or an address.
- **`//projects/scratchpadd/owner_name`**:
  - The name the device's owner gave it (`OwnerName::get()`), for an app to greet them or show as theirs: a DS's nickname (its firmware settings), a 3DS's user name (the config block 0x000A0000, through `cfgu`), a Mac's or Linux's account full name, first word (else the login name), Windows' user name
  - empty when there's none. Plain ASCII
  - other letters '?' (the consoles' font)
- **`//projects/scratchpadd/startup_splash`**:
  - Words (and a small mark of two hexagons) shown while an app's start runs: `StartupSplash::run(work)` fades them in from black, holds them while `work` runs (at least `leastSeconds`), and fades them out, returning with the screens black for the app's first screen to fade in. On the DS the fade is the screens' hardware brightness, stepped by the refresh interrupt, so it's smooth while the work runs
  - elsewhere it's drawn a frame at a time before and after the work. `Fade.hpp`'s `brightnessAt` is the fade's ramp. `StartupSplash::darkenScreens()`, first in an app's `main`, keeps both screens black while the app sets up its screens (on a DS hardware showed a strip of leftover memory for a few frames otherwise)
  - `run` brings them back. `ConsoleScreens::BottomScreen` clears its bitmap memory before showing it, for the same reason
- **`//projects/scratchpadd/utilities`**: Logging, `GameClock` (a game's own time, apart from real time: it pauses, runs at a rate, and skips ahead), `AppInfo` (the app's name, title, build and platform, given by its build: a console app's devkitPro build defines its name and title, elsewhere it's the executable's), `Timer`, `EventTimer` and helpers like `VariantHandler`
- **`//projects/scratchpadd/scene`**: The scene layer's API (`Scene.hpp`): types, meshes made in code, the overlay
- **`//projects/scratchpadd/scene/desktop`**: What desktop and web apps depend on (`:desktop`: the backend the build picks, `:backend` the flag), and what those backends share (`:window`): `Display` (a GLFW window, keyboard and mouse; on the web, the page's canvas), the desktop extras' API (`Desktop.hpp`), the checks a picture passes before it's a texture (`TextureChecks.hpp`), what each would otherwise work out for itself (`:backend_logic`, which needs no window; `Loaded.hpp`: what's loaded, by its handle, and what's known of a mesh; `View.hpp`: a camera's view of a part of the screen; `FrameDraws.hpp`: where a frame's draws go and what they come to; `FrameUniforms.hpp`: the lights, fog and camera as Metal's and Vulkan's shaders read them) and the overlay's text (`overlay_text`)
- **`//projects/scratchpadd/scene/gl`**: The OpenGL 3.3 backend (`:gl`: the renderer and its context in a GLFW window), and `:renderer`, the renderer and extras it shares with the WebGL 2 backend
- **`//projects/scratchpadd/scene/webgl`**: The WebGL 2 backend, for the web: `gl:renderer` with a WebGL 2 context on the page's canvas, and the web's `Display`; `:smoke` draws a frame with it alone
- **`//projects/scratchpadd/scene/metal`**: The Metal backend (Macs): the renderer, the extras, its layer in the window, and GLSL translated to Metal's shading language (`:glsl_to_msl`)
- **`//projects/scratchpadd/scene/vulkan`**: The Vulkan backend (`backend=vulkan`): the renderer, the extras, its surface and swapchain in the window, and the device (`Vulkan.hpp`, for debug_ui's ImGui)
- **`//projects/scratchpadd/scene/spirv`**: GLSL compiled to SPIR-V (glslang), with an OpenGL shader's loose uniforms found (SPIRV-Cross), for the Metal and Vulkan backends
- **`//projects/scratchpadd/scene/3ds`**: Its 3DS backend (citro3d): the renderer, `Display` (the top screen, in stereo), and its shaders; sources for 3DS apps' Makefile builds
- **`//projects/scratchpadd/scene/overlay_text`**: The overlay's fonts (`Font.hpp`: Silkscreen on the DS, Orbitron on the 3DS, its desktop copy elsewhere), measured and laid out, and the overlay as the backends draw it (`OverlayText.hpp`)
- **`//projects/scratchpadd/scene/ds`**: Its DS backend (libnds' GX): the renderer, `Display` (the top screen), and display lists; sources for DS apps' Makefile builds (`sources`), and the display lists built for tests
- **`//projects/scratchpadd/debug_ui`**: Dear ImGui on a `Display` (`DebugUi.hpp`), the theme (`Theme.hpp`), control panels, and `DisplayPadd`
- **`//projects/scratchpadd/audio`**: `:audio` (`AudioPadd`), `:audio_messages` (what padds send it), `:audio_core` (the engine and instruments, also built for the 3DS), `:audio_device` (playback through the sound device)
- **`//projects/scratchpadd/3ds/demo`, `//projects/scratchpadd/ds/demo`**: Padds on a Nintendo 3DS (AudioPadd through its DSP) and DS (on its hardware channels)
- **`//projects/scratchpadd/handheld_controls`**: Every padd's controls on a DS's or 3DS's text screen, as tabs: `ControlTabs` (shared, tested on desktops, its input from the pad) and `ConsolePanel.hpp` (printing on the console)
- **`//projects/scratchpadd/app_ended`**: What a DS or 3DS app shows once it has ended (`AppEnded::show()` at the end of `main`): on a DS, both screens cleared, "<title> has ended." (its title from `AppInfo`) (or the app's own message) and what a button does, then a button switches the DS off (or, asked for with `Leaving::BackToMenu`, goes back to the menu that started it, where that menu left calico a way back: an R4's loader leaves one that hangs, so it isn't the default). Without it a DS app left its last frame on the screens. Nothing on a 3DS, which returns to the HOME Menu. Its text (`EndedText.hpp`) is tested on desktops
- **`//projects/scratchpadd/debug_log`**: An app's log (`Session`): a file in the app's log folder on every platform (a storage source, written by `StoragePadd`), and besides, the terminal on desktops and Wi-Fi from a 3DS; a debug build's last words when an error stops the app (`LastWords`: why, the heap and the stacks, logged and on a DS shown on its screen); and the plain log buffer and server under it (`:log_server`)
- **`//projects/scratchpadd/storage`**: An app's storage: its folders on each platform (`Folders`), whole files saved and loaded (`Files.hpp`), files that grow written in batches (`AppendFile`), and `:storage_padd`'s `StoragePadd`, which does the writing when nothing else has work
- **`//projects/scratchpadd/network`**: An app's networking: sockets the same everywhere (POSIX, Winsock, the 3DS's soc), the I/O loop that runs services (`Loop`; `StreamService`, text out to whoever connects; `LineService`, lines both ways), and `:network_padd`'s `NetworkPadd` (runs the services registered with it) `RemoteControlsPadd` (an app's controls from another device, port 5006) and `BridgePadd` (chosen messages between devices, with seats and a join code, port 5007)
- **`//projects/scratchpadd/remote_controls`**: A console's controls on the Mac: connects to an app's `RemoteControlsPadd` and shows them in the Controls window
- **`//projects/scratchpadd/input`**: The controller on every platform (`Gamepad.hpp`, `Reader.hpp`), the keyboard as a pad, and `:game_padd` (`GamePadd`, publishing it as shared state); `:show_pad` prints it as it's read; `:web_input`, the page's input on the web (`WebSnapshot.hpp`)
- **`//projects/scratchpadd/handheld`**: What those two demos share (`HandheldDemo.hpp`), and the files the DS demo carries (`:demo_files`)
- **`//projects/scratchpadd/audio/wav_reader`**: Reads and writes WAV files (8- and 16-bit PCM, IMA-ADPCM) with integers only, for the DS (`WavReader.hpp`)
- **`//projects/scratchpadd/ds/platform`**: What ScratchPadd needs on the DS that devkitPro lacks: `std::atomic`'s functions and a clock
- **`//projects/scratchpadd/audio/made_sounds_pcm16`**: The sounds made in code, rendered when the program is built, as 16-bit samples (`MadeSoundsPcm16.hpp`)
- **`//projects/scratchpadd/audio/sound_files`**: A person's own sound files made into what each platform plays, on the build machine: a WAV of any kind read as one channel (`Recording.hpp`: 8 to 32 bits, float, any rate, many channels) and resampled, a MIDI file as a tune with how many of its notes ring at once (`TuneFile.hpp`), a folder's files matched to a project's names, or what's wrong said in words (`SoundFolder.hpp`), and C++ written to compile them in (`CppSource.hpp`). No file is trusted: sizes that lie are caught. `sound_pack` (`sound_pack.bzl`) is the build's rule: a project gives it its files and a program of its own with the names and limits ([Cosmic Hex's](../cosmic_hex/sounds/README.md))
- **`//projects/scratchpadd/midi_input`**: `MidiInputPadd` (MIDI keyboards and controllers, desktops and the web, through its platform's `MidiPorts`) and `:midi_input_messages`
- **`//projects/scratchpadd/texture_recipe`**: Textures drawn on the device from SVG drawings: the build turns a drawing into a recipe of filled outlines (`texture_recipe()` in `texture_recipe.bzl`), and `TextureRecipe::draw` draws it into pixels at any size, in RGBA or a palette of its own (closest colours merged, loudly, when they don't fit), with integers only, or just a band of its rows (RGBA, each pixel as the whole picture has it): see [`texture_recipe`](texture_recipe/README.md)
- **`//projects/scratchpadd/utilities` (`FrameProfile.hpp`)**: `FrameProfile` (Gregory 10.8's in-game profiling): named sections of each frame timed, and once a second a line of frames a second and each section's average and worst milliseconds. Cosmic Hex's -watch builds show it on the top screen
- **`//projects/scratchpadd/frame_arena`**:
  - `FrameArena` (Gregory 6.2.1's single-frame allocator): a block handed out by moving a pointer, given back all at once with `reset()`
  - a thread allocates from it while an `InFrameArena` lives (through the counting allocator), and `OutOfFrameArena` keeps what must outlive the frame on the heap. A frame inside another is part of the outer one, whichever arena it names. Header-only, no dependencies. GameBots' search uses it: on a 3DS, the bots' allocations fell from 59,000 a second to about 40, and they play about 2.4 times as many simulated games in the same time
- **`//projects/scratchpadd/memory_stats`**: `:counting_allocator`, which replaces the global new and delete so `MemoryStats` counts allocations (opt-in: link it; without it nothing is counted), and holds code to a heap budget (`MemoryStats::HeapBudget`, for tests: while one is alive, allocating past its bytes fails with `std::bad_alloc`, as on a console out of memory; frees give back); sources for console builds
- **`//projects/scratchpadd/title_scene`**:
  - A game's title screen in 3D (`TitleScene.hpp`): its title in blocky letters (stb_easy_font's strokes as boxes, outlined), a model turning on its pedestal behind it, and a starfield turning slowly, drawn within a frame the game begins, so it can be shown at the start and again later
  - sources for console builds (`sources`, with `stb_easy_font.h`). Cosmic Hex's consoles use it with their rocket
- **`//projects/scratchpadd/demo`**: The demo app, and `:web` (`:web-wasm`, the files a page loads), the demo on the web ([On the web](#on-the-web))

## Building and Testing

```bash
bazel build //projects/scratchpadd/...
bazel test //projects/scratchpadd/...
python3 tools/clang_format/format.py --all           # format the repo's C++ (see the top-level README)
```

Each test file is named after what it tests, as `<Source>_test.cpp` (see the top-level README's [Code conventions](../../README.md#code-conventions)).

- **`basis:Examples_test`**: The examples in this README
- **`basis:Base_test`**: Padd names, and a system starting and stopping
- **`basis:Runs_test`, `basis:RunsUnthreaded_test`**: The same test built with threads and without (`SCRATCHPADD_NO_THREADS`): `Runs::Urgently`, `Steadily` and `WhenIdle` exist only with threads, a padd that doesn't override `runs()` gets a thread of its own with threads and runs on `start()`'s thread without, and each padd's thread has the priority its `Runs` asks for
- **`basis:Driven_test`, `basis:DrivenUnthreaded_test`**: A system driven by its platform's loop (`startWorkers()`, `pass()`, `shutdown()`), with threads and without: a job that queues itself running once a pass, main-thread padds drained in list order, a padd on a thread of its own answering a main-thread one, joined by `shutdown()`, and a padd that finishes its messages handling those sent as the others finish
- **`basis:Threading_test`**: Padds run on the right threads; shutdown order; stopping from any thread, including inside a padd; idle padds don't spin; work wakes a padd promptly, stopping is prompt, and a slow `repeat()` builds no backlog, each checked against the clock with three tries (`utilities:timing_checks`; see `EventTimer_test`); concurrent senders lose nothing
- **`basis:SharedState_test`**: Shared state: a default value at version 0 before anything's published, readers getting the newest with its version and time (on background and main-thread padds), each type and name its own, one publisher each, no half-written value seen while publishing and reading at once on two threads, and calls only on the padd's own thread
- **`input:Input_test`, `input:GamePadd_test`, `input:WebSnapshot_test`**: The controller, and the web's input: see [`input`](input/README.md#tools-and-tests)
- **`app_ended:EndedText_test`**: What an ended handheld app shows: the title, "has ended." or the app's message, and what a button does, wrapped at spaces to the screen's width
- **`device_profile:DeviceProfile_test`, `device_profile:DeviceProfilePadd_test`**: The device profile, built in and adjusted: see [`device_profile`](device_profile/README.md#tests)
- **`debug_log:Session_test`, `debug_log:LogBuffer_test`, `debug_log:LogServer_test`**: The log in a file, kept, and served: see [`debug_log`](debug_log/README.md#parts)
- **`storage:Folders_test`, `storage:Files_test`, `storage:AppendFile_test`, `storage:StoragePadd_test`, `storage:StoragePaddUnthreaded_test`**: Folders, whole-file saves, files written in batches, and StoragePadd: see [`storage`](storage/README.md#parts)
- **`network:Loop_test`, `network:Bridge_test`, `network:RemoteControls_test`, `messages:ControlsText_test`**: The network loop's services on localhost, remote controls in a running system, and control messages as text: see [`network`](network/README.md#parts)
- **`basis:AboutPadd_test`, `utilities:AppInfo_test`**: The About tab's facts and each padd's way of running; an app named after its executable without a build's defines
- **`basis:ActivityPadd_test`**: A padd's busy and wait graphs appearing once it works, its busy share between 0 and 100%, a 0 added in a second it's idle, and messages a second, one value a second. Also ran 10 times under ThreadSanitizer
- **`memory_stats:MemoryStats_test`**: With the counting allocator linked: nothing counted with nobody reading; allocations put down to the slot marked on the thread, another thread's to its own; frees bringing in-use down and the padd's peak kept; a frame arena's frame, and one inside another part of the outer one; the heap's own figures on macOS and Linux; a heap budget failing an allocation past it (the nothrow kind too) and taking frees back. Also ran 10 times under ThreadSanitizer
- **`memory_stats:ActivityPaddMemory_test`**: ActivityPadd with the counting allocator: allocations a second in all and a padd's own graph appearing once it allocates in a job; the heap in use. Also ran 10 times under ThreadSanitizer
- **`memory_stats:WorkQueueMemory_test`, `memory_stats:WorkQueueMemoryUnthreaded_test`**: What a padd's work queue allocates, with threads and without: nothing on a pass with no work; one block of a job's size for a job a pass or a `repeat()`; and the room a burst of 1,000 jobs took given back
- **`basis:StackDepth_test`**: A painted stack read back: nothing used when freshly painted, the deepest word written is the depth, the far end written is all of it; off a DS nothing is painted
- **`basis:MessageStats_test`**:
  - Nothing counted until someone reads
  - a broadcast reaching two padds as one message and two jobs, the replies, `sendTo`, each type's size and copyability, each padd's handled count and deepest queue
  - two readers each keeping their own counts, and counting stopping with the last
  - `repeat()` and pushed jobs counted and timed
  - `MessageStatsPadd` turning counting on by being listed, its tables, its switch (as a panel would send it), and busy types marked as stream or pooling candidates. Also ran 10 times under ThreadSanitizer
- **`messages:Messages_test`**:
  - App-defined messages: contents intact, not echoed to the sender, each type to its handler, padds without a handler never queued, `sendIncludeSender()`, one shared object per message, `name()` called once rather than per message, type names worked out once per type, handlers started and stopped while running (including a handler removing or replacing itself, queued messages of a removed type dropped, and senders racing handler changes)
  - `sendTo` (only the named padd, by class and by name, to itself, in order, refused for a missing padd, an empty address or an unhandled type, and four padds sending to one at once from their own threads losing nothing, each in order and with the right sender)
  - the sender (a reply to it, `reply()` reaching only senders that handle the answer, and no sender for a message from outside)
  - broadcasts nobody handles noted once per type
  - and, when it compiles, that code outside a padd can't call into one
- **`messages:Controls_test`**:
  - The control round trip: requests answered to the panel that asked (all padds, or one sent the request), changes sent straight to their owner and every panel told, unknown padds refused, range clamping, rejected changes, `controlChanged()` (with each change's value before) and `control<C>()`, and a running padd's controls refused from another thread
  - and an owner's own changes: `setControl()` (by the same rules, telling panels), `addControl()`, `removeControl()` (the last removal empties the panel), and a padd without controls adding one
  - a panel seeing its own changes
  - `Info` controls shown but changed only by their padd
  - a `Graph` keeping its latest values, sent to every panel, a panel's change refused, `addToGraph` on a control that isn't a graph refused
- **`audio:EngineMemory_test`**: What the engine keeps for a sound, by the counting allocator: a float for each frame of each of its own channels, made in code or from a file, more than two mixed down to two
- **`audio:AudioCore_test`**: The audio core, through `OfflineOutput`: the queues (including two threads at once), exact samples, a sound of one channel heard as its samples twice over are, voices adding up, volumes, balance, pitch, loops, stops and volume changes ramping, the limiter holding sounds that add up past full scale to it and then recovering, finished voices reported once, unloading a sound while it plays, the voice limit (refusing, and stealing the quietest or oldest, never music), files resampled from another rate and channel count, missing files, music streamed frame for frame and looping without a gap, music running dry counted, settings and volumes that aren't numbers refused, nothing piling up with no sound output, mixing allocating nothing (and that an allocation there would be counted), and how long a second of 32 voices takes to mix
- **`audio/wav_reader:WavReader_test`**: WAV files as written read back: 16-bit stereo, 8-bit (signed, as the DS plays it), IMA-ADPCM close to the original at under two thirds of 16-bit's size, other chunks skipped, lengths past the file's end taken as its end, files cut or corrupted at each byte read or refused, and what it can't read refused with why
- **`handheld_controls:GraphPlot_test`**: Graph pixels: bars from the bottom with gaps, a line joining each value to the next, spacing by the graph's length, the newest values when there are more than columns, the scale fitted without a range, nothing outside the box
- **`handheld_controls:ControlTabs_test`**:
  - The handheld panel without a handheld: a tab per padd with controls (updated in place, removed when empty), L/R and up/down choosing tabs and controls (each tab keeps its row), stepping numbers through their ranges, integers, strings through their allowed values and booleans, A toggling, free text left alone, each change sent to its padd
  - the layout (tabs with the chosen one bracketed and highlighted, values right-aligned, help at the bottom, nothing wider than the screen), taps choosing tabs and rows (a held stylus is one touch), a tap toggling a boolean, swipes stepping numbers and allowed strings a step a column (an integer's range in twentieths) and back, and not booleans, SELECT hiding and showing it, redrawing only on changes, and scrolling the list and the tabs to keep the chosen one on screen
  - information too long for its row wrapped onto the rows below, chosen and tapped as one, and scrolled into view whole
  - a graph described as its latest value and a sparkline
  - with pixel graphs, rows left for each graph and their areas (cut at the list's bottom)
  - `openOn` choosing a tab now or when it arrives
- **`handheld:DemoFiles_test`**: The DS demo's files read back as the DS reads them: each WAV in its format, and the MIDI tune with all its notes
- **`audio/made_sounds_pcm16:MadeSoundsPcm16_test`**: The sounds rendered at build time are the sounds made in code, to within one 16-bit step
- **`audio/sound_files:Recording_test`, `TuneFile_test`, `SoundFolder_test`**: WAV files of every kind made in code and read back (their length, pitch and loudness kept at another rate, nothing above what the new rate holds folded down), MIDI files' notes, tempos and a rest at the end; headers that lie, and each byte of a file cut or changed, answered with why and never a crash; and a folder's names, with the nearest offered for one that's wrong
- **`audio:MadeSounds_test`**: Sounds made in code: their lengths at two rates, peaking at 0.9, starting and ending without a click, and the same every time; the loops joining end to start with no bigger a step than within them; each made by its name; a game's sound the same made at 48 kHz as at 12 kHz (or at a 3DS's mixer's rate, one a DS doesn't carry); each drop, glass ring, pluck, stone and bell of the longer ones heard; a die's knock short, and brighter the harder the hit, on felt and on wood; the game's dice on a felt tray, duller than on the wooden table
- **`audio:Midi_test`**: MIDI: events' bytes (made, and read from a port's bytes), MIDI files read with their times in frames, the built-in instrument (pitch by key, notes held or dying away, sustain pedal, pitch bend, volume and pan, drums, all-sound-off without a click, taking over notes when full), a SoundFont made in code played in tune, either instrument and the engine playing without allocating, sequences on time, looping until stopped, one at a time, choosing the instrument, and how long a second of 32 notes takes
- **`audio:ControlPreview_test`**: What each of AudioPadd's controls plays when a panel changes it (a note for master and sounds, a chord for music and for unmuting, nothing for muting or other controls), and previews spaced at least 0.3 s apart
- **`audio:AudioPadd_test`**: AudioPadd in a running system: answers to loading and playing, `VoiceFinished` to the padd that played, failures answered with why, padds that don't listen for answers, 16-bit samples (`LoadSoundPcm16`), the volume controls and mute, a panel's changes heard (each volume, unmuting but not muting, nothing with `previews` off), stopping one voice, a tag's, music or everything, four padds asking at once while the audio thread mixes, MIDI files and events, `StopMusic` stopping MIDI, and loading SoundFonts
- **`audio:HardwareChannelsAudioPadd_test`**: The DS's AudioPadd on the Mac, its channels a recording: a sound on a channel at its rate times its pitch, volume and pan; with all sixteen busy, the one that matters least gives way, or the new one is refused and told why; a tag's sounds stopped together; music never taken over; the instrument loaded only once a note plays
- **`audio:HardwareChannelsPlayer_test`**: What that AudioPadd does with each message, on a clock of the test's own: a voice ending at its length, a sequence's notes at their times, a tag's sounds fading out and their channels freed, the softest sound still heard, the music's notes giving way, a sound fading out before any other, and the recording mixed down
- **`midi_input:MidiPortsWeb_test`**: MidiInputPadd with the web's port, on a desktop: a message from the page reaching listeners as `MidiInput` and the instrument, one that isn't a channel message dropped, none once the padd has finished, and a port closing only once a message being handed to it has been
- **`midi_input:MidiInputPadd_test`**:
  - With a virtual MIDI port as the keyboard (and `portFilter()` listening to it alone): a note reaching listeners with its port and playing on AudioPadd's instrument, `playThrough` off, and a keyboard unplugged (skipped without a MIDI system, as in Linux containers). Windows' MIDI has no virtual ports, so there the keyboard is a loopback pair made with [Windows MIDI Services](https://aka.ms/midi)' console (`midi loopback create`), and unplugging it removes the pair
  - it skips without those tools. Under ThreadSanitizer it uses `tests/tsan_suppressions.txt`, which hides races TSan reports inside RtMidi's Core MIDI callback because it can't see Core MIDI's own ordering
- **`debug_ui:Theme_test`**: The compiled-in fonts are TrueType fonts; the theme sets the text and title fonts (different ones), the spacing, and the dark and light palettes
- **`debug_ui:DebugUi_test`**: ImGui drawn over its own window's frames, and let go of, with another window opened since and drawn in between, with the build's desktop backend. Tagged `display`
- **`debug_ui:ImGuiPools_test`**: ImGui on Metal leaving nothing autoreleased for its caller's pool (as `scene/metal:AutoreleasePools_test`, below): started, a few frames, and let go of. Only in builds with Metal, tagged `display`
- **`debug_ui:ControlPanels_test`**:
  - A window's controls: a tab per padd in the order they first answered, updated in place, removed when the padd has no controls left
  - tabs labelled without "Padd"
  - the window opening at the bottom left or where told
  - every kind of control, graphs as lines and bars, drawn in a headless ImGui frame without changing anything
- **`scene:Scene_test`, `Scene_fixed_point_test`**:
  - Transforms (turns, moves and scales, composed in order), long vectors' lengths and directions, boxes facing outward with each face wound counter-clockwise, the overlay's rectangles and lines as triangles and its text kept as given, at most four lights, a mesh's bounding sphere, the frustum keeping what's in or partly in view and culling what's past each side, behind the eye or beyond the far plane (scaled, at other aspects, widened)
  - and quads and strips: a box's faces as 6 quads, a curved surface as strips (each triangle once, the same runs every time), runs keeping to one alpha, a concave pair left as triangles, and desktops getting the same triangles back
  - text wrapped at the spaces to a width (kept newlines, long words broken). The second builds it all with `Scalar` as the DS has it (Q16.16)
- **`console_screens:DockLayout_test`**: The app's own layout: the board beside the dock, a panel at UI size 2, several panels stacked as the plan lists them, a small window folding the dock behind a tab and opening it under the tab, a press finding its panel, the touch screen over the board (in the dock still where the board's too small, over the window's middle folded), the UI size by the screen and a new window's size at it, the UI size's names
- **`console_screens:FrameRecorder_test`**: A recording's frames, in the test's own time: exactly 601 in a minute from an app that's always a little late, the interval as it's told, a stall as long as it was, a night asleep not filled, each picture's width and height scaled on their own (125% and 150%, and one of each), its folder made, one it can't write in said once, a full disk ending it at the frame that doesn't fit, nothing written but its frames, and pictures left out but no frames when the disk's slow
- **`console_screens:OpenStage_test`**: The desktop's window when it can't open, in either layout: why is said, no stage is left, and `keepRunning` says to stop. Macs only; GLFW is asked for a platform a Mac hasn't got, so it needs no display
- **`console_screens:RememberedWindow_test`**: What the window keeps between runs (the layout and UI size too, the UI size only once chosen): kept and read back the same, lines edited by hand (any order, Windows' line ends), and what isn't understood left as it was
- **`console_screens:ScreenLayout_test`**: The desktop's one window: the largest whole-number scale that fits a window (and resized), the small screen at half the big one's (or the same, or a few points; never more), its names, each arrangement's rectangles (the touch screen big, side by side, stacked in a tall window, the small one hidden, a tiny window), the mouse's console pixel through the scale, and what a press does (the small touch screen or the button swaps and that press touches nothing until let go; a held touch follows the mouse over the touch screen)
- **`console_screens:ShrunkFrame_test`**: The stage's frame at the console's own size, all of it there at 100% to 300%, 125% and 150% among them, and at a different scale each way, each pixel the average of those under it
- **`scene:LineStack_test`**: Lines stacked down from a top, up to a bottom and around a middle, the gaps between them, and lines of any scales never overlapping
- **`scene/3ds:TextureTiles_test`**: The 3DS's texture order on the Mac: an image's bottom-left pixel first, its top row in the last row of tiles, Morton order inside a tile from its bottom, and every pixel in a place of its own; whole pictures and bands of rows written into a texture with its mipmaps, the same as one made a pixel at a time
- **`scene/3ds:Spares_test`**: The 3DS's textures replaced and used again: taken only once the GPU has finished with them, two enough for one replaced every frame, and freed when a frame goes by without them
- **`scene/desktop:OverlayText_test`**: The overlay's text on desktops: triangles where it was put, within its width and line height
- **`scene/ds:DisplayList_test`, `DisplayList_fixed_point_test`**: The DS's display lists, read back command by command: numbers converted as the DS has them, a box made in code drawn as quads, unlit colours (times the material's) and lit materials, emission and normals, each sent only when it changes, big meshes scaled to fit 4.12, a cooked mesh's strip drawn as given, a list for each alpha, and four commands packed a word
- **`scene/desktop:FrameDraws_test`**: Where a frame's draws go on every desktop backend: a solid mesh in sight to the GPU, one out of sight only counted, see-through ones (by the material, or by the mesh) kept and put farthest first, those as far as each other as they were drawn; meshes and lines counted as the DS would; a line's two ends, one left over making none. No window
- **`scene/desktop:FrameUniforms_test`**: What Metal's and Vulkan's shaders are told of a frame: laid out as they read it, with the scene's lights (their directions a length of 1), its ambient light and fog, and the camera of the view being drawn. No window
- **`scene/desktop:Loaded_test`**: What every desktop backend keeps of what's loaded: found by its handle, nothing for a handle of nothing or of what's been unloaded, the rest keeping their places; a mesh's facts (see-through, double-sided, its cost, its bounds). No window
- **`scene/desktop:View_test`**: A camera's view as every desktop backend has it: where a point is on the screen, in part of it too and on a Retina one, one behind the camera nowhere, depths from the near plane to the far one in either range, what's out of sight as the view's shape changes, a view with no height; a transform and a colour as GLM's. No window
- **`scene/desktop:Renderer_opengl_test`, `Renderer_metal_test`, `Renderer_vulkan_test`**: Each desktop backend (the same test, built with each) drawing into a hidden window, its pixels read back (`Desktop::readPixel`): unlit colours (vertex times material), lighting (ambient plus lights, nothing from behind), translucency blending over what's behind (by the material, or by see-through vertices), fog (and the background fogged), a mesh cooked as quads drawn and counted as the DS would, wireframe, lines (in their own colour whatever mesh was drawn before them, with no picture's or outline's), the overlay over the scene, vertex snapping, `toScreen`, back faces culled unless the material or mesh is double-sided, meshes out of view culled and counted, a nearest-sampled texture's texels staying sharp, textures loaded and unloaded hundreds of times, a picture replaced in the middle of a frame (what was drawn with it keeps the old one, what's drawn after shows the new, whole or a band, drawn small too, with 256 loaded), a picture that isn't whole or doesn't fit its texture refused, the window staying where it is as frames are shown, a whole frame read at once matching its pixels read one at a time, two windows open at once each drawing its own, and what runs after each frame. Metal's runs with its API validation on (`MTL_DEBUG_LAYER`), which stops at a wrong call. Tagged `display`: it needs a display, so the Linux check builds it but doesn't run it
- **`scene/metal:AutoreleasePools_test`**: Everything the Metal backend does (a window, loads, frames with every kind of drawing, a `ShaderPanel`, and all of it let go) leaving nothing autoreleased for its caller's pool, as the Objective-C runtime reports it (`OBJC_DEBUG_MISSING_POOLS`). Macs only, tagged `display`
- **`scene/metal:GlslToMsl_test`**: Every shader of the shader playground translated to Metal's shading language and compiled by Metal; loose uniforms found at the offsets Metal gives them; a GLSL mistake reported. Macs only
- **`scene/spirv:GlslToSpirv_test`**: Every shader of the shader playground compiled to SPIR-V; an OpenGL shader's loose uniforms found at std140's offsets, in the binding asked for; Vulkan GLSL compiled as it is; mistakes reported
- **`scene/vulkan:Replace_test`**: Pictures replaced on Vulkan, whole and a band of rows, between frames and in the middle of one, waiting for nothing: the waits for the GPU, submits and memory allocated are counted, by standing in for Vulkan's functions. Tagged `display`; skipped where there's no Vulkan
- **`scene/vulkan:ShaderPanel_test`**: Every fragment shader of the shader playground, with its vertex shader, made into a `ShaderPanel` the Vulkan device takes, and drawn; a GLSL mistake reported. Needs no window; skipped where there's no Vulkan (it runs on lavapipe in the Linux check)
- **`motion:Motion_test`**: Every curve from 0 to 1, clamped, never going back, slow at the right ends, the in-and-out ones mirrored; a track's value before, during and after it, for a float and a point; a script's steps after and with others; fixed steps catching up, at most so many, owing nothing after a stall
- **`buttons:Buttons_test`**:
  - A touch finds its button, usable or not
  - the D-pad moves to the nearest usable button each way, skipping unusable ones and staying put at an edge, the focus kept across new buttons while its id is there
  - a press's glow in and out, its message until cleared, the glow lightening the button and an on toggle's outline
  - a raised button lit on its top and left and shaded on its bottom and right, its drop under it and nothing outside its area; pressed, it sinks a pixel with its edges swapped, and rises once the press is over
  - faces, the focus's outline and the message's band drawn
- **`canvas:Canvas_test`**: Rectangles fill exactly their pixels and are cut at the edges; words are drawn, centred words about their middle; drawing over another picture changes its pixels; sprites blend by their alpha. In 16 bits: a screen of everything a canvas draws shows on a DS what it did drawn in 32 (fills, outlines, words and triangles exactly, blends within a step of five bits), in half the memory; a 16-bit sprite is there or not at each pixel, and dimmed by its opacity; drawing over another picture's 16-bit pixels
- **`canvas:Pixel_test`**: A colour in 16 bits is the DS's own (`RGB15(r, g, b) | BIT(15)`), each channel its top five bits as the DS's screen took them from 32-bit pictures, opaque from half alpha; every one of the 65,536 pixels goes to a colour and back unchanged, black and white staying so; a colour through 16 bits is within 7 of itself; pictures convert both ways; a screen's pixels are 32 bits off the DS
- **`startup_splash:Fade_test`**: The fade goes from black to as drawn and back, never past either end or back the wrong way
- **`utilities:ThreadPriority_test`**: Each platform's thread priorities, read back with its own call: macOS's quality-of-service classes, Windows' levels, Linux's nice values (raising one refused without privileges)
- **`utilities:Logger_test`**: The log line: time, level and `[name]` in columns, messages starting in the same column, a long name kept whole
- **`texture_recipe:svg_to_recipe_test`, `texture_recipe:TextureRecipe_test`**: SVG drawings converted, and recipes read and drawn: see [`texture_recipe`](texture_recipe/README.md#tests)
- **`utilities:EventTimer_test`**: Repeating and one-shot timers, stopping; a repeat running at the rate asked for (2 ms: 250 ticks in half a second, not the 166 a timer that counted each interval from the last tick gave on macOS), and ticks a slow event ran over skipped; those two timing checks have three tries each (`inOneOfThreeTries`, `utilities:timing_checks`), passing if one meets the bound (a busy machine only makes them late; a timer that drifts misses every time)

## Known Limitations

- **The web** ([On the web](#on-the-web)): no sound out (the audio engine mixes, but nothing plays it), no network, files gone when the page closes, no gamepads (the browser's Gamepad API isn't read), and padds only on the page's thread.
- **Dispatch is a runtime lookup.** Unlike `std::visit`, nothing checks at compile time that a type is handled, since handlers are registered while the program runs (and can change). A broadcast nobody handles is dropped, with a warning the first time for its type; a direct send to a padd without a handler is refused, with an error.
- **The 3DS and DS:** on the DS, AudioPadd reads WAV (PCM and IMA-ADPCM) and MIDI files but not MP3, FLAC or SoundFonts, loads music whole rather than streaming it, times MIDI notes to within 10 ms, plays one instrument (a note at each pitch), and padds of the same priority don't share the CPU (above). Sounds are held fully decoded in memory (fine for effects; stream long pieces with `PlayMusic`), and so is a SoundFont. The built-in instrument is simple, and ignores MIDI's pitch-bend range setting (RPN 0).

## Roadmap

1. **Consoles talking to each other, without a router.** Over Wi-Fi this is done: the [message bridge](network/README.md#the-message-bridge) carries chosen messages between devices, with seats and join codes. DS local wireless (NiFi) is in progress on its own branch, as another transport under the bridge; the 3DS's own (`uds`) comes later.
2. **Messages measured, then faster where it matters.** Today a message is one allocation (shared by its receivers) and a job queued for each receiver under a lock. In steps, each only if the one before shows it's needed:
   - **Memory statistics: done** (Gregory 6.2 and 10.9): `MemoryStats` (basis) counts allocations and the bytes in use, in all and by padd, and the most each padd has had in use (Base marks the thread with the padd while its job runs), while anything reads them, with the counting allocator (`memory_stats:counting_allocator`) linked; and gives the heap's own figures (size, in use, free and in how many pieces) on the DS and 3DS (newlib), macOS and Linux. `ActivityPadd` graphs them. First measured in Cosmic Hex: on a 3DS about 1.1 MB of heap, ScreenPadd about 1,550 allocations a second (26 a frame) and the bots' search about 59,000 a second while thinking; on a DS 765 KB.
   - **Message statistics built into ScratchPadd: done** (see [Controls](#controls): `MessageStats` and `MessageStatsPadd`). Per type: how often it's sent, its size, whether it's trivially copyable, and how many padds receive it. Per padd: time in handlers, the deepest queue and the longest wait. Debug builds log them each minute and mark the types that would suit streams or pooling.
   - **A message benchmark: on a Mac, done; on a DS, to do.** `bazel run -c opt //projects/scratchpadd/basis:message_benchmark` measures a round trip between two padds (send, answer, next), a burst of messages to one padd by payload size (8 bytes to 4 KB, and payloads that allocate: a string, a vector), and a broadcast reaching 1, 4 and 8 padds, each the median of 3 runs. The DS needs its own small app, since the benchmark drives the system from a second thread.
   - **A padd contention benchmark: on a Mac, done; on a DS and 3DS, to do.** How much having many padds costs: `bazel run -c opt //projects/scratchpadd/basis:padd_contention_benchmark` shares the same work (2,000 jobs of 100 µs) among 1 to 32 padds (the speed-up, against what the cores allow), times a padd repeating every 2 ms while 0 to 32 others stay busy (how late its `repeat()` comes: median, 99th percentile and worst, at the default priority and at `Runs::Urgently`), and starts 1 to 64 idle padds (start-up time, resident memory and CPU each). The question it answers is when a device has too many padds: on a Mac, idle padds cost about 20 KB and no CPU each. The consoles need their own small app (as the message benchmark does), where a few cores (the DS one) make it matter most. If padds turn out to cost too much there, light ones could share a thread, as main-thread padds already do.
   - **Pooled message memory**, saving the allocations without changing what a message does.
   - **Streams** for high-rate data (audio blocks, sensor samples, replay frames), alongside messages (every one, in order, any type) and shared state (only the latest). A stream would be a ring of slots for one trivially copyable type, each reader keeping its own place in it (as LMAX's Disruptor does) rather than each slot counting its readers. It needs an explicit rule for when the ring is full, since a sender waiting on a reader that runs `WhenIdle` would never get out on a DS (calico doesn't share time between threads). Streams would also give up the order between messages of different types, and need their memory reserved up front.
(Done: a run on real consoles, a DS Lite and a New 3DS XL, 2026-11-12: every DS and 3DS app ran, and what they found is in their READMEs. And results sent to the Mac, 2026-11-13: the 3DS benchmark and the audio self-test serve their results over Wi-Fi when they finish, read with [`tools/console_log`](../../tools/console_log/README.md), and a debug build of any app its log ([`debug_log`](debug_log/README.md)); a DS Lite can't join a WPA2 network, so DS apps write to the SD card.)
