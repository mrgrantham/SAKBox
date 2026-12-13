// AppBasics.hpp - what every part of the Cosmic Hex app shares: the
// build's switches, its clock, and how long things take on screen
// (ShowTimes.hpp)
#pragma once

#include <CosmicHex/Handheld/ShowTimes.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <algorithm>
#include <chrono>

namespace CosmicHex::Handheld::App {

namespace Scene = ScratchPadd::Scene;

// The build that watches four bots by itself (COSMIC_HEX_WATCH_AT_START:
// the -watch apps), for unattended runs in an emulator or on a console,
// with what each frame costs and the memory on the stage
#if defined(COSMIC_HEX_WATCH_AT_START)
constexpr bool kWatchAtStart = true;
#else
constexpr bool kWatchAtStart = false;
#endif

// The memory on the stage: the -watch builds, and a debug build (-c dbg),
// whose stage also shows each thread's stack, the most it has used
#if defined(SAKBOX_DEBUG)
constexpr bool kMemoryOnStage = true;
#else
constexpr bool kMemoryOnStage = kWatchAtStart;
#endif

// The build that plays itself (COSMIC_HEX_SCRIPTED_PLAY: the -scripted
// app): the person's taps and buttons from the scripted player
// (ScriptedPlayer), as the Mac's scripted runs make them, game after game
#if defined(COSMIC_HEX_SCRIPTED_PLAY)
constexpr bool kScriptedPlay = true;
#else
constexpr bool kScriptedPlay = false;
#endif
// ...with the buttons alone, no taps (COSMIC_HEX_SCRIPTED_BUTTONS: the
// -scripted-buttons app): the D-pad's pointer seen stepping over the board
#if defined(COSMIC_HEX_SCRIPTED_BUTTONS)
constexpr bool kScriptedButtons = true;
#else
constexpr bool kScriptedButtons = false;
#endif

// The app on a desktop (no console: the desktop app, ../../desktop): its
// screens can be driven from outside (a demo's taps and buttons, the
// scripted player asked for, a name for the run), which a console's own
// scripted builds do from within
#if !defined(__NDS__) && !defined(__3DS__)
// (and for what a console's program leaves out altogether, not only skips:
// a desktop's mouse and keys and its docked panels; the DS's self-playing
// builds are within a few hundred bytes of the most it loads)
#define COSMIC_HEX_ON_A_DESKTOP 1
constexpr bool kOnADesktop = true;
#else
constexpr bool kOnADesktop = false;
#endif

// The DS's measuring build (COSMIC_HEX_EFFECTS_METER: the -watch-effects
// app): the watching build with the board's effects on and what its frames
// cost on the stage (FrameMeter), SELECT turning the effects off and on, to
// be read on a DS before they're turned on there
#if defined(COSMIC_HEX_EFFECTS_METER)
constexpr bool kEffectsMeter = true;
#else
constexpr bool kEffectsMeter = false;
#endif

// The board's effects (TableEffects: a ship's puff of dust as it lands,
// soft shadows under the pieces): a desktop's and a 3DS's; a DS's program
// leaves them out but in its measuring build (the dice rolled on the table
// and their dust are a desktop's alone: COSMIC_HEX_ON_A_DESKTOP)
#if defined(COSMIC_HEX_ON_A_DESKTOP) || defined(__3DS__) || defined(COSMIC_HEX_EFFECTS_METER)
#define COSMIC_HEX_TABLE_EFFECTS 1
#endif

// A 3DS's demo builds (COSMIC_HEX_DEMO_HOST, COSMIC_HEX_DEMO_JOIN: the
// -demo-host and -demo-join apps), which play a game between devices by
// themselves as the desktop app's --demo does (DemoRunPadd), for an
// emulator, where nothing may tap for them
#if defined(COSMIC_HEX_DEMO_HOST) || defined(COSMIC_HEX_DEMO_JOIN)
constexpr bool kDemo = true;
#else
constexpr bool kDemo = false;
#endif
// ...so the screens are driven from outside on a desktop and in a demo
constexpr bool kDrivenFromOutside = kOnADesktop || kDemo;

// A desktop's look (the owner's first effects for the Mac): a dark outline
// round the pieces (the scene's hull outlines), and a softer light (a fill
// light from the other side, more of the ambient); a console keeps its own
constexpr bool kOutlinedPieces = kOnADesktop;
constexpr bool kSofterLight = kOnADesktop;

// The title screen: the 3D scene, or the plain text title (false). Which
// one a player sees, and how it's chosen, is an open question on the
// roadmap page; the scene for now
constexpr bool kTitleScene = true;

// How long the title takes to fade in from black, once the start's work
// is done (a little after the last)
constexpr double kSecondsTitleFadeIn = 0.6;

using Clock = std::chrono::steady_clock;
// The seconds since `start`
inline double secondsSince(Clock::time_point start) {
  return std::chrono::duration<double>(Clock::now() - start).count();
}

} // namespace CosmicHex::Handheld::App
