# Your own sounds in Cosmic Hex

Put a WAV file here, named after a moment of the game, and the game plays it there in place of the sound it makes itself: on a Mac, Windows and Linux, a 3DS and a DS, each made from your one file as the game is built. A MIDI file does the same for the music. Take the file away and the game's own is back. There's no code and no BUILD file to change.

Type the commands here in a terminal, from the repository's top folder (the one with `projects` in it). [Its README](../../../README.md) says what to install first.

A WAV from an MP3 (or an M4A, an AIFF, a FLAC), with what a Mac has:

```sh
afconvert -f WAVE -d LEI16@48000 ~/Desktop/throw.mp3 ~/Desktop/dice-throw.wav
```

How it will sound on each platform, before building the game:

```sh
bazel run //projects/cosmic_hex/sounds:hear -- ~/Desktop/dice-throw.wav
```

Into the game:

```sh
cp ~/Desktop/dice-throw.wav projects/cosmic_hex/sounds/
```

Then the game built with it, and started. One of these: on this computer, on a DS in an emulator, or on a 3DS in an emulator.

```sh
bazel run -c opt //projects/cosmic_hex/desktop:cosmic_hex
```
```sh
bazel run //projects/cosmic_hex/ds:cosmic-hex-ds
```
```sh
bazel run //projects/cosmic_hex/3ds:cosmic-hex-3ds
```

The DS's and the 3DS's need Docker running (`colima start` on a Mac), and can take ten minutes the first time.

## The names

A sound's file is `NAME.wav`. Only its own moment changes: where several moments share one of the game's sounds, the others keep it.

| File | When it's heard | The game's own |
| --- | --- | --- |
| `tap.wav` | A touch, a click or a button that does something | `tap`, 0.03 s |
| `no.wav` | One that can't do anything now | `refusal`, 0.16 s |
| `dice-throw.wav` | The dice thrown | `rattle`, 0.13 s |
| `dice-knock.wav` | A die hitting the table or the other die: up to four at once, the harder the louder | `clack`, 0.04 s, and a softer and a harder one (yours is all three) |
| `card-flip.wav` | A card flicked off on its way, or turned over | `flick`, 0.09 s |
| `dice-warp.wav` | A roll's dice warping up into its badge | `sweep`, 0.22 s |
| `roll-result.wav` | The roll's number, as the dice arrive in its badge | `ping`, 0.30 s |
| `card-land.wav` | A card landing where it flew | `land`, 0.06 s |
| `build.wav` | A station or colony landing on the board | `place`, 0.14 s |
| `banner.wav` | A banner sweeping in (whose turn it is, what to do) | `sweep`, 0.22 s |
| `find.wav` | A tile turned face up that gives nothing: a moon, or a find in deep space | `ping`, 0.30 s |
| `die-spin.wav` | The home die spinning off to its side | `rattle`, 0.13 s |
| `die-settle.wav` | ...and settling there | `softClack`, 0.04 s |
| `seat.wav` | The home die, or a found tile, set down in its place | `place`, 0.14 s |
| `flight.wav` | A ship or the blockade flying across the board | `sweep`, 0.22 s |
| `steal.wav` | A card stolen from you | `refusal`, 0.16 s |
| `your-turn.wav` | Your turn starting. Played twice, the first lower | `note`, 1.50 s |
| `point.wav` | A point won. Played higher for each point you have, the first an octave down | `note`, 1.50 s |
| `badge.wav` | A badge won. Played twice, quickly, both higher | `note`, 1.50 s |
| `planet-water.wav` | A planet that gives water turned over, as its drops start to fall | `drips`, 0.62 s; on a DS, four notes |
| `planet-fuel.wav` | One that gives fuel, as its sparks fly | `flame`, 0.50 s; on a DS, three notes |
| `planet-crystals.wav` | One that gives crystals, as they glint | `glass`, 0.75 s; on a DS, three notes |
| `planet-food.wav` | One that gives food, as its leaves sprout | `plucks`, 0.50 s; on a DS, three notes |
| `planet-minerals.wav` | One that gives minerals, as its rocks fly up | `stones`, 0.62 s; on a DS, two notes |
| `gold-ring.wav` | The ring of gold round a 6 or an 8, once its number's down | `runUp`, 0.48 s; on a DS, four notes |

A tune's file is `NAME.mid`:

| File | When it's heard |
| --- | --- |
| `title.mid` | The title and its menus, over and over |
| `game.mid` | A game, over and over |
| `final-round.mid` | The final round, over and over |
| `fanfare.mid` | The win, once |

**One platform's own version:** put its name before the ending, and that platform takes it in place of the other: `dice-throw.ds.wav` beside `dice-throw.wav`. The platforms are `ds`, `3ds` and `desktop` (a Mac, Windows and Linux). On its own, it changes that platform alone.

