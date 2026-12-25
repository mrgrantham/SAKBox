# Cosmic Hex

A space board game on the Mac, the 3DS and the DS. The repo's [`CLAUDE.md`](../../CLAUDE.md) applies; this adds what's particular to the game. The [README](README.md) says what every part does, and is long: search it for the part you need.

## Where things are

- `rules/` the game itself, no screens. `handheld/src` the screens' and shows' logic, tested without a console. `handheld/source` the app, built into no test.
- One app runs everywhere: what differs is in `PlatformProfile` first, `#if` second. `desktop/`, `3ds/` and `ds/` only build it.
- `dice/` runs in double (Mac), float (3DS) and 16.16 fixed point (DS). Its tests run in all three: `bazel test //projects/cosmic_hex/dice/...`

## Run it

```sh
bazel run -c opt //projects/cosmic_hex/desktop:cosmic_hex
bazel run //projects/cosmic_hex/ds:cosmic-hex-ds        # melonDS
bazel run //projects/cosmic_hex/3ds:cosmic-hex-3ds      # Azahar
```

- `cosmic-hex-ds-watch` and `cosmic-hex-3ds-watch` play four bots by themselves and show frame costs and memory.
- A console build can take 10 minutes when much has changed.

**Record it on a Mac**, playing itself against a bot with no window shown, ten frames a second at most as PNGs, until it's stopped:

```sh
bazel build -c opt //projects/cosmic_hex/desktop:cosmic_hex
mkdir -p /tmp/frames
bazel-bin/projects/cosmic_hex/desktop/cosmic_hex --size 1440,900 --record /tmp/frames \
    --demo host --code K7QM --people 1 --after 20
```

- Without `--demo` it stays on the title, as nothing clicks. `--after 20` waits for the title: the default 5 seconds can be too early on a busy machine, and the demo then never starts.
- `--layout two-screens --record-as stacked` gives a 3DS's two screens.

## Check it

- **Everything:** `bazel test --jobs=6 //projects/cosmic_hex/...`
- **A change to the shows, the table or the pace of a game:** play many games with no screen, and look for shows cut short, stalls, sounds out of line and cards shown to the wrong player:

  ```sh
  bazel run -c opt //projects/cosmic_hex/handheld:scripted_play -- 200 1 --short
  ```

  again with `--quick`, `--ds`, `--watch` and `--impatient`, then `bazel test --jobs=3 //projects/cosmic_hex/handheld:ScriptedGameLong_test` (tagged `manual`, so `//...` leaves it out).
- **A change to the dice:** `bazel run -c opt //projects/cosmic_hex/dice:dice_fairness -- 20000`, and `dice_fairness_float` and `dice_fairness_flex_point16`.
- **A change to anything drawn:** seen on all three, as fonts, sizes and speed differ. A DS has the least memory and the slowest drawing, so look there first.
- **No change meant** (a refactor): `scripted_play` with the same seeds prints the same before and after.

## Rules

- **On a DS, drawing takes long enough to eat a show's time.** Start a show's clock once what it needs is drawn.
- **Shows over the board take turns** (`GameShows::takeTurn`, `onStage`). A new one joins that, waits for the one before it, can be skipped with B, and obeys the Animations setting.
- **Memory on a DS is budgeted** in `PlatformProfile`, by what a DS uses, not a computer.
- **Other players' cards stay secret:** screens draw from a player's own view of the game, never the whole state.
