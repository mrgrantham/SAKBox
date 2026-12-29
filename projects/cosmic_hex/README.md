# Cosmic Hex

An original space game of exploring, settling and trading on a hex board, for 2 to 4 players: you against bots on one device first, then friends over Wi-Fi and DS local wireless. It's an original game in the hex resource-trading genre, not a copy of an existing one. The design, with the reasoning behind each decision, is in [design.md](design.md).

It's built on SAKBox's libraries, as its own project: the [hex grid](../hex_grid/README.md), [seeded random numbers](../seeded_random/README.md), the [action log](../action_log/README.md), [game bots](../game_bots/README.md), and [ScratchPadd](../scratchpadd/README.md) for its screens.

## What's here

| Folder | What it is |
| --- | --- |
| [`rules`](rules) | The rules, as plain C++ with no screens or padds (`CosmicHex/Rules.hpp`), described for the action log and the bots |
| [`simulate`](simulate) | Plays many bot games and reports what to tune ([Simulating](#simulating)) |
| [`balance_lab`](balance_lab) | A desktop window for trying rule settings ([its README](balance_lab/README.md)) |
| [`solver`](solver) | Searches for fair boards ([The layout solver](#the-layout-solver)) |
| [`layouts`](layouts) | The boards, as text (`layouts.txt`) |
| [`handheld`](handheld) | What the console app plays and draws, tested on the Mac ([On a handheld](#on-a-handheld)) |
| [`net_play`](net_play) | A game between devices: the lobby, the host's table and each device's, on ScratchPadd's message bridge ([Play between devices](#play-between-devices)) |
| [`desktop`](desktop) | The consoles' app on a Mac, both screens in one window, playing between devices too ([On a Mac](#on-a-mac)) |
| [`ds`](ds), [`3ds`](3ds) | The console apps' builds |
| [`dice`](dice) | The physics dice ([Dice](#dice)) |
| [`art`](art) | The tiles', cards' and icons' SVG drawings ([Art](#art)) |
| [`models`](models) | The title screen's rocket, from Blender ([Models](#models)) |
| [`sounds`](sounds) | Your own sounds and tunes, in place of the game's ([its README](sounds/README.md)) |

## The rules

The rules engine's first version is the one in [design.md](design.md#the-rules-engines-first-version-2026-11-15). In short: ships explore a hex board of face-down planets; turning a planet over earns an explorer badge, and settling it makes a station that collects its resource when its number is rolled; stations become colonies; contracts are secret goals; the first to the target on their own turn wins.

How the code is laid out (`rules/include/CosmicHex/Rules.hpp`):

- **`Settings`:** every number a rule uses, in one table: points to win, ship moves, costs, trade rates, how many of each tile, the dice numbers, the zone's finds. It's part of the state, so an action log replays under the numbers it was played with, and simulations can try other numbers without touching the code.
- **`State`:** the board (planets, the deep-space zone, ships), each player's resources, badges and contracts, what's left to draw, and where in a turn the game is (`Phase`).
- **`Action`:** everything a player or the dealer does: choosing the home's resource, the dealer's roll, moving the blockade, trading, building, moving a ship, the dealer turning a tile over, settling, colonies, contracts, cashing badges, ending the turn.
- **`Game`:** the rules for the [action log](../action_log/README.md) and the [bots](../game_bots/README.md): `apply` (an action, or false if the rules don't allow it), `legalActions`, whose turn it is, the dealer's draws, scoring, and the text a log keeps.
- **`newGame(players, settings)`**, **`points`**, and the **contracts** (`contracts()`: each a goal checked against the board and the player's tokens, and its points).
- **`agreedRules()`:** the rules as agreed, which the app plays and the simulator's defaults are tested to match.

As the written rules have it:

- **A round is counted from the first player** (`State::first`): every player's turn once, from whoever goes first, so "the first round" (no fuel boost in it: `Settings::firstRoundBoost`) is each player's first turn, whoever goes first.
- **A tie on points at the end is a shared win:** with the round played out, everyone with the most points wins, with no tie-break by stations and colonies (`declareWinners`; `State::winners` lists them in turn order from the first player).
- **Shipyard Surplus is dealt only with corners and edges:** it builds ships at a colony, which only corners and edges have, so without them (`--edges no`) both copies are left out of the deck (21 cards, not 23) rather than dealt and never playable.
- **The setup has no trading:** a pirate hideout a starting ship turns over (the deep-space start) steals and the setup goes on; trading is a turn's, and the first player's first turn has its trading after the roll.
- **The starting ships' order is a setting** (`Settings::startShipsInReverse`): in turn order as the home colonies (the agreed rule, with the start move), or in reverse order, the last to play choosing first.
- **The start move, on in the agreed rules** (`Settings::startMove`): once a starting ship is placed (and what it touches turned over, with the deep-space start), it moves at once by the usual move, the same moves a turn lists (`shipMoveActions`), its fuel boost only if the first round's boost is on (off in the agreed rules); what it touches where it stops turns over. The setup is part of the first round, and the starting hand is dealt before it, so a player may hold a fuel then. Two variants tried with it: the move kept off planets' corners (`startMoveByPlanets` off) and nothing turned over where the ship is placed (`startPlacingTurnsOver` off).
- **Each board has the homes its players need** (`homesFor`, `boardMisfit`): three players play on a three-home board (T4, T5), never a four-home board with a home left empty; four on a four-home board, two on a four-home board's opposite pair. The consoles offer only those boards (`boardChoices` keeps the boards with that many homes), the simulator and the balance lab refuse any other, saying why and which boards fit, and `newGame` and `agreedRules` check it.
- **The setup is not a turn** (`settingUp`): the starting hands, the placings, the draws their stops turn up and the start move; the turn log and the simulator's first-round counts start after it.

### The rules' source files

The rules are split by part of the turn (`rules/src`), sharing a private header, `RulesInternal.hpp`:

- **`Rules.cpp`:** `Game`: `apply` as a table of phases, each calling the file for its part of the turn; `legalActions`; the dealer's draws.
- **`Setup.cpp`:** the boards, `agreedRules`, `newGame`, the starting hands, and the start's placements.
- **`Production.cpp`:** the home's income, the roll and its payouts, the blockade and stealing.
- **`Trading.cpp`:** the bank, alien outposts, and offers between players.
- **`BuildingAndMoving.cpp`:** ships built and moved, stations and colonies (on corners, or on docks).
- **`Exploring.cpp`:** tiles turned over, the zone's finds, badges.
- **`Contracts.cpp`:** the contract deck: Charters and action cards.
- **`Scoring.cpp`:** points, the titles, and the game's end.
- **`Board.cpp`:** the lookups they share: the hex index, corners and their reach, whose pieces are where.
- **`Text.cpp`**, **`SettingsText.cpp`:** the state, actions and settings as the action log writes them.
- **`Views.cpp`**, **`MoveCodec.cpp`:** each player's view of a game, and moves as bytes, for play between devices (below).

Two choices make the rules simple to reason about:

- **Face-down tiles aren't laid out at the start.** A tile is drawn from what's left of its pile when a ship turns it over, by the dealer. That's the same as a shuffled face-down tile, but nothing hidden sits on the board, so the state never holds a secret a bot could peek at.
- **The only hidden information is the contracts in each hand.** A bot's guess (`determinize`) deals the other players' contracts again from the ones it hasn't seen.

### Each player's view, for play between devices

The host's device holds the whole game; every other device follows it on its own view, with the same rules (`Views.hpp` and `MoveCodec.hpp`: the first step toward play between devices; why in [decisions.md](../../docs/decisions.md)):

- **A view per player** (`viewFor`): the game as that player may know it. Others' cards in hand, the two dealt to another player to keep one, and the deck are an unknown card (`kUnknownCard`); everything else is as it is. Resources stay open information, as the rules have it. Player -1 is an onlooker, who sees no one's cards.
- **The host's actions as each player sees them** (`redactFor`): the cards dealt to another player, and the one they keep, are unknown; every other action is the same for everyone (a card is told when it's played or revealed). No player's stream ever holds another's card, and the dealer's seed never leaves the host.
- **The rules follow a view** (`Game::apply`): an unknown card in a hand or the deck stands for any card that may be there, so an Enforcer played, a Charter revealed or a Deep-space relay built from a hand of unknown cards is taken as the host took it. A card put back under a hidden deck is unknown too. A whole game never holds an unknown card, so the host's game, the logs and the bots play as before.
- **A view offers its player the host's moves:** the player's own cards are known, so `legalActions` on their view lists what the host would accept from them.
- **A checksum with every move** (`publicChecksum`): 32 bits of what's open to everyone, written field by field in a fixed order (how many cards each holds, never which; the deck's size). The host sends it with each move; a device whose view gives another is out of step. The settings aren't in it: they're agreed when a game starts.
- **Moves as bytes** (`encodeAction`, `decodeAction`): 13 bytes, the kind then a, b and c as 32-bit little-endian, the same on every device; a kind past the last (`kLastActionKind`) or another length is refused. A move as the host sends it (`NumberedMove`) adds its number in the game and the checksum: 21 bytes.
- **One rules version for everyone** (`Game::kRulesVersion`, `versionMismatch`): every device applies the moves itself, so a device on another version is refused when it joins ("another version of Cosmic Hex (update both)"). A new kind of action, a field used another way or a change to the bytes is a new version.
- **The console apps draw each person's turn from their view:** every state the screens get is the view of the person holding the console (pass-and-play, below), its moves redacted the same way (`redactFor`, by whose turn it was); the codec and the checksum are used between devices ([Play between devices](#play-between-devices)).

The rules are tuned for the bots' search (measured with the `-watch` builds' search breakdown and the Mac's sampler, every simulated game unchanged), making the simulator 2.4 times as fast:

- ships' reach tabled at the start;
- a hex index in `State` for what's on a hex (made by `newGame`);
- the blockade's owners and points in one pass over the stations;
- their small hot helpers marked `[[gnu::hot]]`, which the DS build puts in ITCM.

## Simulating

```sh
bazel run -c opt //projects/cosmic_hex/simulate -- --games 200 --players 4 --iterations 100
```

It reports:

- how often each seat wins (turn order's advantage);
- how many rounds a game lasts;
- where the winners' points came from (stations, colonies, Core Control, badges, contracts);
- how many games didn't finish.

### Speed

- **Optimised Mac builds use ThinLTO** (clang's link-time optimisation, [tools/lto](../../tools/lto/lto.bzl)) for the rules, the simulator and the balance lab: the rules are split into files by part of the turn, and inlining across them at link time made the simulator about 5% faster than without (every game the same). Linux builds (GCC) and debug builds go without.

### Its defaults: the agreed rules

Each can be turned off or changed with the flag beside it.

| Default | To change it |
| --- | --- |
| No Core Control | `--core-control yes` |
| No fuel boost in the first round | `--first-boost yes` (as the rules once had) |
| The start move, the starting ships placed in turn order | `--start-move no`, `--ship-order reverse` (as the rules once had) |
| Corners and edges | `--edges no` |
| The deep-space start | `--start home` |
| The home's income on the home die (2 a turn below 5 points; the home becomes a planet at 5) | `--home-die no`, `--catch-up-below 0`, `--exhaust 0` |
| The Imperial Tithe at 7 | `--discard-over 0` |
| Free stations (the ship costing minerals, fuel and water) | `--station-cost`, `--ship-cost` |
| Finishing the round | `--finish-round no` (end at once) |
| Trading between players | `--trading no` |
| A starting hand of 3 dealt at random | `--start-cards 0` (1 of each) |
| A new ship moves off its colony the turn it's built | `--new-ships-leave no` |
| Finds beside the small systems | `--finds usual` |

### Flags

Running:

- `--games N`, `--players N` (2-4), `--seed N`
- `--iterations N`: the bots' thinking, in simulated games a move
- `--rollout N`: how far each of those runs before it's judged
- `--max-rounds N`: where an unfinished game is stopped
- `--arena BYTES`: the bots' frame arena (128 KB by default, about 18% faster on a Mac, the same games; `--arena 0` for none)
- `--variant LABEL`: a label for the CSV

Who plays:

- `--first random`: a random player goes first, each keeping their home (to tell turn order and home apart)
- `--strong ITERATIONS`: one stronger bot, at a different home each game (does skill tell?)
- `--strong N --others random`: one bot thinking N, the others choosing any legal move at random (does thinking beat chance?)
- `--styles plain,saver,rusher,explorer`: bot styles (`CosmicHex/BotStyles.hpp`), the same search with the bot's own rollout moves leaning to saving, building at once or exploring. Player p plays the ((p + game) mod count)th, so each style plays every home and turn position, and the summary gives each style's wins

The board:

- `--layout NAME`: a board from `layouts/layouts.txt` (R1-R7 and S1-S6, each kind of system the same moves from every home; E1-E17 and K1-K19); `--layouts FILE` for another file. The finds go beside the layout's singles and pairs, unless `--finds usual`
- `--planets q,r,q,r...` and `--homes q,r,...`: a layout's planets and homes, instead of a planet every third hex and the usual homes
- A layout's or `--homes`' homes must be as many as `--players` need (three for three, four for four or two): `--players 3 --layout R3` or `--players 4 --layout T4` stops at once, saying why and which boards fit
- `--zone q,r,...`: where the deep-space finds are, instead of the usual 12 places
- `--core seven|three`: the core planets (the 7 within 2 of the centre, or the smaller core: the centre and one opposite pair; for three players, the centre and the three a third of the way round)
- `--edges yes`: corners and edges ([design.md](design.md)): stations on corners, ships moving along edges, 2 a turn and 1 more for fuel unless `--move N` and `--boost N` say otherwise
- `--start deep-space` (with `--edges yes`): each player's starting ship on any corner touching no planet, turning over the finds it lands by
- `--ship-order reverse`: the starting ships placed in reverse order, the last to play first (by default in turn order)
- `--start-move no`: each starting ship waits for its owner's first turn (by default it moves at once once placed, by the usual move: `Settings::startMove`); `--setting startships=0,1,0,1` keeps that move off planets' corners, `startships=0,1,1,0` turns nothing over where the ship is placed (reverse order, start move, by planets, placing turns over)
- `--choose-home no`: each seat's home fixed by the board (by default each player chooses a home at the start, in turn order, putting their home colony on a corner of any home not yet taken)
- `--empty N`: empty tiles of the zone's 12 (5 by default; the rest shared between salvage and ruins, after the outposts and the pirate hideout)
- `--outposts N`: alien outposts among them (2 by default)
- `--moons N`: moons among the face-down planets (a badge when turned over, no resource, can hold a station)
- `--kinds a,b,c,d,e`: how common each kind of planet is (`--kinds 1,1,2,1,1` for gas giants twice as common)

Costs and income:

- `--station-cost` and `--ship-cost`: five numbers, minerals, food, fuel, water, crystals (`--station-cost 0,0,0,0,0` for free stations)
- `--seat-bonus a,b,c,d`: extra start resources for the 1st, 2nd, 3rd and 4th to play
- `--new-ships-leave no`: a new ship waits on its colony until the next turn (the agreed rule has it move off the turn it's built)
- `--start-cards N`: a starting hand of N resources dealt at random to each player (by the dealer, one at a time round the table from the first player); 3 by default, 0 for 1 of each
- `--home-die yes`: the home's resources rolled on a six-sided die, one face per resource and the sixth the player's choice (with `--exhaust 5`, the agreed hybrid)
- `--home-steps 0,2,5,1`: the home's income in steps by points, from,amount pairs (here 2 a turn, then 1 from 5 points, as Starfarers' reserve pile); it takes the place of `--catch-up-below`
- `--catch-up-below N` and `--catch-up-gap N`: a player behind takes an extra resource with their home's income
- `--exhaust N`: at N points a player's home's chosen resource is its last, and the home becomes a planet of that kind on 4, 5, 9 or 10, paying everyone by the dice; `--exhaust-kind random` draws its kind instead, an equal chance of each
- `--skip-first yes`: the first player goes without their first home income

Rules:

- `--win N`: points to win (the rules' default is 12)
- `--finish-round yes`: reaching the points to win plays out the round, so everyone has had as many turns; the most points wins, and a tie on points is a shared win
- `--discard-over N`: a hand limit (on a 7, a player holding more than N resources gives back half, from what they hold most of)
- `--cartel all|N`: the Interstellar Cartel takes all of the named resource from each player, or up to N
- `--trading no`: no trading between players (on by default: after the roll, the player whose turn it is offers trades to the others, the bots by the trading rule, `CosmicHex/TradingRule.hpp`)
- `--charters a,b,c`: the Charters in the deck, by their number in `contracts()` (21,19,20 by default: stations on 3 planets of one kind, Occupier, the relay; 0 is the older 3 kinds of planet)
- `--relay-points N`: what the Deep-space relay Charter itself scores once revealed, on top of its station's 1 (1 by default)
- `--dominion N`: Imperial Dominion's points, to whoever has the most colonies on other players' former homes (0, off, by default)

Output:

- `--logs FOLDER`: every game's action log, for replaying or study
- `--csv FILE`: one line a game, to combine runs and analyse them: its variant, seed, who went first, which seat had the stronger bot, the winner's seat, rounds, actions, everyone's points, where the winner's came from, what the blockade, catching up and the hand limit did, the players' styles, the stations on singles, pairs and threes at the end, every badge earned, and the start: each player's first station's round, the finds and planets turned over in the setup and in the first round, and the start moves made holding a fuel and those boosted. Beside it, `FILE.contracts.csv` says how often each contract was dealt, kept, revealed, and revealed by the winner

Every game has its own seed, made from `--seed` and the game's number (so runs with different `--seed`s never repeat a game); it's in the game's log header and its CSV line.

## On a handheld

One app runs on the 3DS and the DS: `handheld/source/` (`main` in `cosmic_hex_on_a_handheld.cpp`, its parts in [The app's files](#the-apps-files)), the differences in `#if` blocks and in each platform's `PlatformProfile`.

### Build and run

| Command | What it does |
| --- | --- |
| `bazel run //projects/cosmic_hex/3ds:cosmic-hex-3ds` | Builds the 3DS app and opens it in Azahar (Docker must be running: see `tools/devkitpro`); `tools/fbi_install` installs it on a 3DS |
| `bazel run //projects/cosmic_hex/ds:cosmic-hex-ds` | Builds the DS app and opens it in melonDS |
| `cosmic-hex-3ds-watch`, `cosmic-hex-ds-watch` | Start watching four bots by themselves, for unattended runs, with what each frame costs and the memory on the top screen |
| `cosmic-hex-ds-watch-effects`, `cosmic-hex-3ds-watch-effects` | The watching build measuring the board's effects (a ship's puff of dust, the soft shadows): on its top screen whether they're on and how many shadows and motes the last frame drew, then the board's frames' cost, each the last second's average and worst and the worst since it began: the 3D's CPU time (ms, the overlay's words not), the frame's period (ms: 16.7 at 60 a second) and the polygons (a DS's most is 2048). SELECT turns the effects off and on to compare (the worst forgotten). The DS's is the only DS build with the effects, to run on a DS from its SD card, as melonDS doesn't model the DS's caches |
| `cosmic-hex-ds-scripted` | The DS app playing itself: player 0's taps and buttons from the scripted player ([Scripted play](#scripted-play)), game after game, to watch the shows |
| `cosmic-hex-ds-scripted-buttons`, `cosmic-hex-3ds-scripted-buttons` | The same, by the buttons alone (the scripted player's buttons only): the D-pad's pointer seen stepping over the board |
| `cosmic-hex-3ds-demo-host`, `cosmic-hex-3ds-demo-join` | The 3DS app playing a game between devices by itself ([Between a Mac and a 3DS](#between-a-mac-and-a-3ds)) |

The console apps need Blender to build (tagged `blender`: [Models](#models)).

The DS's version differs in:

- its bots thinking less (no floating-point hardware);
- the tiles' faces as 32-pixel textures (its video memory is small), drawn with coarser smoothing (2 x 2 samples), one a frame during the title and setup screens;
- the flat board on the bottom screen as a 16-bit bitmap in VRAM bank C (256 x 192).

### The screens

`ScreenFlow` runs them:

1. **The splash** (ScratchPadd's `StartupSplash`: "Vibe Coding by James / presents") while every picture is drawn from its recipe; then the title fades in.
2. **The title:** the title scene on top (ScratchPadd's `title_scene`: the title in blocky outlined letters, the rocket from `models/` turning on its hexagonal pedestal, the night sky turning slowly), Play, How to play, Settings and Quit below.
3. **The setup** (`StartMenu`, drawn by `MenuPicture`): [below](#the-setup).
4. **The game:** who goes first, the start's placing, then turns. START opens the pause menu (Resume, Restart, Title, Quit); paused shows as a still banner in a neutral grey.
5. **The win:** the winner's ships fly round above the board, flames burning, with who won in their colour (with fewer than three ships, the rest fade in at their colonies and take off: `WinCelebration`; A or B skips it). Then the results ([below](#the-results)), the title scene behind them on top with who won.

Touch or the buttons work everywhere. The buttons are ScratchPadd's `Buttons` panels, and Confirm and Back follow the pad's own convention (`Input::Role`).

- **Raised buttons:** every button (the board's corners, the menus, the setup, the settings and keyboard, the tabs, the choosing screens' buttons) is drawn raised, lit from the top left with a dark drop under it, and sinks a pixel when pressed (ScratchPadd's `Buttons::Bevel::Raised`).
- **The foot's buttons in one place on every screen** (`FootButtons`): Back at the bottom left, the green go-ahead at the bottom right (the choosing screens' Build, Take, Steal, Play, Keep, Trade, Accept; the setup's Start), Decline between; the settings' Back in Back's place.
- **One look for what's chosen:** a chosen item in a list (a build row, a player to steal from, another player's tab, a card) is outlined in amber; the rest in the rows' plain edge, a player's colour in their name only.
- **Players by name everywhere:** the steal picker, the trade room's tabs and its line ("Offer Vega some cards for some of theirs"), the banners, the log and the results name each player (`PlayerNames`); no screen calls a player by a seat number ("P2").
- **Each player's colour readable as small words** on every ground it's written on (the board's space, the dark bands, the touch panel's screens and their rows): at least 4.5:1, WCAG's for small text, as the DS shows it too (`Palette`, `Palette_test`); red 255,96,96 and blue 96,160,255, lighter than they were.
- **One short name per resource** on every card, every screen: Min, Food, Fuel, Water, Crys (`cards.txt`'s short titles), never cut; it fits the smallest card titled (the trade room's, 36 wide on a DS, 44 on a 3DS: `CardFace_test`). In sentences the whole name ("4 Minerals for 1 Food").
- **One word for putting a piece down:** Confirm (the green check) or A, everywhere: the start's home colony and ship, a build's place, a ship's move, the blockade.

### The setup

On the touch screen:

- **Players:** four or three.
- **People:** how many play on this console, passing it round, the rest bots: you and the bots (at first), two people, and so on to every seat a person's, or none (the bots watched). Two people or more go on to who's playing before the game.
- **Board:** `boardChoices()` for that many players, only boards with as many homes as they need (four homes for four, three for three: `homesFor`), the default first (R3 for four, T4 for three); the four-cluster boards FR1, FR3 and FS1 last, the top screen noting their longer games. Each by a name and its code (`boardTitleOf`: "Ring (R3), default", "Trio (T4)"), on the touch screen and over the board on top.
- **End:** finish the round, or the first to the target wins at once.
- **Seat bonus:** R3's (off unless chosen); on a board without one it says so and its arrows are dimmed (`StartMenu::changeable`).
- **Every label and value fits whole on a DS** in Silkscreen (`StartMenu_test`).

The top screen shows the chosen board from straight above, lit flat like the map. A new board slides in on the dice's curve (speeding up as the dice's glass does when it's pulled away, then slowing the same way: `slideAcross`, the Motion library's `Pull` curve). L and R change the board whichever row is in focus. Start (bottom right, green) begins the game, Back (bottom left) returns to the title; on the last row left chooses Back and right Start.

### Who's playing

With two people or more on one console, Start goes on to who's playing (`PeopleScreen`), then the game:

- **Each person by name, in their seat's colour:** the first is yours (the settings' name, changed there); each other's is a button that opens the keyboard (the settings' own) to type it. A name not typed is the seat's colour ("Blue", "White", "Yellow"). Two people can't have the same name, whatever its letters' case.
- **People take the first seats, bots the rest** (`Seating`: the same seating a networked game's lobby will use, its people from other devices); the bots keep their star names, never a person's.
- **The others' names are kept** for the next game while the app runs.
- **Start** begins the game (START too); **Back** returns to the setup.

### Passing the console

- **Who goes first is the roll, as ever,** and play goes round the seats.
- **Each person's turn is drawn from their eyes:** the person holding the console is "you" (their cards on the touch panel and in Show resources, their turn's banners, the trade room's offers to them); everyone else's cards are hidden, as the rules' view of the game for that seat has them (`viewFor`).
- **Before a person's move, if someone else holds it, the console is passed** (`PassAndPlay`): the touch panel shows only "PASS THE CONSOLE TO" and their name in their colour (`PassScreen`), no one's cards anywhere, until they touch the screen or press A. The game then comes as they see it.
- **Bots' moves don't pass it:** whoever holds it watches them; the next person's pass comes before their own move. An offer from one person to another passes it to the one answering, and back.
- **A person's turn banner says their name** with no "thinking...": the console goes to them next.
- **Stolen cards are named to no one** in the moves' words while several share a console (`Cast::onlookers`); each person sees their own resources.
- **Once the game is over, everything is shown:** the results turn every hidden Charter over, as with one person.
- **One person alone never passes it,** and the bots' cards are hidden from them the same way.

### Play between devices

A game between devices, each person on their own (`net_play/`: built and tested on the Mac, played in the desktop app and on a 3DS over Wi-Fi, not in the DS app). One device hosts: it holds the whole game. Every other device, and the host's own person, follows it on their view of the game (above: [each player's view](#each-players-view-for-play-between-devices)). Why each choice was made is in [decisions.md](../../docs/decisions.md).

- **The host's table** (`HostTable`, on its padd `HostTablePadd`) plays the game as `TableGame` does, each person's seat `Remote`: their moves come from their device. The dealer, the bots and the seed are the host's alone; the seed never leaves it.
- **Each seat's table** (`SeatTable`, on `SeatTablePadd`) keeps its player's view of the game in step with the host's, applying each move the host sends it with the same rules. It never makes a move itself: its person's move goes up to the host as an intent, and comes back from the host like any other move.
- **Over the message bridge** (`TableBridge`, a `BridgePadd` carrying the game's messages: `TableWire.hpp`), each written field by field: up to the host, a device's hello, its person's intents, how far its screens have shown and a request to catch up; down to each seat alone (`To<T>`), the game's start, each move numbered, refusals, who the game waits for, and the whole log at the end. A seat takes them only from the host's seat, so a joiner can't pose as the host to another.
- **The host checks every intent:** it must come from the seat whose move it is (or whose roll waits), be a move the rules allow, and be made after the moves the host has made. Anything else is refused, to that device alone ("not your move", "not a move you can make", "the game has moved on"), and the device stays seated.
- **Each seat gets every move as it may see it** (`redactFor`), numbered from 1, with the checksum of the open state after it (`publicChecksum`). A device whose view gives another checksum, or that misses a move, asks for its whole stream again and replays it from the start; its screens are never told the view that was wrong. No stream holds another player's card.
- **The host throws the dice:** a person's roll is an intent, and the host decides the faces with the dealer's draws (`TableGame::dealDice`), the bots' rolls too; every device is told them as a move.
  - **Each device's screens throw their dice to land on them** (`TableSnapshot::hostRolls`, `RollDice::throwFrom` with the faces): Roll (or A) asks for the roll as a move, and when anyone's roll comes, its throw is rehearsed unseen in a glass of its own, then thrown for real from the same start, the dice's numbers turned to show the host's faces (`DiceTray::showFaces`, as `DiceInTurn` does for who goes first).
  - **Nothing tells a roll before its number:** what the host sends from a roll on is kept (`GameShows::arrive`) till the number has been shown there, then taken, and what came behind it after that, each as what's before it has shown: the pay, the cards, the last move, the points and the touch panel, an offer, a win. So every roll is seen, a bot's rolled while the last bot's turn still shows too, and in order: none of about 7,000 in simulated games went unseen, where the next roll took the place of 16.
  - **A device far behind goes straight to the last roll** (`GameShows::catchUp`): with three rolls or more still to show (`kRollsFarBehind`), its person has been away, their device asleep or its link gone, a bot playing for them. It takes the game as it was just before the last roll at once, with no dice and no shows, and says whose turn it is; throws that roll as usual; and once its pay has shown, takes the game as it was as they came back, their own choice open if it's at one. That takes about 9 s, however long they were away (it took 50 s after 3 minutes, over 2 minutes after 10); what everyone did meanwhile is in the turns told in lines. Behind a view or the pause menu, the game stays as they left it till that's closed. One or two rolls behind, as a slow device can be while it's played on, it shows them whole.
  - **What a device kept can never be what it waits for,** or it would stop, and the game with it at its person's turn: it waits for its shows to finish and for its person (a view, the pause menu), never for a show that itself waits for the game (a star's choice, a salvage's picks), and throws dice only for a roll all before it is done with (`GameShows::takeKept`).
  - **Your Roll waits for your turn's shows:** it's asked for once your turn's banner and your home's pay have shown, and the roll before it (`GameShows::shownBeforeRoll`, what a roll waits for on one device). Pressed sooner, it's kept and asked for then, as on one device; B, Quick and Off bring it sooner. So little is left to show before their dice.
- **Turn order is the roll's:** everyone rolls, highest first, ties rolling again among themselves (`rollForOrder`), and the table is seated in that order, seat 0 first. Each device gets its seat, everyone's names in that order and the roll's dice.
- **The host's bots wait for the screens:** each device says how far its screens have shown the game (`Shown`), and before a bot's move or roll the host waits until every device has shown the last move, 3 s at most (`HostSettings::paceCap`). The dealer's draws don't wait. A device with no screens says so at once (`SeatSettings::showFor`).
- **A device gone pauses the game:** quiet (the bridge's heartbeat: nothing heard for 6 s) or left, the game waits for it, and every device is told whom it waits for (`Status`). Back, the device gets its own seat again (its token, below), the game from its start and its whole stream, and the game goes on, its screens told only the moves they missed (`SeatTable::takeSnapshot`): all in one, but for the last roll among them, told by itself, and then what came after it, so its dice are thrown and its number shown before anything tells it. Those before it are told by what they paid, with no dice, or not at all by a device far behind (above).
  - **The screens say so** (`WaitingWords`): once what was showing has shown, a banner stays over the board, WAITING FOR ADA in Ada's colour, with when a bot will play for them, or that the game goes on once they're back; several away, how many and their names. "Waiting for Ada" is at the touch panel's foot meanwhile, over the board. Both go as soon as they're back.
  - **Nothing you do meanwhile is lost:** the host keeps your move and makes it when the game goes on (`HostTable`), so your roll, or a choice open on your screens, is still yours to make. Only a move lost with your own device's link waits to be made again.
- **Joining again a game that's going on:** the app closed and opened again, or sent back to Play together after 30 s with no link, joins as at first, by address and code. Its screens open on the board as it is, whose turn it is and any choice of yours waiting; no show from before is played, and no Roll waits for one (`TableSnapshot::underWay`).
  - **Its own seat:** at the start the host tells each device a random number of its own (`Start::token`), which it says each time it's back, and the app keeps on the card with the code (`table_token.txt`). So the seat is theirs whatever they're called by then, two of the same name each get their own, and the bridge's seat, which goes to whoever comes first, decides nothing.
  - **By name, without one:** on another device, someone who's away joins with the name they had ("Ada" for "Ada 2" too, unless Ada's away herself).
  - **Nobody else:** a name that isn't away is refused at the join screen, which says whose would be let in: "the game has started. If you're Bo, join with that name".
  - **From another device,** the one they left goes back to Play together and says so ("you joined from another device"), as it wakes if its lid was shut, and doesn't take the seat back by itself.
- **Back once their screens are:** the host counts someone back when their device has shown the game (`Shown`), not when it's linked, so a device that never gets that far stops nobody, and a bot plays on for them until then. A view left open as the board comes down (Show resources, the log) isn't waited for.
- **Or a bot plays for them after a while,** if the host says so (`HostSettings::botTakesOverAfter`; by default the game waits), until they're back. Their turn's banner says it ("a bot plays for them").
- **The host leaving ends the game:** a device whose link to the host has gone for 30 s (`SeatSettings::hostGoneAfter`) ends it, keeping its stream. If the host is heard again in time and sends the game, it goes on.
- **One rules version:** a device on another is refused as it says hello ("another version of Cosmic Hex (update both)").
- **At the end** the host sends every device the whole log (every card in it, the seed left out), which each replays to check it comes to the same result as its view.
- **What it costs:** a move is 33 bytes on the wire to each device (21 of them the move), and its "shown" 17 back; a whole game under the agreed rules about 150 KB in all between a host and three devices (the counts by kind of message are in decisions.md).

### The lobby

Before a game between devices, its table fills in a lobby (`Lobby`, at the host: `HostTable` keeps it; the screens: `LobbyScreen`, `JoinScreen`). Why each choice was made is in [decisions.md](../../docs/decisions.md).

- **Play together** on the title, where the app lists a table between devices (the desktop app and the 3DS): **Host a game** or **Join a game**. A console without a network (a DS) never shows it, and its program leaves the screens out (`PlatformProfile::network`).
- **Hosting** opens the table at once: the lobby shows the join code big, and the address the others type under it (the bridge's code: four letters and digits that can't be misread). The address is the one its broadcasts go out on, the Wi-Fi's or LAN's, never a VPN's (ScratchPadd's `deviceAddress`). While its port is another app's (a second Cosmic Hex hosting on the same computer), the lobby says so over the code ("No one can join yet: port 5007 is in use") and the table isn't announced; both right themselves once the port's free. It says which it was: "there's no network" (a 3DS with its Wi-Fi off), or "something went wrong" for anything else, whose cause is on the bridge's tab and in the log.
- **Joining:** a table picked from those nearby, or the host's address typed; the host's code typed (each on the keyboard with digits: `OnScreenKeyboard::Keys::WithDigits`); then Join. While it looks, the screen says where; a refusal says why ("wrong code", "the game is full", "another version of Cosmic Hex"), in as many lines as it takes, and the fields stay to fix. The last address is kept on the card.
- **Tables nearby:** a host's open lobby announces itself on the local network every second (`TableBeacon`, ScratchPadd's [beacon](../scratchpadd/network/README.md#finding-each-other-the-beacon): UDP broadcast on port 5008), and the join screen lists the tables it hears while it shows. Why each choice was made, and the open ones, are in [decisions.md](../../docs/decisions.md).
  - **What's announced** (`TableAnnouncement`): the host's name (its first 16 bytes), how many are in, the seats and the rules version; the bridge's port with it. Not the code, the address (a joiner uses where it came from), the seed or the others' names.
  - **The list:** a row a table, in the order first heard ("James (2 of 4)"), three at a time above the fields, More for the next three ("Tables nearby: 4-6 of 7"); "Listening for tables..." while there are none. A table silent for 4 s goes; one whose lobby fills or changes its seats says so within a second.
  - **Picking one** fills in its address and port (and outlines its row); the code is still typed from the host's screen (`kCodeAnnounced` off). Typing another address leaves it.
  - **Tables that can't be joined** are listed dimmed, with why: "(full)", "(another version)"; touched, the screen says so and fills in nothing (`kOtherVersionsListed`).
  - **Heard from anyone, so read with care:** an announcement that isn't a whole one (another format, cut short, bytes over, counts no table has, a name with control characters, a code that isn't one) is ignored; at most 16 tables are kept.
  - **Quiet** once the game starts or the host closes the lobby; the joiner's screen stops listening once it's in a lobby or goes back.
- **Who's in:** the host first, the others in the order they joined, each by a name no one else at the table has ("Alex 2"); the seats no one takes are bots'. Everyone sees the same list, each with "(you)".
- **The host's choices,** each a button stepping through them, as the settings' are; everyone else sees them as they are, and is told at once when they change:
  - **Players,** 2 to 4, never fewer than are in. One more device than the table seats is refused ("the game is full").
  - **Board,** one of `boardChoices` for that many: three players always a three-home board.
  - **If one drops:** wait for them (the default), or a bot after 30 s, 1 min or 2 min (`HostSettings::botTakesOverAfter`).
- **Start** (the host's): everyone rolls, ties rolling again among themselves, and the table is seated in the roll's order; every device's game begins with the roll shown as "The order of play" (`FirstRoll::ordersEveryone`), no roll dimmed: each places someone.
- **Leaving:** Leave (or B) leaves the lobby, and the host's seat frees for another. The host leaving tells everyone in the lobby at once ("the host closed the table"); a host that just goes is given up on after the bridge's quiet time, 6 s (`SeatSettings::lobbyHostGoneAfter`). Either way the screens go back to Play together, saying why.
- **In the game:** the pause menu has Resume, Leave game and Quit (a game between devices can't be restarted); the table ending (the host gone) goes back to Play together, saying why.
- **What the screens and the table say** (`TableMessages.hpp`, plain messages with no network in them): `OpenTable`, `JoinTable`, `LeaveTable`, `ChooseTable` and `StartTable` to the table; `TableNews` back (where it's got, the lobby, and once it plays who sits where), then each state as a `TableSnapshot`, the person's moves as `PlayMove`. On the wire, the lobby is one more message down to each device (`LobbyState`), sent whenever it changes.
- **Tested:** `Lobby_test` (seats, names, bots in the empty seats, the roll's order, the board for the count, the drop-out setting, another version and a full table refused, a device leaving, the host closing the table, the lobby as bytes), `LobbyScreens_test` (the screens, a table nearby picked, those that can't be joined dimmed, many a page at a time, why no one can join yet in one line, their pictures on both consoles), `TableAnnouncement_test` (an announcement's bytes, what the screens list from it, what's ignored), `FindingTables_test` (over the real UDP beacon on this computer: a joiner hears the host's open lobby, joins it where it heard it, into the lobby; the announcement follows the lobby; started or closed, it's forgotten; one whose port is taken isn't announced, and its host is told which reason it was) and `LobbyToGame_test`: a host and three that join over the bridge on localhost by the screens' own messages, from the lobby to a finished game, every device in step and never shown another's cards.

### On a Mac

The consoles' app runs on a Mac (`desktop/`): its own code in `handheld/source`, with the 3DS's screens and bots, both screens in one window (ScratchPadd's `console_screens:desktop`), the mouse on the touch panel the stylus, and a table between devices beside the one on the Mac.

```sh
bazel run -c opt //projects/cosmic_hex/desktop:cosmic_hex -- --name Lee
```

- **Several on one Mac:** each is its own person by `--name` (and each its own settings with its own `HOME`); a joiner on the same Mac hears the host nearby (each app hears the broadcasts), or types 127.0.0.1.
- **`--at LEFT,TOP`:** where its window goes; **`--size WIDTH,HEIGHT`:** how big, in points (at first, the main screen at twice its size).

#### Its own layout (Desktop, the default)

The board at the window's own size, the touch panel docked down its right edge (ScratchPadd's `DockLayout`).

- **The board:** the game's stage drawn at the window's real size, read each frame (`ConsoleScreens::stageArea`), its cameras fitted to the board's shape (`fittedTo`: a view narrower than a 3DS's screen widens the field of view, so the board's sides stay in).
- **The HUD over the board** keeps a 3DS's proportions (`TopFrame::k`, at most a 3DS's), laid out in the UI size's units and scaled to the window's points by whole steps (`Overlay::scaleSince`).
- **The HUD's top rows grow with a wide board** (the points bars, the explore badges and ROUND's hexagon): laid out at a 3DS's size up to a board 552 units across, and scaled up past it by the board's width (`desktopGrowth`, `kConsoleSizeUpTo`), never more than its height allows a 3DS's 240 units: twice a 3DS's at 1440 x 900 with UI size 1 (a board of 1,104 units), 1.7 times on top of UI size 2 at 2560 x 1440 (952 units), a 3DS's in a small window. Where they reach is measured as drawn (`topRowsBottom`), so the shows, the banners and the turn's line stay clear of them, and the cards flying to a player land on their rows where they're drawn (`CardPlaces::of`). The consoles are unchanged.
- **The words over the board grow with it by the same rule** (`desktopGrowth`): the last move and the turn's line and their bands (`lastMoveBandTop`, `turnLineBandTop` given the growth; 14 pt capitals at 1440 x 900, UI size 1, where they were 7), a banner's band, title and note (`Banner::Style::noteScale`, 1 unless set, so other apps are as they were) and the hover's words. A banner's grown band stays clear of the top rows over it and the turn's line under it, even on a short, wide board.
- **Every show over the board keeps a 3DS's proportions too** (`showArea`; the shows of a moment grow with the board, below): the cards to keep one of, a card played or a Charter revealed, a home's pay (its die, its card and its words), a discovery's words and tile, salvage's cards, the resource picker, another player's panel, Show resources' piles and action cards, cards gained and who goes first are laid out on a 3DS's screen (400 x 240 in the UI size's units) in the middle of the board, as big as a 3DS shows them, the board dimmed round them as before. A card played was most of the window high, a discovery's words several times a 3DS's. A discovered tile and the home die facing you are drawn smaller, as near the camera as on a 3DS (`facingShrink`), so they and the backdrop behind them stay in front of the board: placed by their size on the screen alone, they went beyond the board's nearest tiles. The two-screen layout and the consoles are as they were.
- **The shows of a moment grow with the board** (`grownShowArea`): a card played, the cards dealt, the resource picker, a discovery and salvage, and a home's pay are laid out as on a 3DS's screen in a show area `desktopGrowth` times as big (800 x 480 units at 1440 x 900, UI size 1; 689 x 413 at 2560 x 1440, UI size 2), centred on the board and kept between the HUD's top rows and the turn's line, so their cards grow with their words: a card played or dealt 270 x 405 units at 1440 x 900 (it was 135 x 203). Their words are on a desktop's own ladder (`showWords`, `kDesktopShowWords`: a discovery's planet 2, the heading of the moment 1.25, what a card gives and the hints 1, times the area's width / 256): at 1440 x 900, UI size 1, 44 pt capitals for the planet, 27 for the heading ("Vega plays", "Your home pays"), 22 for "+1 Water" and the hints, where they were 22, 11, 16 and 11; never smaller than the 10 pt macOS least, and the heading never smaller than what's under it. The consoles and the two-screen layout are as they were (`showWords` gives them their own sizes).
- **The views you open, who goes first and the roll grow by the same rule:** another player's panel, Show resources' piles and action cards (and your cards gained, the same piles), who goes first's words and the roll's badge are laid out in the grown show area too, so at 1440 x 900 (UI size 1) they're twice a 3DS's, where they were a 3DS's: the panel's words 22 pt capitals (they were 11), Show resources' titles and counts 14 (7), who goes first's title 44 and its names 22 (22 and 11), the roll's hexagon 100 units from its middle to a corner (75: half as big again as a 3DS's, never smaller than that where the area doesn't grow; 93 at 1,024 x 640, 83 at 1,360 x 640). The panel and Show resources are in the grown area lowered under the PAUSED band (`heldShowArea`), as far as the turn's line lets it, so on a board with room (1440 x 900, 2560 x 1440 at UI size 2) the band stays under the HUD's top rows and the HUD stays; on a board 640 units high or less the band goes to the top as before, the HUD giving way to it, over another player's panel too (in its own place it was over the panel).
- **What a card or a find gives is white on a dark band** (`caption`): "+1 Food" under or beside a home's card, and what a discovered tile gives, in white letters on a band a little darker than the last move's (`kCaptionBandAlpha`, 240 of 255 where the last move's `kBandAlpha` is 210), half a capital past their sides and a third of one over and under them. They were the words' pale grey (226, 232, 244), a find's a softer grey (200, 208, 222), straight on the dimmed board, where a bright tile under them took them in. A console's are as they were.
- **Big words sharp on a Retina screen:** a desktop draws Orbitron from a copy of its own (ScratchPadd's `Font::orbitronDesktop`): the 3DS's six sizes (1 to 3.125, the very same letters) and five bigger ones (4, 5, 6.25, 8 and 10), and each word's letters come from the size nearest the pixels they're drawn at (`overlayVertices` given the screen's pixels a point, a Retina screen's 2). At 1440 x 900, UI size 1, on a Retina screen a heading of the moment (27 pt capitals) was the 3.125 size magnified 2.5 times, a discovery's planet (44 pt) 4 times and what a card gives (22 pt) twice; now from the 8, the 10 (1.25 times) and the 6.25 (its own). Its atlas is 1024 x 1024 (1 MiB in the program; 5.3 MiB of the GPU's as RGBA with its smaller copies, where the 3DS's 512 x 256 took 0.7). The consoles never build it, and the 3DS's font is unchanged.
- **A home's pay grows its show area down with its die** (`homePayFoot`): the die facing you is bigger than a 3DS's show has it (1.3 times its size on the board), so on a desktop the show area reaches down under it as far as the turn's line, and the die's card keeps the size it has under the die at its smallest (68 x 102 units on a board 400 units or more across), what it gives under that. In the 3DS-sized area alone the card shrank as the die grew: under the move's close-up 51 x 76 at 1440 x 900 (UI size 1), 29 x 44 at 2560 x 1440 (UI size 2), 23 x 34 on a 1,024 x 640 board, its die held back there to 1.02 times its size on the board; now 68 x 102 on each, the die 1.3 times. With the show area grown (above), its card grows too: 148 x 222 units at 1440 x 900 under the close-up, beside a die of 264. Whose home pays sits above the die's near end as it's drawn (`homeDieNearEnd`: turned towards you, that end is nearer the camera, so drawn bigger and higher than the die's middle), half a capital clear of it (`kHeadingGapCaps`); it was on the die's top under the close-up. On a short board under the close-up, where what the card gives under it would leave the card less than 0.6 of the die's across (`kCardShareOfDie`), the words go beside the card, a capital's height from it (`kBesideGapCaps`), and the card is never smaller than a 3DS's (91 x 137 units beside a 245 die at 1,024 x 640, 74 x 111 beside 207 at 864 x 540). The die is 1.3 times its size on the board on every desktop board at least a 3DS's width: kept under the HUD's top rows where that leaves it its size, and on a short board under the close-up (640 units high or less) up into their room, the rows faded out while it faces you and back in as it goes home: 1.3 times at 1,360 x 640, whose taller grown rows held it to 1.10 kept under them, and at 800 x 500 (1.24 before). Its card keeps its size (74 x 111 units beside it there), bigger than a 3DS's. Narrower than a 3DS's board, it gives way a little, never below its size on the board. The consoles are as they were: their screen is the show area.
- **On a board narrower than a 3DS's** (UI size 2 in a 1440 x 900 window: 392 units across) the shows fit the board, from under the HUD's top rows (`topRowsBottom`: ROUND's word, the badges, the points bars) down to the last move's band, so their titles are never over the points bars nor their cards under the band. Where that would leave less than a 3DS's height, the room at the top gives way.
- **Show resources over the board:** the piles and the action cards are in the board's middle, inside its show area; the action cards laid out as on a console (`heldCardsLayout`): one card for each kind held, with how many on it past one in the same badge, the cards as big as a 3DS's (44 units wide) where the height allows, their short titles on one line, or on two lines taking turns where one won't keep them apart (seven kinds on a board narrower than a 3DS's, as UI size 2 gives in a 1440 x 900 window), all on a dark band so a bright tile doesn't hide them. Every copy was its own card before, so a big hand ran far past the piles and off a narrow board. The PAUSED band goes just above them (`heldBandTop`); on a board with no room there (UI size 2 in a 1440 x 900 or 1024 x 768 window), across the top of the board, the HUD fading out under it as on a console (`hudGivesWayToHeldBand`). It went where banners are, over the tops of the piles. A banner sweeping while it's open ("Cygnus chooses a home") is across the board's middle: where its band would be over the tallest pile's top, the piles (and your cards gained) stand lower, that top a little under the band, as far as the board's foot allows (`pilesLowered`; the turn's line and the last move are out while they show), and the action cards keep their place: 57 units lower at 1,024 x 640, 67 at 1,360 x 640, 31 at 1440 x 900. A console's piles are as they were.
- **The results over the board** (`ConsoleScreens::touchOverStage`): once a game's won the touch panel's results come out of the dock to the board's middle at the UI size, the game's last board dimmed behind them, where the consoles show the title scene above them; the dock's place for the panel is left empty, the log still beside it. Where the board's too small for them they stay in the dock (a folded dock: over the window's middle). While they're there the HUD's who-won words at the board's middle give way (`hudWinner`): the results' own headline says it, and the words sat on their Total row; through the win's celebration before them they show as before.
- **A softer look than the consoles':** a dark outline round the pieces, more ambient light and a cool fill light from the other side (`kOutlinedPieces`, `kSofterLight`; a console keeps its own).
- **The dice roll on the table** (`TableEffects.hpp`): the roll's two dice are thrown onto the 3D board itself, not onto the glass over it: the dice's tray (`DiceTray`, its physics, seed and faces as before) laid on the board where the camera looks as they're thrown, across its view, about three and a half hexes wide, its walls unseen (`trayOnTable`), staying there if the camera moves. They're outlined as the pieces are, and they leave as a console's do, pulled under the roll's badge and warped up into it (`RollExit`: [Animation](#animation)), their shadows going with them. The badge is in the middle of the board's grown show area, the same place whatever the throw, a hexagon as a 3DS's is in it (twice a 3DS's at 1440 x 900), never smaller than half as big again as a 3DS's, words and all (`rollBadgeOnTable`); it was over the dice, wherever they landed, at a 3DS's size. The two-screen layout keeps the glass, as a console has it.
- **Who goes first's dice on the table too:** each player's die thrown down its lane onto the board, the lanes laid just under the words so no die lands behind them (`trayUnder`; their walls faint lines on the board), outlined, with soft shadows; the title, names and numbers over a dark band at the top of the grown show area, the names evenly apart whatever the board's size, and who goes first and the order of homes and ships over one at its foot once the dice are read, the board under both still seen (`drawFirstRoll` given the table). The numbers are the game's, as before.
- **A banner stays on the board:** its words are cut at the board's sides as they sweep in and off (ScratchPadd's `Banner::draw`), as its band is; they crossed the touch panel docked beside it.
- **The dice bounce off the pieces** (`TrayObstacles`): the stations, colonies, ships and the blockade standing where the dice roll are boxes in the dice's tray as tall and wide as each piece (`obstaclesInTray`, found as the dice are thrown: `GameShows::Hooks::diceObstacles`), so a die hits a station and rolls off it, never through it. The roll is what the same seed throws with nothing in the way: rehearsed unseen in the empty glass, then the dice thrown among the pieces with their numbers turned to show it, as a host's roll lands between devices (`RollDice::throwFrom`'s obstacles; `RollDice_test` throws 40 seeds both ways, the rolls the same and most throws' paths not). Who goes first's numbers are the game's anyway (`DiceInTurn`).
- **The tile faces drawn at the window's size** (`SharpFaces`): sharp at any window, UI size or zoom, where a 3DS's 64-pixel faces were magnified. The size is the power of two at or over the nearest tile's pixels (128 to 512), changed when a tile outgrows it or shrinks under two fifths of it (`FaceSharpness`); the faces are drawn again a few a frame (as many pixels as two of 256: a face of 512 about 5 ms), shown as they were until all are ready, and the latest two sizes kept, so zooming back is instant. They're the consoles' very drawings (`Art::recipeOf`), only sharper: no detail of a desktop's own.
- **Dust and shadows on the board:** a small puff of dust where a die hits the board (`FloorHits`: a die falling fast that stops near the floor, at most one a die every 0.12 s) and a slightly bigger one where a ship lands at the end of its move (as it touches down, in the close-up's beat when the move is shown close); soft round shadows under the stations, colonies, ships, the blockade, the winner's ships and the dice, wider and fainter the higher each is (ScratchPadd's `effects`: `Puffs`, `ShadowBlob`). Brief and quiet, and none with Animations Off. A 3DS has the ship's puff and the shadows too (its dice are on the glass); a DS's program has none of it, but in its measuring build (`cosmic-hex-ds-watch-effects`).
- **The touch panel** is docked at the top right at the UI size, one point (or two) to its pixel, the mouse on it the stylus.
- **The other players, open under it:** a row each (the dock's second panel, `PlayersPanel`), in the game's own pictures rather than words: the name in their colour and their points as the HUD's dashes; their resource cards and action cards face down in the cards' backs, the row's height at its right end, each card edged bright (silver, gold) and fanned up to four, the count beside, one back greyed for none; their explorer badges as the HUD's; their ships as the map's darts, their stations and colonies as the board's pieces from the side (a box; a taller box with a roof), each with its count; the row of whoever's turn it is outlined, as the HUD's points bars are. Only what everyone may see: how many cards, never which. Drawn again whenever what it shows changes (`BottomScreen::panelKey`), so a trade or a steal mid-turn shows at once. Read-only: Other players (the button, or Tab) still opens the full panel over the board, with their planets and Charters.
- **The log under that:** the turns, the latest first, always in view (the dock's third panel), drawn again as each turn ends (its key the turns ended in all, `TurnLog::ended`; the count it kept stops at the eight turns kept, and the panel stopped with it from the third round).
- **Only in a game:** on the title, the setup and the other menus before a game the dock holds the touch panel alone; the other players and the log come back with the game, drawn afresh (`ConsoleScreens::hidePanel`). They were two empty boxes under the menu. The touch panel's screens (`BottomScreen`) are one brain: the panels shown beside its main screen are a list in one place (`kDockPanels` in `ScreenLayout.hpp`), each drawn from the same state (`BottomScreen::drawPanel`); a console shows its main screen alone.
- **A column taller than the window:** a panel after the touch panel that would run past the window's foot is cut short there, its top part shown (the log's latest turns), or left out with less than about three lines' room (`DockPlan::leastShown`). Only UI size 2 in a window under about 1,150 points high comes to it: in a 1440 x 900 one the log shows its heading and latest lines.
- **`--ui-size 1|2`:** points to a panel's pixel and the HUD's.
- **The UI size by the screen:** none chosen (on the command line or in `window.txt`), the window opens at 2 on a screen whose work area (less the menu bar and the Dock) is at least 2400 x 1300 points, a 27-inch display's 2560 x 1440 or more, and at 1 on smaller ones, every MacBook's own screen among them (`uiSizeFor`); a new window at 2 opens 2304 x 1240 points, its board still twice a 3DS's across at that size. A size chosen is remembered and wins; one picked by the screen isn't kept, so the window follows the screen it opens on. A recording opens at 1 unless asked.
- **A small window** (under 1100 x 700 points) folds the dock: the board takes the whole window and the **Panels** tab at the top right opens the touch panel, the other players and the log (as far as the window has room) over its edge, and closes them.
- **The Panels tab under the badges:** the HUD's badges and their word stay clear, the tab under them (`Window::cornerKept`, from `badgesBottom`: as low as they reach on a 3DS's widest board; and as the board grows past 552 units, lower with them: `Window::cornerGrowsPast`, `cornerKeptOn`).
- **`--layout desktop|two-screens`:** this layout (the default) or the two screens below; remembered with the rest (`layout`, and `ui-size` once chosen, in `window.txt`). Changing it takes a restart.

#### The two screens (Two screens)

The game keeps its two screens as on a console; the window only shows them.

- **One big, one small:** the main screen big, the other beside it (or under it, in a tall window) at half its scale, rounded down, like a minimap, with the **Swap** button under it (to its right, under the big one). The small screen and its button are centred along the big one's side. The top screen is big at first.
- **The small screen's size, a setting:** `--small-scale half|same|1..8`: half the big one's scale (rounded down, the default), the same, or that many points to a console pixel; never bigger than the big one. No key: it's set once, and remembered.
- **Only the person changes which is big:** the Swap button or **X** swaps them; a click on the small touch panel makes it the big one (the click itself touches nothing, so the next one does). Nothing follows the game's action by itself.
- **Touching:** a press on the big touch panel touches it, at the console pixel under the mouse, for as long as it's held over it; a press begun elsewhere touches nothing.
- **Side by side:** **V** shows both at the same scale, next to each other or one over the other, whichever lets them be bigger (and back); the main screen first, no button.
- **The small screen hidden:** **C** hides it, the big one taking its room (and shows it again); the Swap button stays.
- **Whole-number scales:** each console pixel is a square of whole screen pixels (nearest-neighbour), the rest of the window a dark border; resizing picks the largest scale that fits.
- **`--screens top-big|touch-big|side-by-side|top-only|touch-only`:** how they're shown at first (top-big by default).
- **It opens as it was last closed:** its layout and UI size, which screen is big, side by side, the small one hidden, its size, and the window's size and place, kept in `window.txt` in the app's files folder (`~/Library/Application Support/cosmic_hex/`, lines of words a person can read and change: `big top`, `arrangement big-and-small`, `small shown`, `small-scale half`, `size 1144,496`, `at 80,60`). The command line's `--at`, `--size`, `--screens` and `--small-scale` go over it. A line not understood is left out; a place on a screen since unplugged is ignored.
- X, V and C are the window's, not passed on to the game (so in this layout C hides the small screen rather than opening your cards).

#### Keys and the mouse

The game's commands each press the game's own button where it is, as a touch there would, so the rules check them the same way (`DesktopKeys.hpp`):

- **Space:** Roll. **Enter:** End turn (on a choosing screen, or with a place chosen, Confirm).
- **B, T, C, L:** Build, Trade, Cards, Log; the same key again closes it.
- **Tab:** the other players, then the next one. **Esc:** pause, and on again. **Home** or **H:** the board's view back as the game has it.
- **Right click:** Back.
- **A click on the 3D board** is a touch on the map there: the spot under the mouse (`BoardPick`: a ray from the camera to the board's plane, then the hex and its nearest corner, as `BoardPicture::at` gives a touch), so choosing a ship, a place or a corner works on the board itself, in either layout. A press that moves away before it's let go isn't a click.
- **The wheel** zooms the board from the whole of it down to about three hexes, toward the point under the mouse; **a right-drag** orbits it (up to 25 degrees either way, and from 35 to 70 degrees above it; up raises the eye toward overhead); **Home** (or **H**) puts it back as the game has it. Once you've moved it, the camera stops following the corner you choose until Home (`ViewControl`).
- **Hovering over the board** rings the hex under the mouse and says what it is by the pointer: a tile's kind, what it gives, its number and the dice's odds ("Gas giant: Fuel on 6, 5 in 36"), a tile not yet discovered, a home, deep space and what was found there.
- Off the game (the menus, paused), Space and Enter confirm and Esc goes back.
- The rest of the keyboard is the pad's: the arrows the D-pad, K Confirm and Backspace Back, J and I the other face buttons (I held zooms the map), WASD the stick, Q, O, E and U the shoulders.
- **A demo that plays itself** (`DemoRunPadd`, the app's own: a 3DS's demo builds run it too): `--demo host --code K7QM --people 3` hosts with that code and, once three are in, sets three players, a bot after 30 s and starts; `--demo join --code K7QM` picks the first table it hears nearby, types the code and joins (with `--address 127.0.0.1`, it joins there instead, whatever address was used last); then the scripted player takes their turns. `--after SECONDS` waits before the first tap. The taps land where the screens' own buttons are (`TapScreen`, `PlayByScript`, `ThisRun`: messages that drive the screens from outside, the desktop's and the demo builds' alone).
- **`--record FOLDER`:** the window as PNG frames in that folder (made if it isn't there), ten a second whatever the game draws at, as it shows the screens (`--screens` and `--size` set it, as nothing clicks): drawn hidden and read back, so a recording needs nothing of the desktop's own screen. At the window's size in points (half a Retina screen's pixels across). A recording neither reads nor keeps `window.txt`, so it's the same every time.
  - **`--record-as stacked`:** the two screens stacked as a 3DS has them instead (the top screen over the touch screen, centred, each console pixel two of the frame's: 800 x 960), however the window shows them; it needs `--layout two-screens`, as the app's own layout has no console's screens; `--record-as window` is the default.
- Built for the Mac only (`target_compatible_with`), and tagged `blender` for the title's rocket.

### Between a Mac and a 3DS

The 3DS app plays between devices over its Wi-Fi as the desktop app does: the network padds and `net_play` are in its program (listed in `main` for a 3DS alone; a DS's program has neither). Either hosts for the other.

- **A 3DS hosting** shows its own address in the lobby (soc's `gethostid`) and announces its table to its network's broadcast address (`SOCU_GetIPInfo`'s); a Mac joining picks it from the tables nearby, or types the address.
- **A 3DS joining** lists the tables it hears, as a Mac does, or takes the host's address typed (the Mac's lobby shows the one its broadcasts go out on).
- **Demo builds** that play a game by themselves (`DemoRunPadd`, as the desktop's `--demo`): `cosmic-hex-3ds-demo-host` hosts with the code K7QM and starts once two are in; `cosmic-hex-3ds-demo-join` picks the first table it hears and types K7QM. With the Mac's `--demo join --code K7QM` or `--demo host --code K7QM --people 2`, a game plays itself end to end.
- **What only hardware can say,** in a debug build's log (`bazel build -c dbg`, read with `tools/console_log --3ds ADDRESS` on port 5005): as it first hosts or looks for tables, its beacon's check of the network (soc's broadcast address, whether a socket with no port sends to it, whether port 5008 is listened on and shared, whether a read with nothing there returns at once, whether its own broadcast comes back), then each minute what the beacon's passes cost ([the beacon's log](../scratchpadd/network/README.md#finding-each-other-the-beacon)). The Mac's log says the same of its end.
- **In Azahar,** whose sockets are the Mac's own, with the demo builds: the Mac hosted, the 3DS heard its table nearby and joined it, and the game played to its end, the same result on both (a shared win, 12 points each). The 3DS hosted and the Mac joined it and played on. Azahar's `SOCU_GetIPInfo` gives the Mac's route outside, so with a VPN on the 3DS's "broadcast" went to the VPN's address and the Mac heard no table: the Mac joined by typing 127.0.0.1. Not yet tried on a 3DS.

### Starting a game

1. **The board comes down** to the game's view on the dice's curve, while the bottom screen fades from the menu to the map.
2. **A moment to look at it:** 2 seconds (A goes on at once).
3. **Who goes first** fades in over it (`FirstRollShow::appeared`). Each player rolls a die, those tied for the highest rolling again (`TableGame::firstRoll`), thrown with the physics dice (`Dice::DiceInTurn`):
   - each player's die, smaller than the roll's and in their colour, goes down its own lane from the top under their name, walls between the lanes (`DiceLanes`), settling on its number before the next is thrown, a quarter of a second after (A throws the next at once);
   - the number slides up into place under the name and settles (clipped to a window, `Overlay::clipText`);
   - those tied throw again in a fresh glass, half a second after the last die landed: the last round's dice warp out first (0.25 s: `WarpOut`, [Animation](#animation)), then the tied players' dice are thrown together, each number coming up as its die lands (`DiceInTurn::ready` and `throwReady`: each throw rehearsed while the last round's numbers are read, a frame apart, as a rehearsal is a moment of a DS's time: readied during the dice's going, the DS skipped it);
   - then each player hops into their place in the order (a wind-up, a hop, an overshoot, one after another; those already in their place hop where they are, so the order is always shown), 1st to 4th under them;
   - only the highest roll counts: the rest take their turns round the table from the first, so a tie below the highest isn't thrown again; once all have landed their numbers dim and the screen says "the rest follow round the table" (between devices the roll orders everyone: no number dims, and it says so).
4. **The starting hands:** each player is dealt 3 random resources (the agreed rules' `startCards`), one card at a time round the table from the first player, each flying out of the ROUND hexagon to its player ([Animation](#animation)).
5. **The start's placing:** in turn order each player chooses a home not yet taken and puts their home colony on one of its corners; then, in turn order again (or back, by the ships' order setting), their ship on a corner in open space. On your turn the places are marked, a touch shows the piece there, and Confirm (or A) places it (B, or touching it again, takes it back). With the start move (the agreed rules), your ship's moves are marked at once after it's placed (a fuel's reach too, when the first round allows it), and it must move. How to play's "The start" page says the start the settings play.

### Playing a turn

The bottom screen (`BottomScreen`) is the board with its buttons (`BoardButtons`, icons from `art/icons`), each only when it can be used:

| Button | Where | What it does |
| --- | --- | --- |
| Show resources | top left | Your cards on the top screen, sliding in, and back off when closed |
| Other players | top left | A tab for each other player; the top screen shows what everyone can see of them ([below](#the-top-screen)) |
| Log | top left | The last few turns, each in a line, the latest first ([below](#the-turns-told)); usable once a turn has ended |
| Build | top right | The build screen: each row buildable, or red with why (`BuildMenu`, from the rules' own legal moves); its cost as the resources' card icons, each you lack dimmed and underlined in red, and what it gives ("+1 point", "explores, settles") |
| Trade | top right | The trade room ([below](#trading)) |
| Cards | top right | Your action cards and Charters, what each does and why one can't be used now (`CardChoices`): Play plays one, Reveal shows a Charter |
| Roll | bottom left | Throws the dice; once thrown it fades away as End Turn fades in in its place |
| End turn | bottom left | Ends the turn: an arrow round to itself, in its own colour |
| Confirm | bottom right | While placing (the start's pieces, a build, a ship's move): the green check puts down what you've chosen, as A does. Kept apart from End Turn, so a double tap can't end your turn |

On the board:

- **Touch a corner** to select it: the pointer goes there (the hex, outlined, when moving the blockade); touching the same place again puts the pointer away. So does touching a place chosen to build on or move to again (or B): it's put down and the pointer with it, not back to the ship, an earlier touch or the place nearest the middle, until the next touch or press (`BottomScreen::pointerPlace`). A touch picks the corner nearest it. The game's camera follows it, sliding the board to centre the corner without zooming (`CameraFollow`), and back when nothing's chosen; with one of your ships chosen the camera comes close to the corner too (the Zoom setting allowing, [Animation](#animation)).
- **The board's pointer** (`CornerPointer`): a white chevron, turning and bobbing over the corner in focus on the top screen. It fades in gently when the game wants you to choose on the board (placing at the start, where a build goes, a ship's moves) and fades away while pieces move, banners and shows play and turns end; it glides from corner to corner as the focus moves. It points at where the D-pad has taken it, else the ship touched, else what you've touched, else the place nearest the board's middle; once put away (a chosen place touched again, or B), nowhere until the next touch or press.
  - **It taps what you choose:** a small lift first, a quick drop onto whatever stands on the corner (a ship, a station, or the board itself), the dust a new building raises where it touches, and a settle back up (`CornerPointer::tap`).
  - **On the flat map** it's a still, flat chevron over the same corner (`BoardPicture::Marks::pointer`).
- **Build:** choose a row on the build screen and press Build, and you're back on the board with where it can go marked (a station's: the ships that could settle; a ship's: your colonies); the only place, when there's one, is chosen already with the pointer on it. Touch a marked place to choose it (again to put it down, the pointer with it), then Confirm or A builds it there. A card has nowhere on the board, so it's bought at once.
- **Two of your ships on one corner** (a new ship on its colony, under one that has moved): a touch chooses the one that can still move.
- **Move a ship:** touch it, and the pointer goes over it, and where it can go is marked on both screens, the moves that take a fuel told apart (orange rings on the top screen, outlined squares on the map; the rest highlight-coloured rings and filled dots). Touch a marked corner to choose it (again to put it down, the pointer with it, the ship's moves still marked), then Confirm or A to move it there; touch anywhere else and the ship is put down and the pointer goes there. After the roll the turn's offers to players are open (the trading phase), and a ship can still be moved: choosing where ends the offers first, as building does. A ship that can't move says why (roll first, or it has moved this turn).
- **The blockade** (a 7, or an Enforcer): the planets it can go to are outlined on both screens and the pointer sits in the middle of the tile; touch one to choose it (again to put it down, the pointer with it), then Confirm or A, and then whom to steal from if more than one player is there. With no planet turned over yet it has nowhere to go: the game says so and goes on by itself.
- **Whose turn:** while it isn't yours, the band at the bottom screen's foot (where the placing's hint goes) says whose turn it is, in their colour ("Vega's turn"); a tapped button's message takes its place for a moment.
- **Banners:** a banner's words sweep in, hold for 2.6 s to be read, and sweep off (ScratchPadd's `Banner`).
- **Banners wait their turn:** one that comes while another sweeps is queued, and comes in on its own band once that one has gone and a 0.3 s gap with none (`BannerQueue`, `kSecondsBetweenBanners`), in the order they came; "YOUR SHIP'S FIRST MOVE" ran straight into "ALTAIR'S TURN" on one band. A choice's CHOOSE A RESOURCE still waiting is dropped once the choice is made, and an offer's banner waiting is replaced by a newer offer's, as before. Each queued banner adds about a second against running on (its band going off, 0.4 s, the gap, 0.3 s, and the next band coming in, 0.35 s: `Banner`'s own times).
- **Your roll:** when the dice wait for you, the banner says ROLL THE DICE (on the turn's band if it's still up) and stays until you roll, then goes the usual way; B skips the turn's banner straight to it.
- **A new ship moves off its colony the turn it's built** (the agreed rules): until it has, End Turn shows dimmed, and touching it says to move the ship first.
- **The D-pad plays the board too** (`BoardFocus`; the review's "the board can't be played with the buttons"): every board action can be made with the buttons alone, as by touch, on both consoles through the same layout.
  - The D-pad moves the pointer between what you can choose on the board now: your ships that can move; while placing, the marked places (the blockade's planets); and the board's usable buttons. Each press goes to the nearest one the way pressed (within 45 degrees of it if there is one, else the nearest along it: `ScratchPadd::Buttons::nearestToward`, the same step the choosing screens' buttons take). The first press steps from what's chosen, else the ship taken up, else the screen's middle.
  - On a place or a ship the pointer is drawn as for a touch (the chevron on the top screen, the flat one on the map, the camera following); on a button, the button is outlined as the choosing screens' focused buttons are.
  - While placing, each marked place the pointer lands on is chosen (the piece shown there), so A places it; A on a ship takes it up (its moves marked); A on a button presses it, as a touch does.
  - B puts down what's chosen and the pointer with it, then (a build or a ship's move) goes back to the board, then puts the pointer away; a touch takes the pointer's place, the next press stepping from what it chose.
  - While your roll waits, A throws the dice unless the pointer's on another button (A presses that one); the board's buttons work then, as touched.
- **Drag** to move the board when zoomed in; **X held with R and L** zooms in and out (L and R alone are left and right on a choosing screen).
- **B** takes whatever is animating straight to its end ([Animation](#animation)).

The choosing screens (`ChoiceScreens`, drawn on a `Canvas`) take the board's place when needed:

- **Their buttons** (Back, Decline, and the green one that goes ahead: Build, Take, Steal, Play or Reveal, Keep, Trade or Offer, Accept) are a `Buttons` panel at the screen's foot (`ChoiceScreens::ActionButton`): a touch makes one glow and sink a moment (`ChoiceScreens::Press`, kept by `BottomScreen`), and the green one has the D-pad's focus once it's ready, as A presses it. Take shows dimmed until enough are picked. The trade room's minus under each card is a small button too.
- **What you choose from** (the build rows, the resource cards, the players, the cards) are items in a list, not buttons: outlined in amber when chosen, in the buttons' own row colours.

- **The resource picker** (`Pickers`): the home's pay and salvage open it by themselves; the Cartel and the Supply drop open it from the cards screen. The card in focus is the pick, and Take always shows (A takes it at once).
  - **Each choice opens afresh:** a home paying 2 is two choices in a row, each opened anew (nothing carried over) and saying how many are left ("(2 to choose)"; `ResourceChoice::left`, `sameAs`).
  - **The top screen:** the CHOOSE A RESOURCE banner first, for each choice; once it's gone, the card in focus big, sliding in from the side you moved to, its name fading in, with what you could build with it, dimmed if even with it you couldn't (`PickShow`, `drawPick`).
  - **Its cards come up as it opens,** one after another from below the screen, on the shows' clock (`CardsShow`), so Quick, B and Animations Off pace them as every show.
- **Salvage** (a find giving resources of your choice, `Settings::salvageResources` of them):
  - The find's discovery shows as any find's; the picker waits until its words are in, then comes up (`DiscoveryShow::choiceStillToShow`, `BottomScreen::setChoiceWaits`).
  - Every resource is picked on one screen, the same one more than once if wanted (tap it again); nothing is picked to start, and Take stays dimmed until all are.
  - Take sends a `TakeSalvage` for each card, in the order picked: the first at once, the rest as the rules allow each (`ResourceChoice::movePerPick`, `movesFor`, `BottomScreen::nextQueued`).
  - On the top screen each card picked comes up from the bottom over the find's tile, side by side, drawn as every card is at 2:3, as large as fit between the find's name and what it gives (`salvageCardWidth`, `salvageCardMiddles`), the find's words dimming so the cards can be seen; changing a pick changes its card. Once taken, a moment to see them, then they fly to your hand (`CardPlaces`), one after the other (`SalvageShow`, `drawSalvage`).
  - The find's tile waits, facing you, until the cards have landed, then goes back down (`DiscoveryShow::release`); the game is let go while the choice is made and held while the cards fly (`GameShows::updateHolds`); the cards take the stage as the other shows over the board do, and the scripted runs log them as `salvage`.
  - A bot's salvage plays the same, its cards coming as its moves do, a little faster (`SalvageShow::kBotPace`); "Choosing..." shows until its first pick (not under a banner, whose band is over the same place).
  - B, Quick and Animations Off act on it as on every show (the shows' clock).
- **The player picker:** whom to steal from, when the blockade stands by more than one player, each by name in their colour.
- **Keeping a card:** after buying, the two cards dealt are thrown onto the top screen and turned over one after the other, their words on them, and the choice opens by itself once both have turned over.
- **The cards screen and the keep screen show whole cards** (`cardsLayout`, from the screen's size and the font's lines): the heading at the top, the chosen card's words over the buttons (why it can't be used, its title, three lines of what it does), and the cards between in as many rows as make them biggest: a DS's 56 wide for up to four (67 on a 3DS, its font's taller lines), 27 on a DS for eight in two rows. A card's short title is on its band as it fits (`CardFace::titleToFit`, every card view: whole, or an action card's cut short with a "." as "Suppl.", or none on the smallest cards; a resource's whole or none), so no title runs past a card's edge.
- **Shipyard Surplus** is played by touching a colony.

Debug builds keep the old list of moves behind a button (under Other players), off at first.

### Trading

The trade room (`TradeRoom`):

- a tab for the bank and each player (players while the turn's offers are open);
- your cards to give and get as whole cards, 2:3 as every card (a touch adds one, the minus on its foot takes one back; its count in its art band's top corner, under the title band, so the name always shows; how many you hold, "of 4", on the give row's feet), your own on the lower row, as a hand is held;
- laid out from the screen (`tradeLayout`): the tabs at the top, the deal on a line over the buttons, and two rows of five cards between, under their labels, as big as fit (a DS's 48 wide at most; 36 on a DS, 44 on a 3DS); the same code on both consoles, no console's own numbers;
- the deal in words, and why not;
- Trade with the bank (ending the turn's offers to players first), or Offer to a player;
- an offer to you, or a counter to yours, opens it by itself, with Accept and Decline, a counter's changes in amber; A accepts and B declines, as the buttons do; left and right move the focus between Counter, Decline and Accept, A pressing the one in focus;
- **by the buttons alone** (`ChoiceScreens::TradeFocus`): on the tabs, left and right choose the partner and A makes the deal, as ever; down goes to the row to get, then the row to give (left and right along it, the card in focus underlined; A adds one, B takes one back, or with none of it picked goes back), then the buttons at the foot (the go button in focus once the deal can be made, left for Back);
- its arrival is announced: a banner on the top screen in the offering player's colour ("VEGA OFFERS A TRADE", or "VEGA COUNTERS", with the deal: "2 Fuel for your 1 Water"), as the turn banners look; the banner waits its turn as every banner does, and the trade screen slides down over the board once its words have settled, and is in place before they leave (`TradeArrival`); a touch or a button as it comes down puts it in place and does nothing else, the banner sweeping on, its words read whole (`GameShows::tradeScreenInPlace`; it took the banner off as B does, a flash of a frame or two); B still takes both to their end;
- B skips the banner and puts the screen in place at once; Quick runs both twice as fast; with Animations Off there's no banner and the screen is there at once; a touch or key while the screen is still coming puts it in place and does nothing else (nothing on it is pressed unseen);
- an offer to you can be countered (Counter, in Back's place; touched, or left to it and A): the trade room's own cards, headed "Your counter to Vega", start from the offer turned round, Counter sends it and Back returns to the offer; the offerer then accepts or declines (the rules allow one counter an offer, and a counter to yours can only be accepted or declined);
- a bot may counter your offer when it won't take it as it is (one of what it's short of for one of what it can spare: `counterOffer`); bots never counter each other, so the simulations play as measured.

Choices are marked in the palette's highlight colour.

### The turns told

Each turn is told in a line once it ends (`TurnLog`, from the rules' `deedOf`):

- **The line:** the player's name as the moves' words name them (star names, "You"), then what they did in a few words each: "Lyra: built a station, traded 2 fuel for 1 water", a trade with a player as the offerer's deal ("traded 1 food for 1 minerals with Vega"), the same deed twice counted ("moved a ship x3"), a turn with nothing done "passed". The home's income, the dealer's draws, offers not taken and the turn's end are left out; the start's placing isn't a turn here (its banners say whose it is).
- **As a bot's turn ends:** its line shows on a dark band of its own just above the last move (the name in the player's colour) for 3.5 s on the game's clock, fading in and out, so a Quick bot's turn's line goes twice as fast and a held game keeps it; the game doesn't wait for it. Your own turn's isn't shown (you made it), nor the game's last (the results follow).
- **The log** (the board's Log button, under Other players): the last 8 turns, the latest first, each wrapped to the screen, as many whole turns as fit above Back; up and down through them, B, A or Back closes it. Open, it holds the game, as the other views do.

### The results

Once the win's celebration is over (or skipped), the touch panel shows the results (`ResultsScreen`, drawn by `ChoiceScreens::drawResults`, one layout scaled on both consoles), the stage the title scene with who won:

- **Who won**, or who shared the win (a tie on points: `PlayerNames::winLine`), at the top.
- **Each player's points by where they came from**, in a column under their name in their colour: stations (every station 1, a colony being one), colonies (a colony's second point), the titles (Core Control, the Galactic Embargo, Imperial Dominion), badges, Charters revealed, and the total (`PointSources`, the rules' own tally, which the simulator's uses too); a source with none dim, the winners' totals amber.
- **The Charters still held hidden**, each player's under their column, turned over one after another from their backs (`CardFace::turnOf`, as every card turned over; each starting a quarter second after the last, so they overlap), at the Animations pace (face up at once with animations off).
- **A hidden Charter said in words:** one is chosen (the first at first, outlined in amber), and once face up a line at the foot beside Title says whose it was, which, and whether it was met ("Atlas: Occupier, not met"), as on a DS the cards are too small to read; left and right, or a touch on a card, choose another (`ResultsScreen::touch`, `ChoiceScreens::hiddenWords`).
- **On to the title:** a tap anywhere else, A or B; up and down put the D-pad's focus on Title (bottom right), which A then presses.

### The top screen

The board in 3D (stereo with the 3D slider on a 3DS), with the HUD over it (`Hud.hpp`):

- **The board as big on a DS's top screen as on a 3DS's:** a console's cameras are fitted to the screen shape they were made for, 5:3 (`fittedAspect`), so the DS's 4:3 screen shows the board as high as a 3DS and a little less of it at the sides, the homes just inside them. Fitted to its own shape, its view was a quarter wider and the whole board was drawn at 0.8 of its size (each tile with about a third fewer pixels) from 2026-12-09 to 2026-12-22. A desktop window still fits its own shape (`BoardView_test`).

- each player's points as a row of dashes (`PointsBars`: a dash a point in their colour, grey to the target); the turn's row outlined in turquoise, the outline easing from row to row as turns change;
- beside each row its player's initials in their colour on the left (the fewest letters that tell the players apart: `PlayerNames::initialsOf`) and their points as a number on the right; your row marked by a small white arrow before your initials and a brighter number;
- a point or badge just won pops in, growing past its size in white and settling, several one after another (`ScorePops`), each with its note ([Sound](#sound));
- the round and your badges in the corners (an explorer badge: a yellow star in a yellow hexagon, `drawBadge`, the same on another player's panel; an empty slot a dim outline);
- the final round (someone has reached the target and the round plays out): the ROUND hexagon turns amber with FINAL under it; a FINAL ROUND banner in amber says who reached the target and with how many points (none when no one has a turn left in the round), and each turn after it is announced as that player's LAST TURN;
- the last move in words, naming players as everything else does (star names, "You" for you, the verb agreeing: "You build a station", "Vega steals 1 water from you"; a steal's card named only to the two players; a bank trade with its count), on a dark band of its own across the screen's foot, cut with "..." to the screen's width; not shown while your hand's cards rise over it, nor under a view you opened;
- a bot's turn told in a line as it ends ([below](#the-turns-told));
- who won;
- the whole HUD fades out (0.2 s, slow in and out) as a discovery, a home's pay or another show takes the stage, and back in as the tile or the home's die starts back to its place, or as the show ends (`GameShows::hudShown`, `Fading`); on a console, and on a Mac's board too low for the PAUSED band above Show resources' cards, it fades out under Show resources too, with its cards ([Animation](#animation)).

Each tile shows its face, and a turned-over planet its number on a round chip ([Art](#art)). Players have names (`PlayerNames`): yours is your console's owner name ("You" when it has none), the bots' are stars, a different few each game; banners, tabs and the trade room say names. The game's names for its things are in one table (`GameWords`).

**Another player's panel** (`OtherPlayers`): points, cards face down, badges, ships, stations and colonies (drawn as the board's pieces), the planets their stations touch with their numbers, revealed Charters.

- **Opening and closing:** it slides down and back up (0.45 s, the Gentle curve); on a DS the board under it holds frames near 20 a second while it moves, and once it covers the screen the board isn't drawn.
- **Another player:** chosen with the tabs, or left and right (whoever's turn it is: a screen to look at takes the D-pad any time), the views slide sideways like a carousel, the next player's in from the right and the one before from the left (0.3 s, slow in and out; `PanelShow::drawn`).
- **Badges:** the ones held (0 to 2); every 3 become a point at once, counted in the points.
- **Laid out from the screen** (`otherPlayerLayout`): the same code on every screen, no console's own numbers. Words are the size every view's are (the screen's width over a DS's); shapes and gaps are a DS's points scaled as far as the screen goes both ways (the 3DS's is wider for its height); each line is as tall as the screen's font draws it (`LineStack.hpp`).
- **The cards take the room left:** the header, the pieces, the planets and the Charters keep their size, and the cards get what's between the header and the pieces: a DS's 36 wide at most, smaller with two rows on a 3DS (Orbitron's taller lines), the second row showing the first's title band.
- **A row fans out when it's short** and closes up as it fills, six a row at most, a second row past six, twelve shown (the count by the label); a label that won't fit its column shrinks, or says RES.
- **Planets:** the label beside the first row, as many a row as fit across, two rows; past those, the last place says how many more. A hexagon is big enough for two digits in the screen's font.
- **Paused while open:** Show resources and this panel hold the game, and a grey PAUSED tag at the top says so ("close to go on").
- **Charters by name:** each revealed Charter by its own name, its title after "Charter: " (`charterNameOf`: "Charters: Three of a Kind, Occupier"), fitted across; where the line won't fit even at the smallest scale (the DS's Silkscreen draws no smaller than its own size), on two lines, each name whole.

### Animation

Each thing shown over the board for a while is a show: its state, timing and whether it's moving in `TopShows.hpp`, tested on its own; its drawing in `TopViews.hpp` (`TopViews_test` draws each through its whole timeline). Their motion follows [`docs/research/animation-whimsy.md`](../../docs/research/animation-whimsy.md): arcs, a wind-up before, a settle after. Their lines of words are stacked with ScratchPadd's `LineStack.hpp` (each as tall as the screen's font draws it), not placed at fixed offsets, so none overlap on either screen:

- **A discovery** (`discoveryLayout`): who found it and the tile's name down from the top, the tile as tall as the room left (55% of the screen at most: about 44% on the 3DS), what it gives just under the tile. Its dim backdrop is always behind the tile, however far the tile has to be to fit (`discoveryDepths`), so it dims the board and never the tile.
- **Cards flying** (a roll's pay, the starting hand dealt, steals, trades, what's paid to the bank, a home's pay, a card played) start and land where `CardPlaces` says: your hand below the screen, another player's row of the points bars (on the row itself, from `PointsBars::rowOf`), the bank behind the ROUND hexagon; what's paid to the bank leaves from the payer's home planet, followed as the camera moves.
- **Who goes first:** its title, the names, the numbers, the order and a tie's call down from the top; who goes first and the order of homes and ships up from the bottom.
- **Choosing a resource:** the names under the row of things to build and the hint under them, lifted to stay on the 3DS's screen.

On the board (`BoardMotion`: what moved between two moves, part way):

- **Ships** fly from corner to corner like small rockets: a shallow arc, nose first, an engine flame while they speed up, swivelled to steer them round the arc, then coasting in and keeping that heading.
- **A ship lands with its weight** (`BoardMotion::settling`): touching down it squashes into the board (to 0.86 of its height at most, its length and width spread to keep its volume), springs a little past its height and settles, its nose dipping with the speed it had and rocking back a beat after the hull, and a ring of dust spreads from under it (the corner ring the buildings' landings use, so the DS has it too, a few polygons for under half a second). It's within the move's settling (`kShipSettled`, before the board's `kLandingEnds`), so the table waits no longer.
- **A ship's move made a moment** (the owner's idea): the camera comes close to the ship and looks at it from lower down, the ship takes off once the camera's nearly there, flies and lands, and the camera stays on it a moment before easing back to the whole board. The move's timeline is `ShipCloseUp`; the camera is `CameraRig`, aimed by `ShowCamera` at what `GameShows` says flies.
  - **One camera rig on every platform** (`CameraRig`): it follows its aim like one heavy thing on a spring (critically damped: where it looks, how close, how low), so it starts and stops slowly, carries its speed into a new aim and never overshoots. It never moves faster than its limits:
    - sliding: 6 board units a second (a hex is about 1.7);
    - zooming: 0.9 a second, in the log of its nearness, so from the whole board to twice as close takes at least 0.77 s;
    - tilting: 0.6 radians a second.
  - **It lets go** only once it's back on the game's own camera: from then the camera is exactly the game's, and `CameraFollow`'s slides are its own again. While it's away the screen is drawn every frame (a DS's still frames wait for it).
  - **How close:** twice as close on every screen, the DS's top screen too, the ship in the middle.
  - **How low:** while a ship flies and just after, the camera looks lower than the game's (the user's: "I love the low angle"). Each screen goes as low as keeps a colony's top at the screen's foot past its near plane (`CameraRig_test`):
    - a desktop: 22 degrees (its camera draws as near as a player's own look while it's close, `ViewControl::kNearPlane`);
    - a 3DS and a DS: 20 degrees (`kConsoleCloseUpTiltDegrees`; 21 would cut a colony's top at the screen's foot; the near plane is 3 units, `kBoardNearPlane`). Both see the board as high, so their feet meet it at the same place (the DS was 13 while its view was widened).
  - **Timing** (on the game's clock, so Animations Quick halves it):
    - the camera's way in: as long as it needs from where it is (`CameraRig::secondsToFrame`), at least 0.35 s and at most 0.9 s;
    - the flight: 0.95 s, a heavy rocket's (the user's: "to convey the weight of accelerating a large rocket"): slow off the ground, its fastest 63% of the way through, a soft landing (`BoardMotion::kLiftOff`);
    - a 0.2 s beat on the landed ship, its puff of dust in it.
    - The longest move, the way in from the whole board, holds the table about 2.4 s.
  - **Held between moves:** the camera stays close for a second after the ship lands (`ShowCamera::kSecondsHeldClose`). A move in that time slides there still close, with no zooming out and in; otherwise it eases back to the whole board.
  - **Picking your next ship** (a ship of yours touched, its moves marked, or where it's to go) brings the camera close again, as high as the game's camera (low is for watching a move, not for choosing one); put down, it eases back.
  - **Everyone's moves:** a bot's or another person's get the same close-up as yours (the user's: "maybe watch them up close too?").
  - **Bots on Quick:** no way in. The ship takes off at once and the camera catches it up as it flies and lands, so watching adds no waiting.
  - **A touch, a click or any key** ends the move at once: the pieces where they were going, the table let go, and the camera easing back from where it is, not held (`GameShows::endCloseUp`); B too, as it ends any animation. The input still does what it does.
  - **The table waits** for the way in, the flight and the beat (`piecesMoving`, the Stage hold), not for the camera's way back: what the ship turned over waits for the beat to end, then shows as the camera eases out (`GameShows_test`). The scripted player waits for it too. Between devices it's each device's own, within the 3 s the host waits for every screen (`HostSettings::paceCap`).
  - **On a Mac, over the player's own look** (`ViewControl`, zoomed or turned): the close-up comes from that look and goes back to it, not the game's (the rig is laid over whatever camera the board has: `GameShows::boardCamera`).
  - **The Zoom setting** says whose moves: everyone's, only yours, or none. A move not shown close flies in the board's usual half second, the camera still. Animations Off shows none.
- **The blockade** swoops from planet to planet, up off the board and diving onto the next, its flame burning.
- **A station or colony built** drops in, squashes as it lands and springs back, a ring of dust spreading from it and fading.
- **On a Mac** (`TableEffects`): a ship landing raises a small puff of dust, the dice roll on the board itself with a puff where each hits it (the app's own layout), and the pieces and dice have soft shadows under them; off with Animations Off (see [Its own layout](#its-own-layout-desktop-the-default)).
- **On a 3DS** the same ship's puff and soft shadows under the pieces (a 16-sided disc), off with Animations Off; a DS has neither (but in `cosmic-hex-ds-watch-effects`, an 8-sided disc, to measure on a DS).
- **Planets and anomalies** flip over when explored, over a sparse starfield.
- **A stolen card** flies from the victim to the thief (face down unless it's yours either way); **a trade's cards** cross between the two players, or to and from the bank (off the top of the screen).
- **Resources spent** (building, buying a card, a bank trade) fly to the ROUND hexagon and shrink away behind it.

A snapshot that moves nothing (a hold or a choice) leaves what's moving going.

Over the board:

- **The board dimmed behind a show:** a tile turned over, a home's pay, a card played, the resource picker, Show resources and a desktop's results dim the board by one value on every platform (`kBoardDim`, drawn by `dimBoard`), all of it: the dimming is in front of the board's nearest tiles and behind the show, however near a desktop's player has zoomed in (the shows are then drawn as much nearer and smaller as that look's near plane is nearer, `ViewControl::kNearPlane`, and look the same). Show resources' comes in with its first card and goes out with its last. Cards gained leave the board as it is (the cards fly in from its tiles, which stay in sight), as who goes first and the cards dealt to keep one of do, and another player's panel covers it with a backdrop of its own colour.
- **A roll** (`RollDice`: the throw, fixed steps on the game's clock, a watchdog, the exit, skipping; drawn by `drawRoll`): the physics dice ([Dice](#dice)) thrown in front of the board (`DicePieces`: the dice's mesh, and the glass container placed facing the camera). The game waits (`TableGame`'s `physicsDice`) for the faces they show. Once they look still they rest a moment with nothing over them (0.2 s: their faces have been readable for about half a second by then), warp up into their badge in the middle of the screen (below), and the roll comes up on it as they arrive, stays 1.3 s to be read and goes (0.1 s): about half a second longer than when the number came first and the dice left after it. Only then does the table know the faces, so nothing on either screen gives the total away before its number: the pay, the cards, the last move, the panel, a 7's blockade.
- **Any press goes on from a roll's number** (`GameShows::goOnFromRoll`): a tap or a click anywhere, any button or key but START (which pauses), used for that and nothing else, whichever way it comes in (`Presses`: the frame's presses are read before anything acts on them, and one that's used isn't heard till it's let go): the button under a tap isn't pressed, a key isn't its command (Home) nor the pad's button a frame later (K), L or R with X held doesn't zoom, and a right click neither goes back nor turns the board's view. Not in its first quarter of a second (`kSecondsRollSeen`, real time at every pace): a press then was meant for the dice, and the number must have been seen. Before the number, B goes straight to it, from the dice rolling, resting or being pulled; other presses do what they always do.
- **The roll's dice** are 1.2 across, grey, their corners rounded (a chamfered cube, 44 triangles and the pips); dice still moving after 8 seconds are thrown again.
- **A roll's dice warp up into the roll** (the user's, from a workshop of options: "pulled under, then warped up"; `RollExit` and `rollExitPlaces` in `DiceExits.hpp`, drawn by `drawRollDice` on a console's glass and a desktop's table alike):
  - **Pulled** (0.15 s): a see-through tractor beam, pale cyan (`kWarpLight`, the game's space theme), reaches down from the badge, which comes with it, empty, as the dice lean back and edge away (the wind-up), then drags them, leaning into it and lifted a little along an arc, to just under the badge, side by side, the one on the left to the left so they never cross. The beam is a few flat bands, each fainter toward the floor (two on a DS: four triangles; three elsewhere), and brighter on a desktop and a 3DS than on a DS (`kBeam`, `kDsBeam`: at most 160 and 96 of 255), as over their dark board it was hard to see; the board still shows through it.
  - **Over the pieces** (a desktop's table): where a piece stands in either die's way, between it and the badge, where they're pulled to or just behind it, where it would wind up, both are lifted straight up as the beam reaches them, a little higher than the tallest in the way, and carried and warped up from there (`rollExitPlaces` given what stands on the table, `RollDice::obstacles`; `RollExitPlaces::over`): along the table they went through it. On the screen they end in the same place, and it takes no longer; with nothing in the way nothing's different.
  - **Crouch** (0.05 s): they squash, shorter and wider, their feet on the floor.
  - **Warp** (0.1 s): up into the badge's middle, stretching tall and thin into streaks of light (unlit, paler than the beam, fading as they go), the beam going up with them.
  - **Pop** (0.1 s): the roll is on the badge, at once and still, as it swells past its size (about 1.25 times), dips a little under and settles. Once it's been read and is gone, the roll's pay flies.
  - 0.4 s in all, on the game's clock: Animations Quick halves it, Animations Off and B skip it, as they did the pull. It was the glass pulled off the screen on a console (about 0.9 s) and the dice shrinking in place on a desktop's table. The squash, the stretch and the lean are the screen's (worked out on the screen's plane), so the glass, which faces the camera, and the table, which lies under it, look the same. Their shadows on a desktop's table follow them, smaller as they're lifted, and fade as they go up. The physics stand still while they go. Its sound is the ship's flight made higher, so quicker (0.17 s): it starts as they crouch, is loudest as they spring up and is gone in the pop (`SoundMoment::DiceWarp`, `RollExit::kSoundAt`), quiet under the roll's result, which comes with the number as they arrive.
- **Who goes first's tie warps out** (`WarpOut`): the last round's dice each squash (0.05 s), then stretch up the screen into a thin beam of light in their player's colour and are gone (0.15 s), a thin line of light left over each a moment after (0.05 s): 0.25 s, where they shrank in 0.2 s. Then the tied players throw together.
- **A home's pay** (with the home die on): the die is the home's own tile (`HomePayShow`, drawn by `drawHomePay`; its mesh and poses in `DicePieces`). It dips into the board, is pulled up out of its place, flat at first, the tile itself, and stretching as it comes, its far end staying in the place below the board, to its whole length just as that end clears the board (`homeDieStretch`: along its long axis only, its face and its sides' insets undistorted across) (its place left as empty space in the background's colour, as though no tile had ever been there, while a ripple of space spreads and swirls where it leaves) and along an arc to face you, growing as it comes: it faces you at 1.3 times the size it looked on the board as it left (`kHomeDieGrowth`, `homeDieAcrossOnBoard`, `homeDieLayout`), and never smaller than a 3DS's show has it, on every platform and under the move's close-up too, its card under it (on a desktop at its usual size, the show area grown down to the turn's line: `homePayFoot`); where even that can't hold it (a console's screen, or a short board under the close-up) it grows only as far as leaves its card a third of its height (`kLeastCardShare`) and its usual size where the grown area has room, still no smaller than on the board. It got smaller as it lifted out on a desktop, always, and on a console under the close-up. Then it spins about its long axis, winding up first and slowing to the side chosen (a resource's colour, or the star), a little past and back. The board's dimmed behind it as behind every show (`kBoardDim`), all of it: the die faces you near enough for its backdrop to be in front of the nearest tiles (`homeDieDepths`). The card grows out of it, big, then flies to its player (`CardPlaces`). A home paying more than one stays out and spins again as soon as each card has turned over, quicker than the first spin, under that card's read, which flies off as the next grows (overlapping action: two of a home's pays took 8 s with the board dimmed; now 1.8 s less, three 3.3 s less; a bot's home the same at its pace, `HomePayShow::Beats::again`), and the table goes on during the last card's read; after the last it flies back over its place, turning face up, drops in, squashing flat into its place the same way, and settles, space rippling where it seats. The game and the main dice wait for it; B and the Animations setting skip it or speed it up.
- **A bot's home pays the same show, quicker** (every home's, watching): each beat still in it, its anticipation (the dip, the spin's wind-back) as long as your home's and its card still held a moment, the rest about twice as fast (`HomePayShow::kBots`; yours `kYours`): a home paying two in 3.8 s, not 8.
- **A tile turned over** (`Discovery`): the board's own tile lifts off and flies up to face you, face down, turns over; a planet's number token drops onto it (its number and dots then written sharp over the token's picture, as a small texture's marks blur); its name and what it gives are written beside it; it flies back to lie flat in its place, all on the `Gentle` curve. The game is held meanwhile, and the bottom map shows the tile only after, fading in.
- **Each planet turns over its own way** (`PlanetFlourish`, drawn by `drawDiscovery`): as a discovered planet shows its face, a little of what it gives comes off it, for 0.8 s at most:
  - **Water** drips: beads swell on the tile's lower sides and fall.
  - **Fuel** throws sparks out through the tile's sides.
  - **Crystals** glint, one place after another on its upper half.
  - **Food** sprouts three leaves from its top.
  - **Minerals** throw up chips of rock, tumbling.
  - **A 6 or an 8**, the numbers that come up most, gets a ring of gold glints as its token lands (0.5 s).
  - Moons, which give nothing, and deep space's finds stay quiet.
  - They play over the discovery's own beats and add no time to it, yours or a bot's; they keep off the token and off the words above and below the tile. Each has a sound of its own, starting as it does (Sound, below).
  - Flat triangles on the overlay, 24 at most for each, the same on every platform.
- **A bot's find is lighter** (every find, watching; `Discovery::kBots`): the same show in 2.25 s, where yours take 3.9, its tile drawn at 0.7 of the size and the board dimmed half as much, so another's find is a beat of their turn and yours the moment (a bot's turn with three finds took 11.7 s of them; now 6.75 s). Yours, the person's at this console or device, stay as they were.
- **A card played, or a Charter revealed** (`CardPlayShow`): it rises from its player, turns over big in the middle to be read, and flies off. It's as big as fits under its words, so what it does reads whole on it (`cardWordsFit`).
- **Resource cards revealed to you turn over:** each comes in showing its back (the planets) and turns over to show its kind (`CardFace::turnOf`, `kSecondsTurnOver`, 0.4 s): salvage's cards once they're up over the find, a home's card once it's grown out of the die, a roll's pay, the starting hand, a trade or steal coming to you as it flies (over the first half of its flight), and cards gained as they drop into your piles. Their names fade in once they're over. The turn is part of each show's own time on the shows' clock, so the shows after it wait for it, and B, Quick and Animations Off take it as they take the rest. Cards going to a bot stay face down where they were (stolen, dealt), and face up where they were (a home's pay, a trade).
- **A roll's pay to a bot turns over too:** it pops out of its planet face down and turns over over the first half of its flight to the bot's row of the points bars (`RollPayShow::turnsOver`), landing face up; no time is added to the show.
- **The starting hands dealt** (`RollPayShow`, the cards from the bank): each card pops out of the ROUND hexagon and swings down over the board to its player, one a little after another round the table: yours face up down to your hand (then shown there as cards gained), the others' face down up into their rows of the points bars. Twelve cards take about 2.1 s; the game holds meanwhile, and the placing's banner follows.
- **A card's path** bows up as it's thrown, but down over the board when both its ends are along the top (the bank and the points bars), so it isn't lost under the HUD.
- **Show resources on a console** (`heldCardsLayout`): the PAUSED band goes across the top of the screen (`heldBandTop`), the HUD's top rows fading out under it as the cards come in and back as they go; under it the action cards, one card for each kind held, with how many on it past one (in a badge, as a pile says past five), as big as fits (a DS's 32 wide at most, 28 with six or seven kinds; a 3DS's about 24); their short titles under them on one line, or on two lines, taking turns, where one line won't keep them apart (a DS with six or seven kinds), every title whole on the screen. The resource piles are as they were. A desktop's board lays its cards out the same way, in its show area, with its PAUSED band above them (at the top of the board, the HUD giving way, where there's no room above them) ([On a Mac](#on-a-mac)).
- **Cards gained** show your hand as Show resources does, the new ones dropping into the backs of their piles once nothing that brings them is still showing (`HandShow`).

Words over a card or tile (its name, a token's number, a card's words) wait for it to settle, then fade in (`kSecondsWordsIn`).

- **A token's sharp number and dots stay inside its chip** (`tokenMarks`): on a disc of the chip's cream inside its rim, over the picture's blurred marks, never a box past the rim; the digits as the picture has them (high on the chip, in whole scales) unless their corners would cross the rim, then lower or a scale smaller; the dots on the picture's row, closer together or higher if its ends would cross it. On a chip too small for them all at the platform font's smallest size, none are drawn and the picture's own marks show. The same on every platform, in its own font.

- **Words fade see-through** on the 3DS and desktops, as shapes do (`Palette::fadedIn`); a DS, whose text layer can't be see-through, blends them toward the dark under them. Blended on the others too, the HUD's numbers went black over the board's lighter blue for a few frames as it faded.

Every show is seen whole unless you skip it (`GameShows`; the scripted runs check it: [Scripted play](#scripted-play)):

- **One show over the board at a time,** in the order they came: a discovery, a home's pay and a card played each wait while another has the stage, a banner sweeps or the dice are out (`GameShows::takeTurn`); the dice wait for the shows before them, even those still to come. A banner that comes while a show plays waits for it; one that comes while another banner sweeps follows on its band, never cutting it short.
- **A banner waits for the dice out** (`GameShows::bannerMustWait`): the next turn's banner once swept in over them, and the roll came up under its words.
- **The cards dealt after buying are thrown once the stage is theirs** (`DealtShow::waitFor`): bought while a home's pay played, they were thrown unseen under it and popped in, turned over, as it ended.
- **...and once the dice and their pay have gone** (`GameShows::diceOrTheirPayOut`): bought as a roll landed, they were once thrown over the rolling dice, the roll's number came up between them and its pay's cards flew across them. The cards to keep open after them, as before.
- **The dice are read once they look still** (`DiceTray::looksStill`): each die lying flat on a face on the floor and hardly moving to the eye (under 0.25 units a second, its corners too) for 0.3 s, about 0.4 s after they stop; settling waits out a last creep, unseen, 1.3 s after they stopped. A die lying flat can't turn over, so what's on top then is the roll: `DiceTray_test` throws 400 seeds at a 3DS's and a DS's steps, in double, the 3DS's float and the DS's fixed point, and the faces never change after; `RollDice_test` sends the same faces as before for 40 seeds. A die resting on the other waits to settle (it can slide off).
- **The table waits for the stage:** the game is held from the moment a move brings something to show until it has shown (a discovery, a home's pay unless it waits for the game, cards flying, a card played), and while the board's pieces move or a banner sweeps (`GameShows::updateHolds`). The table waits a move's time after every state it sends, so the screen's hold reaches it first, and the dealer's draws after your move or the dice (a planet a ship reached, turned over) come with it as one state (`TableGame::playDraws`).
- **The game's own clock stops only when you pause** (A while watching, the pause menu, a view you opened), never because a show holds the table: a banner never freezes half across.
- **Your move waits for the pieces:** made while the last move's pieces still fly, it's sent once they've landed.
- **The star's choice opens once the home die has landed on it,** its CHOOSE A RESOURCE banner over the die; the choice made, the banner goes. A choice answered isn't asked again until the game has moved on: a state the table sent before it took the answer opens the picker again for a frame, and its banner came back with it (`GameShows::PerGame::answered`).
- **A choice the rules ask of you opens on the touch panel only once the stage is still** (`GameShows::choiceWaits`, `BottomScreen::setChoiceWaits`):
  - what brings it has shown it: a find's words are in (salvage), a home's die has landed on its star (`HomePayShow::choiceStillToShow`), the cards dealt after buying have turned over (`DealtShow::dealing`);
  - nothing else plays over the board (the dice, the pieces, a show) and no banner from before sweeps across; the choice's own banner, CHOOSE A RESOURCE, starts as it opens;
  - it covers the resource picker (the star's choice, salvage) and the cards to keep; the pickers you open yourself (the Cartel, the Supply drop) open at once;
  - a person, and the scripted player, wait for it to open (`GameShows::yourChoiceWaits`), and the scripted player answers a choice of resources once its banner has been read, as it answers an offer; answered in the frame the banner came in, the banner went at once, seen for 0.02 s (24 times in seeds 1 to 20 of short games, none now); a bot's choices are the table's and never wait for the screen.
- **A show keeps the stage until it's done, pauses and all:** a home's die waiting for the star's choice or the next roll, a find waiting for salvage's picks, salvage's cards between picks; nothing else starts over the board meanwhile, and a banner (the turn's, the next placer's, the roll's prompt) waits for it, but for a banner over a home's die waiting for the game (`GameShows::onStage`).
- **What's still to come behind a show paused for a move doesn't hold the table,** so the move it waits for (a bot's choice, the dealer's roll of the home die) is made (`GameShows::stageWaitsForGame`).
- **B ends what's animating, not what's to come:** a show not yet seen moving in a frame (a home's pay after the banner B skipped, another home's pay after the one B skipped, one due the moment B is pressed) starts afresh after it.
- **Cards joining a flight under way** (a build's cost as the roll's pay flies) fly from when they join, after the last.
- **Your cards gained show each time** you gain some.

Pictures shown big for a moment (a discovered tile, both its back as it flies up face down and its face) are drawn again at `PlatformProfile::closeUpSize` (128 on both consoles) just before they're shown, while nothing moves, into textures kept for them; a tile's show starts with the frame after, once they're drawn (tenths of a second on a DS), so its lift is seen. Cards need none: their icons are loaded sharp ([Art](#art)). On a DS they're drawn 16 rows at a time (`closeUpBandRows`), as a picture drawn whole needs more main memory than a game has free.

Moves animate and the dice roll on the game's own clock (ScratchPadd's `GameClock`), which stops while a watched game is paused; the shows run on a clock of their own at the Animations setting's pace. B (Back) takes whatever is animating (the dice, who goes first, pieces moving and a ship's close-up, the turn's banner, the trade screen coming in, a turned-over tile, a pay, the cards dealt coming in) straight to its end.

### Sound

The game's sounds play through ScratchPadd's AudioPadd (`projects/scratchpadd/audio`), a padd of its own beside the screens and the table: on the DS each sound on one of its 16 hardware channels, on the 3DS mixed in software and played by its DSP. On the Mac the desktop app plays them through the mixing AudioPadd, and the tests play them through both AudioPadds, the DS's into a recording of its channel calls.

What it does now:

- **One table of moments** (`GameSounds.hpp`): each moment (a touch's tap, a touch that can't do anything's "no", the dice thrown, a die knocking, a card flipped, a card landing, a building landing, a banner sweeping in, the roll's result, the win's fanfare; a tile turned face up, the home die spinning, settling and set back in its place, a ship or the blockade flying, a card stolen from you, your turn, a point won, a badge won, a roll's dice warping up into its badge; a planet turned over, one for each thing it gives, and the ring of gold round a 6 or an 8) has its sound, loudness, pitch, how much that varies, its priority and how many may sound at once. Every sound comes from it.
- **Your own sounds and tunes** ([`sounds/`](sounds/README.md)): a WAV named after a moment (`dice-throw.wav`) plays there in place of the made sound, and a MIDI file named after a tune (`title.mid`) in place of it, with no code or `BUILD` file changed. The build (`pack_sounds`, `handheld/tools/sounds_folder/`) makes what each platform plays from the one file: IMA-ADPCM at 12000 samples a second or fewer for a DS, 16 bits at the mixer's rate for a 3DS and a desktop, and a tune's events compiled in, its instruments with them (on a DS its notes' starts alone, all on the one note). `NAME.ds.wav` is one platform's own version. A file changes its moment alone, keeping its loudness, priority and pitch spread from the table; a made sound no moment plays any more on a platform isn't carried there. The names are the table's, so a new moment has one at once, and `SoundsReadme_test` fails until the folder's README says when it's heard. The build stops with a plain message for a name the game hasn't, a file it can't read or that's too long, more than a DS can play, or sounds over a platform's share of memory. `bazel run //projects/cosmic_hex/sounds:hear -- FILE` says and renders how a file will sound on each, before the game's built.
- **No show is silent, and most have no sample of their own**: a tile lifting off the board flicks, turns face up with its planet's own sound (below) or a ping a little higher than the roll's (a moon; a find in deep space higher still), its token lands, and it's set back down; the home die rattles off spinning, knocks softly as it settles on its side, its card flicks over, and it drops back into its place; a ship's flight is a soft, low sweep (the blockade's lower), and a roll's dice warp up into its badge on the same one, higher and quicker; a card stolen from you, a low "no"; your turn, a figure up a fourth on the instrument's note as its banner's words come in. Each is a sound another moment has, or the instrument's note, at a pitch and loudness of its own.
- **Each planet is heard as it turns over** (`DiscoveryShow::soundMarks`), its sound starting with its picture, as its face first shows:
  - **Water:** four drops letting go. **Fuel:** a small flame catching. **Crystals:** four glass rings. **Food:** three wooden plucks going up. **Minerals:** chips of stone landing.
  - **The ring of gold** round a 6 or an 8: a quick run up, as the ring starts, once the token's down. It comes after the planet's, not in place of it: 0.65 s later for yours, 0.45 s for a bot's.
  - **In place of the ping**, not with it: the two would run together, a quarter of a second apart. The ping stays for what has no picture, a moon and deep space's finds.
  - **Two planets in one move** turn over one after the other, each with its own.
  - **On a DS**, which has 1,232 bytes left for sounds, each is two to four notes on the instrument it has already (`SoundCue::figure`). They matter less than the music's notes, so with all 16 channels in use an old one of theirs gives way and the tune keeps its own. Each is heard even at Sounds 1 with the bots softer (`PlanetSounds_test`).
  - **They end with their show** (`endsWithShow`, `GameSounds::endShow`): 0.5 to 0.75 s is longer than any other sound, and longer than what's left of a discovery at Quick with quick bots, so what's still sounding fades as the tile is back, or as B takes it there.
  - **As loud as each other**, about -26 LUFS on the Mac, 1.5 dB under the ping, and the ring at -27.6.
- **One rule for which sound gives way**, on every platform: when every voice (on the DS, every channel) is in use, the sound that matters least stops for the new one: the lowest priority, then the quietest, then the oldest (`whichGivesWay`, Voice.hpp). A new sound that matters less than all of them isn't played. Music files are never taken over; the music's notes are below every sound, so on the DS they give way first.
- **Touches are answered at once, at the top priority**: every tap on the touch panel and every button that does something taps; a button that can't do anything now (it says why, as "Trade: after your roll") says "no" (`BottomScreen::Outcome::refused`).
- **Each show marks its moments on its own clock** (`soundMarks`, `SoundTimeline`), so a sound stays with its picture: a card flicked off as it leaves its pop and landing where it flew, an action card flipped as it turns over, the cards dealt flipped as each turns, a tile's and a home die's moments; on the game's clock a banner sweeping in as it shows (your turn's figure as its words come), a ship or the blockade taking off and a station or colony landing as it touches down (one B or the next move takes away isn't heard later). At Animations Quick they come at the quicker times.
- **Points and badges are heard as they're won:** as each dash of a points bar pops in (`ScorePops`, marked on its clock as the dash is most of its size), the instrument's note, a step up the major scale for each point of the total (the first an octave under the note, the 8th the note itself, `pointSteps`), so the climb to the target is heard; as a badge pops in, a quick pair above the note. Yours full, another player's at the quieter bots' loudness (`kQuieterBots`), whoever's turn it is. The note already loaded for your turn's figure, no sample of their own (the DS's sound memory is all but full); quiet with Animations Off, as the shows are.
- **The dice knock from their physics**: each hit the dice tray's contacts find (Cyclone's `ImpactKnocks`), as loud as it was hard and panned to where across the screen; thrown as they're thrown, the roll's result with its number.
- **B plays only the skipped show's ending**: the dice taken to their number sound only the result, none of the knocks skipped, nor their warp; cards taken to their places, the last landing. **Animations Off plays only results** (the roll, the win's fanfare) and touches.
- **The win's fanfare**, a tune on the instrument (up a C major arpeggio and its chord held, about a second and a half), in place of the game's music, at the Sounds setting's level.
- **Music**: a tune for the title (and the setup, settings and How to play) and one for a game, looping on the instrument (`GameTunes`: MIDI sequences made in code, `PlayMidiSequence`): on the DS its note, on the 3DS the built-in instrument's vibraphone. A note a beat or so over a bass note a bar, the game's slower and quieter, so on the DS, where each note rings out on a channel of its own, they leave the sounds most of the sixteen (`GameTunes_test`: at most five at once, for every tune).
- **A game's music changes as it goes**: phrases that follow each other, not one looped (`GameTunes_test`): a theme and its answer, a sparse phrase with a bar's rest, the two again a fourth up, and two bars' rest, 90 s before it starts over.
- **The final round has its own music**, begun as the final round is announced: a notch faster (0.6 s a beat), a bass note each half bar, the melody higher and tenser (an unresolved A major at the end of its phrase), as quiet as a game's.
- **The tunes are compact note tables** (four bytes a note, the form a few bytes a part) on the DS, where the program has little room.
- **The bots' turns sound the same** as yours, or quieter: a bot's shows at less than half the loudness (`kQuieterBots`), your touches as ever.
- **Gentle sounds** (the owner's, hearing the first ones: they had an edge; then "a little grating"; the sound review's direction A): no clicks of raw noise; each eased in over 2 to 20 ms along half a cosine and out over its last 8 to 40 ms; rings and bells below 2.5 kHz, through two gentle low-passes (the second at 0.8 to 1.7 kHz), under an eighth of each one's energy above 3 kHz (`MadeSounds_test`), and still so at the highest pitch each moment plays it (`GameSounds_test`); the instrument's note rising over 5 ms, its overtone gone in about a tenth of a second.
- **Levels in order of what matters** (`kCues`): the roll's result the loudest moment (about -22 LUFS on the Mac, its loudest 400 ms, at the first Sounds level), your turn's figure under it (-23; it had been the loudest, at -15), "no", a find and the planets next, the many small show sounds (a die's knock, a card's flick and landing) 6 dB under where they were and the rest 3 dB (`sound_review`'s `moments.csv`).
- **The dice sound like plastic dice on a felt tray** (the owner's: the first sounded "odd, not at all like the gentle clack of dice hitting a table"; then, of the three in the sound review, the felt tray): each knock is made as a struck thing sounds (`MadeSounds::dieKnock` on `kFeltTray`: modal synthesis, a push half a sine as long as the die touches ringing five short modes of a plastic die on felt, 170 Hz to 1.7 kHz, a soft, low "tup"), where the first was a ring at 2.2 kHz. A knock has three takes, a soft, a firm and a hard hit (`softClack`, `clack`, `hardClack`: the die touching 1.8, 1.2 and 0.8 ms), and the physics' loudness picks one (`SoundCue::takes`), so a harder hit is brighter as well as louder, and near the line between two either plays at random for variety (Gregory, *Game Engine Architecture* 4th ed. vol. 2, 15.5.7.2). At a moment's limit a louder play takes the quietest one's place (15.5.8.4, instance limiting), so a hard knock is never lost under soft ones. The throw is the dice shaken in a hand (`diceShaken`: ten knocks of die on die, muffled, over a soft rush), the home die's spin the same lower, and its settling a soft knock.
- **Made as they load on the 3DS and desktops** (`PlatformProfile::soundsMadeAsTheyLoad`): the app asks AudioPadd to make each sound from its recipe, by name, at the mixer's own rate in float (`LoadMadeSound`), rather than decoding the DS's 12 kHz IMA-ADPCM, whose coding noise sat 19 to 24 dB under most sounds and whose low rate added images. The DS keeps playing its compiled-in IMA-ADPCM (making them in float takes a DS seconds). The noise in the recipes is scaled with the rate, so a sound made at 48 kHz is the one made at 12 kHz (`MadeSounds_test`).
- **Sounds made in code, no new libraries**: `MadeSounds`' tap, refusal, rattle, softClack, clack, hardClack, flick, ping, land, place and sweep, and (not on a DS) the planets' drips, flame, glass, plucks and stones and the gold ring's runUp, rendered when the game is built at 12000 samples a second as IMA-ADPCM (our own encoder, `ImaAdpcm`: 4 bits a sample, in the DS's layout) and compiled in (`GameSoundSamples`). The DS's hardware plays them from the program as they are (`LoadSoundImaAdpcm`: no float work, no copy); the 3DS and desktops make them again as they load (above). The instrument's note (the music's, `MadeSoundsImaAdpcm`) is loaded as a sound beside them, for the cue on it at the Sounds setting's level: no bytes of its own.
- **The settings**: Sounds and Music, each Off or a step from 1 to 5 (each 4 dB louder than the one below, 5 the loudest; a press one step louder, 5 round to Off), side by side in one row: the sounds at 4 at first, the music quiet, at 2 (the user's: "quiet with adjustable settings"); beside the bots' pace their sounds, Same or Softer (as loud as yours at first). Each kept on the card.
- **A sound log in scripted games** (`SoundLog`, beside the show log): every sound a game played and the show it belongs to. `scripted_play` prints a line, `sounds: N played, N held back, N out of line with their shows`, and the full check fails on any out of line (`soundsOutOfLine`: a show's sound outside every show of its kind; a dice show seen whole without its throw or its result; a card's show without a flip; a tile turned over without its planet's sound or the ping; the winner's celebration without its fanfare).
- **A game heard on the Mac**: `scripted_play 1 SEED --listen OUT.wav` plays the first game's sounds and music through the DS's AudioPadd's own player (`HardwareChannelsPlayer`) on the game's clock, its channels a recording (`RecordingChannels`), and mixes the recording down to a stereo WAV as the DS's channels would play it; `--for SECONDS` stops the game there.
- **The sounds reviewed** (`sound_review OUT_DIR [GAMES]`, `handheld/tools/sound_review/`): each moment's sound heard as the DS's hardware plays it (each sample held, no interpolation, 10-bit out) and as the 3DS's and a Mac's mixer play it, before the gentler pass (the tool keeps those recipes and that table: `BeforeSounds`, `Versions`) and as the game makes them now; measured (loudness in LUFS, energy by band, images above 6 kHz, onsets, IMA-ADPCM's noise); the dice alone and in a throw from a game, the game's (plastic dice on a felt tray) beside the others that might have been picked (plastic dice on the wooden table, the game's before, and `DiceVariants`' wooden dice on a wooden board); how hard the knocks hit and which takes played; how often each moment repeats in scripted games; and a turn of a game heard before and after.
- **A DS budget**: the game's sounds and the instrument's, compiled into the program, and what the DS's AudioPadd keeps for them, within 24 KB of main memory (`PlatformProfile::soundBytes`, held by `GameSoundsMemory_test` to a count taken on the DS: the first lines of `cosmic-hex-ds-bench`, "sounds keep"; the test makes the same count on the computer, and fails if there are more sounds, copies of their samples or bigger ones than the DS's count can be, or on a Mac if it has grown at all, when it's to be taken again). Today: 7,544 bytes of the game's samples (the six of the first part were 19,920 bytes as 16-bit, 5,004 as IMA-ADPCM), 14,756 of the instrument's (58,982 as 16-bit), and AudioPadd keeps 1,044 bytes on the DS, for 12 sounds (1,012 counted there, and 32 a voice has grown by since, worked out from its size by the DS's compiler; 1,696 on a Mac, whose pointers are twice as big): 23,344 bytes in all. The instrument is back in the DS's program: its MIDI plays the music. The dice's knock is shorter than the first (0.04 s, not 0.07) and the throw too (0.13 s, not 0.18), so its three takes cost 8 bytes more than the one clack did. The felt tray's knocks are as long as the wooden table's, so they cost the same.
- **Every platform's share** (`SoundBudget.hpp`), a person's files in the [sounds folder](sounds/README.md) counted with the game's: the DS's 24 KB, a 3DS's 1 MB (817,128 bytes today, in float, one channel, at its DSP's rate; a person's file counts as the program carries it as well, in 16 bits) and a desktop's 1.5 MB (1,197,120, its rate half as high again). The build works each out as it packs the sounds and stops when they're over, saying what takes how much; `GameSoundsMemory_test` holds what the mixer itself keeps to them.

Still to come:

- Recorded music: a tune's file is MIDI, as a recording is far too big for a DS and would be read from a file as it plays on the others.
- Music that follows the lead or whose turn it is.

### Settings

From the title, kept on the card:

- **Your name** (`name.txt`): your console's owner name at first; Change types another on ScratchPadd's `OnScreenKeyboard`.
- **Animations** (`animations.txt`): Full, Quick (twice as fast) or Off (each straight to its end).
- Beside the animations, **Zoom** (`close_ups.txt`): whose ship moves are shown close up, the button saying which ([Animation](#animation)):
  - everyone's ("Zoom all", the first);
  - only yours ("Zoom mine");
  - no one's ("Zoom off").
  - A card saved with the first settings' "On" reads as everyone's.
- **Tips** (`tips.txt`): On or Off, and which first-time tips have been shown ([below](#first-time-tips)); turning them on again brings every one back.
- **Loudness** (`sounds.txt`, `music.txt`): the sounds and the music, each Off or a step from 1 (quiet) to 5 (loud), the sounds at 4 and the music at 2 at first (`volumeOf`; a card's Quiet or On from before read as the first level), side by side, each button saying which it is ("Sounds 4", "Music 2"); see [Sound](#sound).
- Beside the bots' pace, the bots' sounds (`bot_sounds.txt`): Same as yours, or Softer; the row says which is which ("Bots: pace, sound").
- **Bots' turns** (`bots.txt`): Normal, or Quick: a bot's turn twice as fast (`kQuickBotsRate`): its shows, pieces, dice and banners on both clocks (`GameShows::setBots`), its thinking and the table's time between its moves (`TablePadd`); your own turn, and who goes first, as they are. On top of Animations (Quick and Quick: four times as fast). Watching, every turn is a bot's.

Each setting is a row: its label and what its choice means at the left, its buttons at the right in two columns, the four rows above the foot's Back on both consoles. Each row's own setting is in the first column (Change over it too), so the D-pad comes straight down the rows; three share a row (the animations and the zoom; the bots' pace and their sounds; the sounds and the music), the second beside the first, and left and right move between them. Every row's words end before its buttons and every button's label fits it, in each console's font (`SettingsScreen_test`).

### How to play

From the title (`HowToPlay`, on the touch panel, the title scene on top):

- **Six short pages:** the goal (ships out, stations, colonies, the points to win), points (stations, colonies, the titles the game has, badges, Charters), a turn (the roll and its pay, trading), the rest of a turn (building, a card, the end), finds (each kind of hidden tile in deep space), and the blockade (a 7 or an Enforcer, its planet's pay, the steal, the Imperial Tithe).
- **The game's own numbers:** the setup's game's `Settings` (12 points to win for four players, 10 for three; the Embargo's, the bank's, salvage's).
- **Words short and plain:** a heading and a few lines, each at most two lines on either console in its font (`HowToPlay_test`).
- **Pictures from the game's own pieces:** each line beside one: the map's stations, colonies, ships and blockade drawn as the map draws them (`BoardPicture`'s stations and colonies from the side and its darts, shared), the tiles' faces, the number chips, the board's button icons and the cards (`CardSprites`), drawn on the touch panel's canvas for the page shown; no textures of their own.
- **Paged:** left and right, or a touch on the page's left or right half; A or Next goes on, Done on the last page back to the title; the foot's `<` back a page; B or Back to the title. One layout scaled on both consoles, the pictures smaller where a page needs the room.

### First-time tips

A short note on the touch panel the first time each moment comes in a game you play (`Tips`, shown by `GameShows`, drawn by `BottomScreen`):

- **The moments:** your roll first waits; your move first offers something to build; the trade room first opens; a tile in deep space is first turned over; an action card is first played or a Charter revealed.
- **Once each, ever:** each kept on the card as it's shown (`tips.txt`: "On roll build"); the settings' Tips row turns them off, and on again brings them all back. None while watching.
- **A small panel that doesn't hold the game:** its heading in amber and two or three lines, under the top buttons, over the map or a choosing screen; each moment waits for you anyway or a show holds it. A or a touch closes it and does nothing else; tips due together show one after another.
- **The scripted player closes them** as a person does (A by the buttons, a touch otherwise), so the scripted runs meet them and still play through.
- **A gentle hint when your turn sits idle:** with tips on, your turn after the roll left for `TipsAndHint::kIdleHintSeconds` (8 s) with no touch or button, nothing playing over the board and no tip showing, the band at the foot says in soft words what can be done next: move a ship, build, trade, or end the turn ("Move a ship, build, or End turn": `BottomScreen::idleHintWords`). The next touch or button puts it away and its wait starts again; never on a bot's turn, while watching, or with tips off.

### The bottom map

The bottom screen shows the board flat (`BoardPicture`: the same faces, the pieces as shapes).

- **A station and a colony as the board's pieces from the side** (`BoardPicture::standing`): a station its box, a colony a taller box with its narrower roof box on it, at the 3D pieces' proportions (`BoardPieces`' sizes) in whole pixels, each box edged dark; a station centred on its corner, a colony rising above it. The same shapes on the top screen's other-player panel, How to play's pages and the Mac's docked other players. They were a square and a slightly bigger square with a dark dot, alike at a glance. On a DS's whole board (zoom 1) a colony stands a few pixels taller than a station (`BoardPicture_test`).
- **Ships face as on the top screen:** each ship's dart (and the blockade's) points the way the 3D board's ship faces (`BoardMotion::restingHeading`: the way it flew in; a new ship along +x, the flat board's right), and keeps it when other ships come or go.

- **Drawing only what changed:** each piece is listed with its look and area, and the areas where pieces came, went or changed are drawn again from scratch (the buttons' areas drawn again under them); only the rows that changed are copied to the screen. `BoardPicture_test` checks it matches drawing it all, over whole games.
- **Zooming shows at once:** the whole board's faces, kept, scaled up, sharpening a face a frame as the zoom's own are drawn.
- **Only the faces on screen are drawn sharp,** as many as fit the platform's budget (`PlatformProfile::boardZoomBytes`: 112 KB on a DS, eight faces at zoom 2), the one seen longest ago let go for one coming into view (a cache, least recently used first); the rest show scaled up until there's room. All 19 faces at zoom 2 took 240 KB on a DS, and the game ran out of memory and stopped.
- **Zooming stops** at the closest zoom where the chips and six faces fit (zoom 2 on a DS).
- **Where memory is counted** (a DS), sharp faces are drawn only while they leave `boardZoomReserve` free, and let go if less than half of it is left; the `-watch` builds show the room left.

### Performance on the DS

Measured with the `-watch` builds' frame profile (`FrameProfile`: the bottom screen, its copy to the screen, the dice, the top screen and its wait for the refresh, the board's pieces, the renderer's CPU time and its overlay's, and the bottom map and buttons):

- **A drawing pass:** the text drawn in whole numbers (the overlay's worst frame 40 ms to 8), fewer divides in placing each mesh, the board's places kept, colours word-aligned, and the bottom screen copied a word at a time (its worst frame about 100 ms to 45). Quiet seconds went from 23-33 frames a second to about 55.
- **An unchanged top screen isn't drawn again:** the 3D hardware shows its last frame by itself, and the time goes to the bots (drawing a still board each frame left them 4% of the CPU; in melonDS they went from about 25 games a move to about 130).
- **The dice's physics steps 30 times a second** (60 elsewhere), and pass the fairness check there over 20,000 throws (`dice_fairness_flex_point16`: faces chi-square 1.91, sums 10.93; over more, see [Dice](#dice); `dice_fairness -- THROWS STEPS_A_SECOND`). Rolls run at 22-26 frames a second rather than 8-14.
- **The bots search with a frame arena** of 128 KB (GameBots' `frameArenaBytes`); the `-watch` builds show how many games a move they play.
- **Memory:** with ScratchPadd's counting allocator in the build, the app measures its memory every 2 seconds (the heap, and allocations a second by padd), logged in a debug build and shown in the `-watch` builds and a debug build (`-c dbg`), whose stage also shows each thread's stack, the most it has used.
- **A game's memory stays put:** the bots' search keeps its tree and frame arena from move to move (GameBots' [Memory](../game_bots/README.md#memory)), and the table keeps of the moves made only what the screens show: the last 8 in words (`TableGame::kMovesInWords`, with `movesMade()` counting them all) and the moves as made in a deque's pieces (`TableGameMemory_test`: about 137 bytes a move kept on a Mac before, 48 after). Before, each bot's move took and gave back a 64 KB arena and a tree grown by doubling, between the screens' long-lived allocations, and every move's words were kept: the heap broke into pieces (about 60 KB free in 400 pieces, the most it could grow 4 to 8 KB) and the self-playing builds stopped part way through a game, `std::bad_alloc` in the bots' search (melonDS back at its start screen: after 5 to 10 minutes, round 3 to 5; the watching build at round 16).
- **The cards screen's cards only while it shows:** each kind of card drawn on the cards and keep screens is about 9.4 KB on a DS (56 x 84 pixels, 2 bytes each; 19 KB at 4 bytes), and every kind held in a game was kept to its end; they're let go once that screen closes (`BottomScreen_test`'s `TheCardsScreensCardsAreLetGoOnceItCloses`), and the results' once the title follows. The picker's and the trade room's (the resources and the backs) are kept, drawn ahead so those screens open at once. With them kept, a full game's results on the bottom screen found the heap full (a 128-byte allocation refused).
- **The bottom screen's pictures are in the DS's own 16 bits** (ScratchPadd's `ScreenPixel`, `Pixel16`), half of 32: the canvas the menus and choosing screens draw on, the map (`BoardPicture`), the title's menu picture (each 96 KB, was 192 KB) and the cards drawn ahead (`CardSprites`); the bottom screen copies them as they are. The tile faces, the chips and the small icons stay 32-bit sprites, blended into them with their soft edges. Measured in melonDS (the self-playing build with the heap on its stage, the same code at 32 and 16 bits), the heap in use falls about 350 KB and the room left to grow into rises from about 105-150 KB to 460-500 KB: at a game's start 1,470 KB in use and 153 KB of room before, 1,117 KB and 504 KB after; at 14 minutes 1,519 KB and 104 KB before, 1,157 KB and 464 KB after; in the trade room the same. The copy to the screen takes at most 8 ms a frame (17 at 32 bits). In melonDS the self-playing build now plays game after game without stopping (three whole games and into a fourth, 90 minutes), and the watching build a whole game to its results (round 25, 35 minutes); the same code at 32 bits stopped at round 20, 28 minutes in (36 minutes and round 25 on main before, then out of memory in the trade room). The DS's screens show 15-bit colour, and the 32-bit pictures were cut to it on their way there, so fills look as they did and a blend is within a step of five bits (`Canvas_test`); a 16-bit card's pixels are there or not, where its rounded corners were blended.
- **Why a debug build stops:** it opens `LastWords` (ScratchPadd's [`debug_log`](../scratchpadd/debug_log/README.md)): an error that stops the app shows why on the bottom screen (the exception, the heap, the allocation refused and where, each stack's depth), and the DS's CPU exceptions libnds' screen. The DS's padd threads have calico's 8 KB stacks; measured over a game, the table's thread used 5.8 KB at most, the main thread 8.8 KB of its 15.5 KB.
- **The shows' sound marks don't allocate each frame:** each show adds its marks to one vector kept for them (`ShowSounds`), and only while that show is on (`GameShows::soundShows`). Counted with the counting allocator over whole scripted short games, a frame went from about 14 allocations to 9.
- **The DS's depth buffer is coarse:** the board's thin layers (the number chips, the chosen hex's ring) sit high enough, the cameras' near plane far enough out, and the grid between the tiles lies only in the gaps. `BoardView_test` checks them against a model of that buffer (the far find tiles had lost triangles to the grid under them).

### Scripted play

Whole games played through the app's own code with no screens, player 0 by a script, to find the shows cut short or skipped without the player asking:

- **The app's own shows and touch panel:** `ScriptedGame` runs `GameShows` (what ScreenPadd runs), `BottomScreen` and a table paced as `TablePadd` paces it (a move each 0.6 s, a bot's search taking 0.8 s on its thread, its messages answered between moves, held while the shows hold it), a frame at a time on a clock of its own.
- **By the buttons alone:** `--buttons` (`ScriptedGameSettings::buttonsOnly`) has the player never tap: the D-pad takes the board's pointer to a ship, a marked place or a button by the fewest presses (`BoardFocus::towards`) and A chooses it. Each game prints its taps and the player's stalls (backing out after the same screen for many inputs, or the pointer unable to get somewhere), both none in a good run; `ScriptedGameButtons_test` plays 12 short games so every run, and checks that between them the player makes every kind of move a game asks of a person (the start's colony and ship, the home's pay, a ship, a colony, a card bought and kept, a ship moved, the blockade moved, a bank trade, the turn ended).
- **Played as a person plays:** `ScriptedPlayer` reads the touch panel (its mode, its buttons' places, the marked corners and planets, the map's corners) and taps or presses, one input every half second, once what's over the board has played: Roll when the dice wait; Build and down to the row worth most of those it can build, then a marked place and Confirm; when nothing can be built, the bank traded with by the trade room's D-pad if that brings the next build closer; a movable ship touched, a marked corner and Confirm; else End Turn. On a choosing screen it picks, keeps, steals, accepts or declines. Its random choices come from the game's seed, so a run repeats.
- **Builds and trades as the bots' trading rule reckons** (`TradingRule`): the build worth most first, in the rule's order (a colony, a station, a ship, a card); a bank trade only for the rule's next build (at most two resources short), what it holds most beyond that build given for what it's shortest of; an offer to it accepted only when the rule would take it. One idea of what's worth having, the bots' and the scripted player's.
- **Every game ends by the win, four scripted people too:** no game is let off for not ending. `ScriptedGamePaces_test` plays four people and no bots, `scripted_play` exits 1 when a game didn't end (unless `--for` stopped it), and the full check runs a pace of four people (`people=4`) and fails on any game unfinished. Seeds 1 to 1,000 of short games with four people all end (979 s on average), and seeds 1 to 60 of full-length ones (1,684 s).
- **Every show logged** (`ShowLog`): each show's start, how long it moved and how much of that was drawn, and why it was cut short: B pressed or the Animations setting (the player's), B skipping one still to come, a new one replacing it, another drawn in its place, first seen part way, or never seen.
- **Many seeds:** `bazel run //projects/cosmic_hex/handheld:scripted_play -- GAMES [FIRST_SEED]` prints each show cut short unasked, with the moves it came with, and a table of every show by how it ended; `--quick` and `--off` (the Animations setting), `--quick-bots` (Bots' turns Quick), `--ds` (20 frames a second), `--impatient` (B pressed now and then), `--watch` (four bots), `--people N` (N people passing the console round, the rest bots), `--short` (the short games below), `--shows` (every show, not only those cut short: `-- 1 SEED --shows` to study one seed), `--trace` (each input as the screen stood).
- **A seed repeats:** a run plays the same game every time from its seed (the dealer, the bots' search by iterations, the dice's throws, the player's choices and B, all seeded; a clock of its own), in any order and in any build, so a seed that fails can be played again and studied (`ScriptedGame_test`'s `ASeedPlaysTheSameGameAgain`). The consoles' own games, `cosmic-hex-ds-scripted` too, don't repeat: their seed is the clock's, and their bots think for a time, not a number of games.
- **Short games every run:** `ScriptedGame_test` plays 32 seeds and `ScriptedGamePaces_test` 5 at each other pace (Quick, quick bots, a DS's frames, watched, three people and a bot, four people, impatient), each a short game: the agreed rules but for a home exhausted at 4 points and the win at 8 (`TableSettings::winPoints` and `exhaustHomesAt`, the rules' own settings: `ScriptedRuns`' `shortGame`), ending through the rules' own win: seeds 1 to 32 played 1,110 s on average, against 2,319 s for the same seeds' full-length games. Each checks every cause it found stays fixed, and that each game ends by the win, celebrated.
- **Full-length games before merging:** `ScriptedGameLong_test` plays three whole games under the agreed rules (the seeds that first found shows cut short). It's tagged `manual`, so `bazel test //projects/cosmic_hex/...` skips it; run it before merging a change to the shows or the table:

  ```sh
  bazel test --jobs=3 //projects/cosmic_hex/handheld:ScriptedGameLong_test
  ```

- **Seeds once cut short:** the seeds whose shows sweeps of short games once found cut short unasked (the star's choice with a tile turned over before it, salvage's last pick, the roll's prompt over a tile) are played every run by `ScriptedGame_test`'s `ShowsOnceCutShortArePlayedWhole`.
- **Sweeps before merging a change to the shows:** seeds 1 to 200 of short games at each pace (`-- 200 1 --short`, with `--quick`, `--ds`, `--watch`, `--impatient`) and 50 full-length games, every game finished and no show cut short unasked.
- **No one's cards shown to another:** every state a scripted game's screens get is checked against who's looking (`secretsIn`: another's cards or the deck known, another's dealt or kept cards known, anything seen while the console is passed, everything seen before the game's over); `scripted_play` prints `pass-and-play: N people, N passes, N secrets shown`, and the full check runs a pace of three people and a bot (`people=3`) and fails on any secret shown.
- **No choice opens before its show:** each choice the rules ask of the player (the resource picker, the cards to keep) that opens on the touch panel while a show it follows still plays (the dice, a home's die, a find, a card played, the cards dealt, a banner from before) is listed with its time and what it covered (`ScriptedGame::choicesBeforeTheirShows`, worked out apart from the shows' own rule); `scripted_play` prints `the player: … choices before their shows`, and the full check fails on any. Short games' seeds 1 to 20 had 73 before the fix (the star's choice over its die, the cards to keep over their deal) and none after (`ScriptedGame_test`'s `NoChoiceOpensBeforeItsShow`).
- **The log names each cut by what the player did:** a show B ended is "skip pressed"; the next of its kind starting from its beginning in the frame after is a show of its own (only a show moved on in place, part way, as a banner to its waiting prompt, is the skipped one).
- **On a DS:** `cosmic-hex-ds-scripted` plays itself with the same player, its taps and presses given to the app as the stylus and pad would; `cosmic-hex-ds-scripted-buttons` by the buttons alone.

### The code

What the app plays and draws is in `handheld/`, tested on the Mac. The code that calls a renderer, `TopViews` (the views over the board, a file for each show or two, `src/TopViews*.cpp`, sharing what they draw with through `src/TopViewsDrawing.hpp`), `Hud`, `CardPlaces` and `GamePictures`, is a library of its own (`handheld:drawing`), so the rest of the game (`handheld`) and its tests link no renderer; a target using `drawing` links a backend too (on desktops `//projects/scratchpadd/scene/desktop`). On Linux a test linking a library that calls a renderer, with no backend, doesn't link. The consoles' Makefiles build every file in `src/`, as before.

| Part | What it does |
| --- | --- |
| `TableGame` | Seats for people and bots, the dealer, the action log, each move in words |
| `BoardPieces` | Where hexes and corners are, and the pieces' meshes and colours |
| `BoardMotion` | What moved between two moves, part way |
| `BoardView` | The top screen's cameras |
| `BoardPicture` | The bottom map |
| `BottomScreen`, `BoardButtons`, `BoardFocus`, `ChoiceScreens`, `BuildMenu`, `Pickers`, `CardChoices`, `TradeRoom`, `PlayersPanel` | The bottom screen and its choosing screens (a touch handled by its mode's function: `touchBoard`, `touchBuild` and the rest); `BoardFocus`, the D-pad's pointer on the board; `PlayersPanel`, the other players docked on a Mac |
| `Hud`, `BadgeShape`, `RollDice`, `DiceExits`, `PlanetFlourish`, `TopShows`, `TopViews` | What's over the board on the top screen (the shows' timings in `src/TopShows*.cpp`, a file for each bigger show or two, `TopShows.hpp` whole; how the dice leave in `DiceExits`, what comes off a planet turned over in `PlanetFlourish`); each view is told the layout it's drawn in (`StageLayout`: a console's screen, the Mac's two screens or its own layout), chosen once as the stage opens |
| `GameShows`, `ShowCamera`, `BannerQueue`, `TipsAndHint`, `ShowSounds` | The shows a game brings, as its states arrive: started, moved on each frame, taking turns over the board, holding the table, skipped; and what's drawn over the board. One game's state is `GameShows::PerGame`, a new one for each game; apart from it, the show camera as the shows aim it (`ShowCamera`), the banners waiting their turn (`BannerQueue`), the first-time tips and the idle hint's wait (`TipsAndHint`) and the shows' sound timelines (`ShowSounds`) |
| `TableSnapshot`, `ShowTimes` | The game as the screens get it; how long things take on the stage |
| `HowToPlay`, `Tips` | [How to play](#how-to-play) from the title, and the [first-time tips](#first-time-tips) in a game |
| `GameSounds`, `GameSoundSamples`, `GameTunes` | [Sound](#sound): the moments' table and its player, the music, the sound log and its check; the sounds as made ready when the game's built, the [sounds folder](sounds/README.md)'s with them; the tunes |
| `ScriptedPlayer`, `ScriptedGame`, `ShowLog` | [Scripted play](#scripted-play) |
| `Seating`, `PassAndPlay`, `PeopleScreen`, `PassScreen` | [Who's playing](#whos-playing) and [passing the console](#passing-the-console): the seats (people by name, bots), who holds the console and what the screens may see, who's playing's names, the curtain while it's passed |
| `Platform`, `PlatformProfile` | Whether a build is a console's or a desktop's, and has the board's effects, worked out once (`COSMIC_HEX_CONSOLE`, `COSMIC_HEX_DESKTOP`, `COSMIC_HEX_TABLE_EFFECTS`, kept as `#if` where a DS's program leaves code out); each console's numbers (texture sizes, memory budgets, the dice's step) |
| `GameSettings`, `DesignScale` | The settings that shape a game (animations, the bots' pace, close-ups), apart from the screen that changes them, so the table's messages don't need it; the sizes the screens are laid out in (a DS's pixels, scaled: `designScale`, `consoleCappedScale`) and the camera's angle maths the pictures share |
| `GamePictures` | The pictures the top screen draws with, loaded once at the start; `GamePictures_test` loads them as the DS would, its 256 KB of texture memory emulated, with room left for toon textures (and prints what the 3DS's take) |
| `CardFace` | Every card drawn one way, in layers: the shapes texture, each card's layers mesh, and the bottom screen's card pixels |

### The app's files

The app itself is in `handheld/source/`, built by the consoles' Makefiles (every file there). Its parts that need no console (`app_parts`) are also built on the Mac, so clang-tidy checks them.

- **Every DS build fits the most a DS loads** (the linker's region `lma9`, 2.5 MB), the self-playing builds too, which carry the scripted player besides: `full_check.sh` builds them all. The menus' screens (How to play, the setup, the settings, the results) and the scripted player are compiled for size on the DS (`FOR_SIZE` in its Makefile); the rest for speed.
- **The DS program is optimised at link time** (`-flto`, its Makefile), all but the rules and Cyclone's physics, which are compiled as before so their `[[gnu::hot]]` code still goes to ITCM (the Makefile's `hot_in_itcm` renames sections in real objects; an LTO object has none until the link). The linker already dropped sections nothing refers to (`--gc-sections`, calico's `ds9.specs`; `-ffunction-sections -fdata-sections` were set): LTO, seeing the whole program, took every DS build about 121 KB smaller (the self-playing builds from 2.9 KB inside `lma9` to 124 KB inside).

| File | What it holds |
| --- | --- |
| `cosmic_hex_on_a_handheld.cpp` | `main`: the padds started (on a 3DS, the network's too) |
| `TablePadd`, `TableMessages.hpp` | The game on its own thread (TableGame, the bots, the dealer), and what it and the screens say to each other |
| `ScreenPadd.hpp` | The screens' padd, declared; its members defined by role in the files below |
| `ScreenPadd.cpp` | Starting (the game's sounds given to AudioPadd), the frame loop, holding the game, the settings applied |
| `GameFlow.cpp` | A new state handed to the shows (`GameShows`), what they ask of the app, starting and stopping games, the win |
| `BoardDrawing.cpp` | The stage's scenes: the title, the setup's board, the game's board and its pieces |
| `ShowsOverBoard.cpp` | What shows over the board: the HUD, banners, close-ups, the shows' updates, the pointer |
| `TouchPanel.cpp` | The touch panel's picture, the buttons and touch, your moves |
| `MenuScreens` | The title, pause, setup and settings menus, your name, the animations, bots' and sounds' settings |
| `ScreenLayout.hpp` | Where each role draws, and its size |
| `AppBasics.hpp`, `MemoryReadout` | The build's switches (the platform's from `Platform.hpp`) and timings; memory measured for the `-watch` builds |
| `DemoRunPadd` | What the app was asked for as it started: a name for the run, a demo that plays a game between devices by tapping the screens (the desktop's `--demo`, a 3DS's demo builds) |

### Toward one screen

The app draws by role, not by screen (`ScreenLayout.hpp`): the **stage** (the 3D scene: the title, the boards, the shows over them; the top screen) and the **touch panel** (the menus, the flat map and its buttons; the bottom screen). A one-screen version would place both on its one screen:

- **Unchanged:** `TablePadd` and its messages, `GameFlow.cpp`, `MenuScreens`' choices and what they keep, the shows' timing and holds.
- **The stage** (`BoardDrawing.cpp`, `ShowsOverBoard.cpp`) draws through the renderer at `kStageWidth` x `kStageHeight`: on one screen, into its part of the screen (the renderer would need a viewport, or the stage takes the whole screen with the touch panel over it).
- **The touch panel** (`TouchPanel.cpp`, `MenuScreens`) is a picture drawn by the CPU (`BoardPicture`, `Canvas`, `MenuPicture`) and copied to the bottom screen (`ConsoleScreens::BottomScreen`): on one screen it would go to a texture (`Renderer::replace`, as the close-ups do) drawn over or beside the stage, only when it changes.
- **`ScreenLayout.hpp`** would give each area a place (x, y) as well as a size, and the touch handling (`handleTouch`, `MenuScreens::tap`, `scripted`) would take the touch panel's place off each touch.
- **Holding a still frame** (`PlatformProfile::holdStillFrames`, the DS's top screen) would have to count the touch panel's changes too, as both would be one frame.
- **The menus** on the title, setup and settings screens would cover part of the scene behind them, or take the screen in turn with it.

## The layout solver

```sh
bazel run -c opt //projects/cosmic_hex/solver:solve_layouts -- --threes 2 --away 3 --farther yes
```

It searches for boards that meet the constraints you set and prints the best as lines of a layouts file (add them to `layouts/layouts.txt` and simulate with `--layout NAME`). Every board it makes:

- has clusters that never touch each other, the core or a home;
- is the same seen from opposite homes;
- treats the centre like any other hex (any cluster may cover it, or nothing), unless you ask for a lone planet there.

The constraints:

- **Counts:** `--singles`, `--pairs`, `--threes`, `--fours` (a compact diamond of four) and finds, each a value or a floor-ceiling range (`--threes 2`, `--pairs 1-3`).
- **Homes:** on the edge (as the R layouts) or the corners (`--homes corners`, as the S).
- `--centre lone`: a lone planet at the centre.
- `--away N`: finds never touch a cluster of N or more.
- `--farther yes`: from every home, the nearest three, and four, is farther than the nearest pair and single.
- `--nearest-single`, `--nearest-pair`, `--nearest-three`, `--nearest-four A-B`: from every home, that cluster within A to B ship moves.
- `--reach-moves D --in-reach A-B`: every home has A to B planets within D moves.
- `--same-near D`: every home has the same number of planets within each distance up to D moves (unequal near planets were found to make a board unfair where equal access overall didn't show it).

The search: `--attempts N` (boards tried, 20,000 by default), `--keep N` (the best this many, different from each other, 12 by default), `--seed N`, and `--name PREFIX` (the printed layouts' names, V by default).

Distances are a ship's moves along edges from a home's corners. Results come ranked by how equal every home's access to planets is (planets weighted by 1 / (1 + moves)). The library is `solver/` (`LayoutSolver.hpp`), tested on its own.

## Known issues

Found, measured and left for now, each with what might fix it. Take one out when it's fixed. None at present.

## Tests

```sh
bazel test //projects/cosmic_hex/...
```

`Rules_test` checks:

- the board (19 planets, 4 homes, 7 core planets, the 12 zone tiles, with and without the corners variant) and the start;
- a turn's order;
- production, with colonies paying double and a blockaded planet paying nothing;
- the blockade on a 7, and its theft;
- moving, stopping on a face-down tile, which the dealer turns over, with a badge;
- settling, colonies, and at most two stations a planet;
- Core Control;
- contracts bought, dealt, kept and revealed;
- badges cashed in;
- the bank's 4 for 1;
- the zone's salvage and pirates;
- winning on your own turn;
- the other players' contracts hidden from a bot;
- the text of the starting state and of every action;
- two bots playing a whole game to a winner, whose action log replays exactly.

`Views_test` plays 2,000 seeded games between quick random players that buy, keep, play and reveal cards often (the agreed rules with trading, one game in four the rules' first version; 2 to 4 players), in four shards. Every player and an onlooker follows each game on a view fed only the actions as they may see them. After every action (about 2.2 million), each view's checksum matches the host's, its own hand is the host's and it holds none of another's cards, and no player's stream carries another's card. In each shard's first 40 games, each view's whole open state is also compared with the host's, and the moves it offers its player with the host's. `MoveCodec_test` sends every kind of action through its bytes and back, pins the bytes, and refuses what isn't a move or another rules version.

`net_play/`'s tests play [between devices](#play-between-devices), every person the scripted player on a touch panel of their own (`ScriptedSeat`: the panel shown the seat's view, its taps and presses until it makes a move; no screens drawn):

- **`HostTable_test`** joins the host's table and four seats' directly, no network, on a clock of its own: 40 short games of four people, each ending in a win (a game stopped at 4,000 moves fails), games of people and bots, and one under the agreed rules. Every device's view matches the host's after every move, none is sent another's card, and the host's log at the end replays to the same result. Also: the roll's order, intents refused (stale, not theirs, not allowed) with the game going on, a device away pausing the game and catching up, a bot standing in and standing down, the bots waiting for the screens (and no longer than the cap), a checksum out of step caught up, the host gone, another rules version refused; a roll never taken asked for again, and the screens told only what they missed, in three parts round the last roll of it, or another game from its start; a device joining again told the game as it is and how long a bot waits, its person back only once its screens are in the game, and theirs by its token, or by name without one; a stranger refused and told whose name would do, never sent a card; a device whose person joined from another told so, and taking nothing back; a move made while the game waits kept, its player's own, gone if they go, and made once it goes on; and a view out of step never told to the screens.
- **`ScreensBetweenDevices_test`** plays the same with the app's shows and touch panel on two people's seats (`GameShows`, `BottomScreen`), the scripted player waiting for the shows: whatever is queued behind what, with the shows Full, Quick, Off or skipped and up to three bots, a move always comes and every screen shows every roll's number, in order. Also: a device gone while its Roll waits, the game paused for the other one then, a bot standing in, an app closed and opened again in mid game, and nothing chosen lost to a pause; and games whose people leave their devices at random moments, for a moment or for minutes, in every way there is (the device asleep, its screens stuck, a view or the pause menu open, its link lost, its app closed), after each of which everyone gets to their turn: of 10,000 such games none stops, where 18 in 2,000 did. And one left for minutes, asleep or out of reach, is where the game was within 13 s of its person coming back, the last roll shown.
- **`JoiningAgain_test`** joins again by the app's own join screen (`MenuScreens`, tapped by `DemoRunPadd`; its shows are `GameShows`), over the bridge on localhost: an app closed in mid game and opened again, by its person's name or another; one out of its host's reach for too long, sent back to Play together, joining from there, twice; each on the board as it is, the game going on. Also a stranger left at the join screen while the person away is let in; a device sent back to Play together when its person joins from another; the join screen's menus alone, told of made-up tables; and the demo joining by the address it's given.
- **`NetTable_test`** plays over the bridge on localhost: the host's device and three that join, each a system as on its own device. Games over eight seeds, each ending in a win, and one whole game under the agreed rules, every device in step and the log agreeing; a stale move refused; a device dropped on its move and back (the game waiting, then catching it up); a bot taking the seat of one that doesn't come back; the host leaving; another rules version refused; a game through a slower link (`LinkSimulator`: 15 ms and up to 15 more each way, a 300 ms stall about every 2 s, screens taking 20 ms to show a move). It prints the bytes each kind of message took. Also run 3 times under ThreadSanitizer, with `HostTable_test`.
- **`TableWire_test`** sends every message through its bytes and back, pins an intent's and a first hello's (which a host on the first rules version must still read, to refuse it), and refuses bytes that aren't a message.
- **`TableAnnouncement_test`** and **`FindingTables_test`** check a table announced nearby: its bytes and what's ignored, and over the real UDP beacon a joiner finding the host's open lobby and joining it ([the lobby](#the-lobby)).

Each part of the turn has tests of its own, through `Game::apply` and `Game::legalActions` (`Scoring_test`, `Contracts_test`, `Production_test`, `Exploring_test`, `GameStart_test`, `Trading_test`, `BuildingAndMoving_test`), pinning the rules as written; the rules' tests build their games with `rules/tests/TestGames.hpp`.

Coverage:

- **Run:** `bazel coverage --jobs=3 //projects/cosmic_hex/rules/... //projects/cosmic_hex/handheld/...` (the repo's `.bazelrc` has a Mac's coverage use clang's own and write one LCOV report).
- **Read:** `python3 tools/coverage/lcov_table.py bazel-out/_coverage/_coverage_report.dat projects/cosmic_hex` prints each file's lines run, worst first, and the total.
- **What it counts:** lines run by any test, the whole games' too, so a file well covered may still have no tests of its own; the console app's own files (`handheld/source`) aren't built into any test, but the menus, the table's padd and the demo (`app_parts`), which `JoiningAgain_test` runs.

`handheld/`'s tests check what the app plays and draws, each part on its own (`BoardPicture_test`, `BottomScreen_test`, `TopViews_test` and the rest; `DiscoveryLayout_test` lays out a discovery on the DS's screen in Silkscreen and the 3DS's in Orbitron, and checks its words and tile don't overlap or leave the screen, and its backdrop stays behind the tile, and that a token's sharp number and dots stay inside its chip's cream on every platform's font, at each close-up's size and from a few pixels up; `OtherPlayerLayout_test` lays out another player's panel on both handhelds' screens and on screens of other shapes, for hands from none to a thousand cards and up to forty planets, and checks no two parts overlap and all stay on the screen; `CardPlaces_test` checks every card flying to another player lands on their row of the points bars, for 2 to 4 players on both screens; `Hud_test` that a badge's star is inside its hexagon). `GameShows_test`, `ScriptedPlayer_test`, `TableSnapshot_test`, `CardChoices_test`, `BoardButtons_test` and `ButtonMenu_test` check the shows' flow, the scripted player and the touch panel's logic directly, a few moves at a time (`handheld/tests/TestTables.hpp` builds their tables). `GameSounds_test` checks the sounds' table, the settings' steps, its limits and the shows' marks, the fanfare, the music and quieter bots; `GameTunes_test` the tunes, that a game's music changes as it goes and the final round's is tenser, and that the music leaves the DS's channels to the sounds; `GameShows_test` that the dice and cards sound with their shows, at Quick's times, B and Animations Off playing only results, that a ship's flight, a tile, the home die and your turn sound in line with theirs, and a bot's home pays at its quicker pace; `GameSoundsMemory_test` holds the game's sounds to each platform's budget for them, the DS's by a count taken on the DS; `SoundsFolder_test` that a person's file plays as its moment or tune on each platform, the others as they were, and what's said of one that can't, `SoundsFolderBuilt_test` the same through the build, with files made in code, and `SoundsReadme_test` that the folder's README has every name and the right numbers; `TableGameMemory_test` that what the table keeps of the moves stays small over a long game (under 64 bytes a move, the last 8 in words). `CameraRig_test` checks the show camera: twice as close and lower within its speed limits, from a standstill and without overshooting; a new aim keeping its speed; back to the game's camera exactly, wherever it has gone; the game's way of looking kept, never below its lowest; over a player's own look; the same path at a DS's frame rate, a long frame never a jump; how long it needs; and each console's tilt the lowest that keeps a colony's top past the near plane. `ShipCloseUp_test` checks a move's timeline: the way in within its bounds, the flight, none on Quick bots, and the longest within the 3 s a host waits; `BoardMotion_test` the heavy ship's slow lift-off. `GameShows_test` that a move is watched close by the Zoom setting (everyone's, yours, none), the camera stays close a second and eases back, a second move slides there still close, an input ends the move and the camera eases back unheld, a picked ship brings it close, Quick bots have no way in, and Animations Off has none. `BoardView_test` also checks the board fitted to a narrow view and the player's own look (`ViewControl`: as the game's until moved, the wheel between its limits and toward the pointer, the orbit within its turn and tilt, Home). `BottomScreen_test` also checks the log as the dock shows it (the turns, no foot). `BoardPick_test` checks the 3D board under the mouse (the screen's middle where the camera looks, a point drawn anywhere picked back where it is from several cameras, the sky nowhere, the corner nearest) and what's said of each hex. `TableEffects_test` checks a desktop's touches on the board: the dice's tray laid on the board where it's centred, across the camera's view, its floor the board; a falling die raising dust once as it bounces, a resting one none, a frame with no physics step nothing, a knock high in the air none; a ship's puff once as it lands and where, none with no ship flying, the dust gone within a second; a real throw's dust a few times, on the board within the tray; and prints what the shadows and a puff would cost a DS beside the board; and the pieces where the dice roll in the tray's units. `RollDice_test` checks dice thrown among pieces land on the roll the empty glass throws, 40 seeds one after another, their paths changed. `PlanetFlourish_test` checks each planet's flourish and a 6 or an 8's glints: a shape of its own each, none for the rest, over within a discovery, off the number's token, few triangles, a mote turned the right way; `TopViews_test` that a discovery draws them and `DiscoveryLayout_test` that they keep off its words on every screen. `DiceExits_test` checks the dice's exits: a roll's four beats in order and their times, the wind-up before the drag, the squash and the stretch, the beam reaching down and the badge's overshoot, the dice pulled under the badge and ending in its middle on a desktop's table and on a DS's glass (the left one staying left, their shadows going), the beam a few faint triangles, who goes first's warp-out going straight up the screen, and a roll's dice leaving till they're in the badge, their physics still. `RollDice_test` checks a roll's stages in order and their times, that the dice land on a slow screen at the quickest pace, its faces sent once, after its number, and what skipping does at each; `TopViews_test` what's drawn at each (nothing over the dice at rest, an empty badge as they're pulled, the number once they're in it, the longest inside it); `GameShows_test` what a press does at each, the result's sound with the number, and that between devices nothing tells a roll before it. `SharpFaces_test` checks the faces' size from the tile's pixels (a power of two, kept as the camera eases, changed as the window does), drawn a few a frame, shown once all are, the sizes kept and the oldest given back. `FrameMeter_test` checks the measuring build's readout (a second's average and worst, a missed refresh as 33 ms, a still board no period, the worst kept until restarted). `DesktopKeys_test` checks a desktop's keys: each one's command, the pad's keys left without them, a key tapping its board button where it is (nothing where it can't be pressed), pressed again closing its screen, and the menus' keys off the game. `Presses_test` checks what's pressed, however it comes in: heard once as it goes down, and one that's done its work (on from a roll's number) not heard till it's let go, as a button, a touch, a key, that key's button of the pad a frame later or a mouse button, another press meanwhile heard as ever.

- **The tests' pictures show each console's screen in its own font**: each screen drawn for a person to look at (in the test's outputs) is laid out and drawn as its console does it, a DS's in Silkscreen (the font data the DS draws from) and a 3DS's in Orbitron (`handheld/tests/TestPictures.hpp`: `AsConsole`, over ScratchPadd's `Font::PlatformAs`), so a review of a DS picture sees what fits on a DS.

## Dice

`dice/` throws the two dice in Cyclone. The top screen is a glass container (a floor, walls at the screen's edges, a lid); two dice are thrown in from the left, and the faces they settle on are the roll. Then the container can be pulled off the screen, the dice still simulated and sliding on its floor (the handheld app's dice leave another way now: `RollExit`). A seed decides the throw, so the same seed throws the same on the same machine (its numbers are drawn in the same order whatever the compiler, but each platform's arithmetic is its own). When the dice look still but one is on the other, or propped on its edge against it or the glass (about one throw in sixty), it's knocked off, as a cocked die on a table is, until both lie flat on the floor, and never once the roll shows. `DiceTray_test` throws 1,500 seeds and the slowest known at a DS's steps and everyone else's: both flat, settled within the 8 s `RollDice` allows, and the faces it shows the ones it settles on. Among a desktop's pieces a die can still rest on one or against it; the roll comes from the empty glass's throw.

Fairness:

```sh
bazel run -c opt //projects/cosmic_hex/dice:dice_fairness -- 20000
```

It throws them many times and checks each face comes up a sixth of the time and the sums match two fair dice (chi-square). `dice_fairness_float` and `dice_fairness_flex_point16` do the same in the 3DS's float and the DS's 16.16 fixed point. Over 400,000 throws a small bias shows, in each of them: 2 and 5 come up about 16.4 to 16.5% of the time each, not 16.7%. The knock moves no face's share by more than 0.02 percentage points.

`DiceInTurn` throws dice one after another to land on numbers already chosen (who goes first):

1. each throw is first rehearsed unseen from its seed, to see which side lands up;
2. then it's thrown for real, with the die's numbers turned so that side shows the chosen number;
3. dice already settled stay where they are, too heavy for the next to move (a massless body sent Cyclone's contacts to NaN);
4. in lanes, each die's throw is a world of its own (the others are out of its reach behind the lane's walls), so several can be readied (`ready`, a rehearsal each) and thrown together (`throwReady`): a tie thrown again.

`DiceTray::looksStill` says when the two dice are still to the eye (each lying flat on the floor, hardly moving, for 0.3 s), sooner than `settled`; the roll is shown then ([Animation](#animation)).

## Art

`art/` holds SVG drawings the build turns into texture recipes, drawn into textures when the game starts ([ScratchPadd's texture recipes](../scratchpadd/texture_recipe/README.md)). Swap in your own by replacing a file.

| Files | What they are |
| --- | --- |
| `art/*.svg` | The tiles' faces: one drawing a face, the same on every platform (a Mac draws it bigger) |
| `art/make_number_chips.py` | Writes the number chips' SVGs: a planet's number on a round chip, with a dot for each way two dice make it (big enough to stay apart on a DS's small chip; close up, the top screen draws the dots sharp over it) |
| `art/icons/*.svg` | The board screen's button icons |
| `art/cards/*.svg` | The cards' icons, each on a see-through ground the shape of the icon's area (2:1) |
| `art/cards/back_rings.svg`, `back_planets.svg` | The cards' backs (2:3, as the faces): rings of hexagons for action cards, the six kinds of planet on a starfield for resource cards |
| `art/cards/cards.txt` | The cards' words and colours: a line a card, its title band's colour, its title, short title and what it does (the build embeds it; `Art::bandOf` and `Art::wordsOf` read it) |

A card is drawn in layers, one way on both screens (`handheld`'s `CardFace`): its edge, its cream body, its title band in its own colour and its dark art band are plain tinted rounded rectangles; only its icon is a picture. The game writes the title and what it does over them, in the areas `Art.hpp` gives (`kCardTitle`, `kCardArt`, `kCardIcon`, `kCardWords`, in the card's 63 x 94.5 units), so a new icon keeps to its area. `Art_test` checks every card's words fit, in each console's font (the DS's Silkscreen, the 3DS's Orbitron).

- **Every card is one shape, 2:3,** faces and backs on both screens: Show resources' piles and action cards, cards gained, the cards flying (a roll's pay, the starting hand, steals, trades), the home die's card, salvage's, the cards dealt, a card played, another player's panel, the resource picker, the trade room, the cards screen and the keep screen. `CardFace::kHeightPerWidth` (1.5) is its one source: every card's height comes from it (`CardFace::heightOf`, `widthToFit`), and the card's units and the backs' drawings keep to it (a `static_assert`, `Art_test`).
- **A resource card's art fills it under its title:** it has no words, so its dark art band goes down to its foot and its icon sits in the card's middle (`CardFace::artOf`, `iconOf`; the band a shape of its own in the shapes texture, `Shape::TallArtBand`). An action card keeps its art band under its title and its words in the cream under that.
- **An action card's words read whole** where it's shown big (dealt, played): at the screen's words' scale or smaller, down to the bottom screen's, the largest at which every line fits (`cardWordsFit`; checked on both consoles' screens in their fonts by `TopViews_test`); the cards dealt and played are as big as fit the screen for it.
- **One turn-over for every card** (`CardFace::turnOf`): its back narrowing to its edge, then its face widening, as a card turned at a table; the top screen draws it with `turningCard` (the cards dealt, a card played, and resource cards revealed to you).
- **The layers are cheap:** each card's four layers are one mesh (four quads, tinted by their vertices) cut from one small alpha texture shared by every card (`CardFace::shapesPixels`: 64 x 64, a rounded rectangle for each shape of layer, so each is stretched only in its own proportions; its corners may blur). No layer has a texture of its own.
- **The icon is the only picture,** loaded once at `PlatformProfile::cardIconWidth` across (64 on a DS, 128 on a 3DS), as sharp as the biggest card shown, so cards need no close-ups.
- **The icons are a little larger than the layered cards first drew them** (the owner's): an action card's drawing 1.2 times Art's area for it (`CardFace::kIconScale`), a resource's 1.65 times (`kResourceIconScale`: a round mark in the middle of its tall art band). On a card the same height, every icon is at least as big as it was on the 63 x 88 card before the layers (`CardFace_test`), and on every screen the same code draws it (`CardFace::iconOf`).
- **An icon stays inside its art band,** `CardFace::kIconMargin` (2 units) in from its edges: the drawing's see-through ground spills past the band, so only its part inside is kept (`iconOf`, `iconCutOf`, `iconPixels`), its texture padded to the DS's sizes and drawn on its own square. Every drawn pixel of every icon is inside that part (`CardFace_test`); the two wide drawings (the Cartel's five marks, Three of a Kind's three planets) are drawn a little smaller in their SVGs to stay whole. An action card's art band is 34 units tall (it was 30), its words under it 33.5 (they were 37.5, more than the 31 of the cards before the layers; `Art_test` and `TopViews_test` check they still fit).
- **Big cards fit the screen** they're on, with the words round them (`dealtCardBox`, `playedCardBox`, `pickCardBox`, `homePayCardBox`, checked on both screens by `TopViews_test`); the home die and its card scale by the screen's height too where it's shorter for its width (the 3DS's).
- **A title's letters** take their colour from the card's band, on every card view of both screens (`Palette::inkOnBand`, `CardFace::titleInkOf`): dark on a light band (every resource card's), light on a dark one. A title is as large as fits its band (its width and its line's height).

## Models

`models/title_models.blend` holds the title screen's rocket, a placeholder made by `models/make_title_models.py`:

```sh
blender --background --factory-startup --python make_title_models.py -- title_models.blend
```

To use your own, open the `.blend` in Blender and change or replace the object named `Rocket`. The build exports and cooks it for each console (`tools/assets`), simplifying the DS's version to its budget if it needs to.