## What to give it

**A sound: a WAV**, up to 2 seconds long. Any rate, 8 to 32 bits, one channel or many (they're made one, as the game places each sound left or right itself).

- **From another kind of file:** `afconvert`, as above.
- **Cut to length:** open it in QuickTime Player, Edit > Trim, then File > Export As > Audio Only, and `afconvert` what that gives. Cut off any quiet at the start, or the sound comes late. The build fades its first and last few thousandths of a second, so a cut doesn't click.
- **How long:** about as long as the game's own. A planet's and the gold ring's stop when the tile is back in its place. The moments come quickly, and a long one is still going when the next starts. A touch's (`tap.wav` and `no.wav`) most of all: two taps sound at once at most, and one `no`, so while long ones play, the next touches go unanswered. Under 0.2 s is safe.
- **How loud:** as you'd save any sound, its loudest just under full. The game plays each moment at a level of its own, so a touch stays softer than a roll, and doesn't make a quiet file louder. `hear` says how yours compares with the game's own; within about 3 dB it sits well with the rest. To change it, use the program you made it in (GarageBand or Audacity, say).

**A tune: a MIDI file**, as music programs export it (MuseScore, Logic). A looping tune starts again where the file ends. A recording can't be a tune. What plays it isn't what you heard in that program:

- **A Mac, Windows, Linux and a 3DS** play all of it, its fades, bends and pedal too, on the game's own simple instruments: the nearest of 16 kinds to each it asks for (piano, guitar, bass, strings, brass and so on), or a piano where it asks for none. Its drums (MIDI's channel 10) are a drum kit.
- **A DS** plays every note on one instrument, like a vibraphone, whichever the file asks for, and every drum as the same knock. A fade, a bend or the pedal does nothing there; how hard each note is played does.

The game's own tunes are on the vibraphone everywhere (MIDI's instrument 12): ask for that to sound like them.

## What each platform makes of it

| | DS | 3DS | Mac, Windows, Linux |
| --- | --- | --- | --- |
| Samples a second | 12,000 | 32,728 | 48,000 |
| So it holds sound up to | 5.5 kHz: hisses and clicks go dull | 15 kHz | 22 kHz |
| Kept as | 4 bits a sample, a little hiss of its own | 16 bits | 16 bits |
| Room for every sound together | 24 KB, 1,232 bytes of it left | 1 MB, 1.1 s of sound left | 1.5 MB, 1.9 s of sound left |
| A tune | Its notes' starts only: each rings for a second and a half | All of it | All of it |
| A tune's instruments | One, and one knock for the drums | Its own, simply made, and a drum kit | The same as a 3DS |

**The DS has very little left.** A tenth of a second takes 600 bytes there and each sound 80 more, so what's left is about 0.2 s. To make room:

- Give a moment's every sharer a file, and the game's own sound they shared is left out: `no.wav` and `steal.wav` together give `refusal`'s 0.16 s back.
- Give the DS a shorter version of its own (`build.ds.wav`), or one saved at 8,000 samples a second, a third smaller and duller: `afconvert -f WAVE -d LEI16@8000 build.wav build.ds.wav`.
- Leave the DS its own: `planet-water.desktop.wav` and `planet-water.3ds.wav`, with no `planet-water.wav`, keep its four notes there, which take no room.

**A DS's tune is limited too:** at most 5 notes ringing at once (each for a second and a half, whatever its length, so a loop shorter than that rings over itself; 8 in the fanfare), none above the C three octaves over middle C, and 1,000 notes in all your tunes together. The build says where a tune goes over; a simpler `title.ds.mid` leaves the others the full one.

## Hear it first

For the moment a file's named after; for another moment (`dice-throw`, or `dice-throw.ds` for the DS's own); and for everything in this folder:

```sh
bazel run //projects/cosmic_hex/sounds:hear -- FILE
```
```sh
bazel run //projects/cosmic_hex/sounds:hear -- FILE NAME
```
```sh
bazel run //projects/cosmic_hex/sounds:hear
```

It makes what the build would make, puts it through each platform's own player, writes what comes out of each as a WAV to listen to (in `.audio-samples/cosmic_hex`), and says how long it is, how loud beside the game's own, and what room is left.

## When something's wrong

The build stops and says which file, what's wrong with it and what to do, for example:

```text
projects/cosmic_hex/sounds/dice-trow.wav: the game has nothing called "dice-trow" (is it dice-throw.wav?). Its sounds are ...
```

Each platform is checked as it's built, so a sound too big for a DS doesn't stop the Mac's game. Files in a folder inside this one are left alone: a place to keep what you aren't using.
