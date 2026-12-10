// Cosmic Hex on a Nintendo 3DS or DS, in padds (one app, built for each:
// ../3ds, ../ds; the few differences in #if blocks and PlatformProfile):
// the agreed rules (the rules library's agreedRules, on R3), the bots as the
// simulator plays them, fewer iterations a move.
//
//   ScreenPadd (main thread)  the screens (ScreenPadd.hpp): the board in 3D
//              on the stage, the top screen (the scene layer's 3DS or DS
//              backend: the tiles' faces (art/), stations, colonies, ships
//              and the blockade in the players' colours, toon shaded, with
//              the round, points, resources and the last move over it); and
//              the touch panel, the bottom screen: the menus, and the board
//              drawn flat (BoardPicture), to touch and zoom
//   TablePadd  (own thread)  plays the game (TableGame): the dealer's draws
//              and the bots' moves, one at a time, paced so they can be
//              watched, and sends ScreenPadd each new state (TablePadd.hpp)
//   AudioPadd  (own thread)  plays the game's sounds, as ScreenPadd asks
//              (GameSounds): on the DS's hardware sound channels, on the
//              3DS through its DSP (AudioPadd.hpp picks)
//   NetworkPadd, TableBridge, TableBeacon, HostTablePadd, SeatTablePadd
//              (the 3DS's alone) a game between devices over Wi-Fi
//              (../../net_play): hosted here (and announced nearby while
//              its lobby is open), or found nearby and joined; and a debug
//              build's log served on port 5005. A DS has no network here:
//              its program leaves them out
//   DemoRunPadd (the 3DS's demo builds) plays a game between devices by
//              itself, hosting or joining (DemoRunPadd.hpp)
//
// On your move: touch the board or its buttons, or the pad (up, down, left,
// right, A to choose, B back). Watching: A pauses or goes on.
// X held with R/L: zoom the bottom board in and out   L/R: left and right
// on a choosing screen   touch: a corner, a ship, a button (drag: move the
// board when zoomed)   START: pause
#include "ScreenPadd.hpp"
#include "TablePadd.hpp"
#if defined(COSMIC_HEX_DEMO_HOST) || defined(COSMIC_HEX_DEMO_JOIN)
#include "DemoRunPadd.hpp"
#endif

#include <AudioPadd.hpp>
#include <ScratchPadd/AboutPadd.hpp>
#include <ScratchPadd/AppEnded/AppEnded.hpp>
#include <ScratchPadd/ConsoleScreens/ConsoleScreens.hpp>
#include <ScratchPadd/DebugLog/LastWords.hpp>
#include <ScratchPadd/DebugLog/Session.hpp>
#include <ScratchPadd/Input/GamePadd.hpp>
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/StartupSplash/StartupSplash.hpp>
#include <ScratchPadd/Storage/StoragePadd.hpp>
#if defined(__3DS__)
#include <CosmicHex/NetPlay/TablePadds.hpp>
#include <ScratchPadd/Network/NetworkPadd.hpp>
#endif

#include <spdlog/spdlog.h>

#if defined(COSMIC_HEX_BENCH)
#include "CosmicHexBench.hpp"
#endif

namespace {

namespace App = CosmicHex::Handheld::App;

// The app's padds, with those a console adds
template <typename... More>
using AppSystem =
    ScratchPadd::SystemImplementation<ScratchPadd::AboutPadd, ScratchPadd::Input::GamePadd,
                                      App::ScreenPadd, App::TablePadd,
                                      ScratchPadd::Storage::StoragePadd, AudioPadd, More...>;
#if defined(__3DS__)
template <typename... More>
using WithNetwork = AppSystem<ScratchPadd::Network::NetworkPadd, CosmicHex::NetPlay::TableBridge,
                              CosmicHex::NetPlay::TableBeacon, CosmicHex::NetPlay::HostTablePadd,
                              CosmicHex::NetPlay::SeatTablePadd, More...>;
#endif
#if defined(COSMIC_HEX_DEMO_HOST) || defined(COSMIC_HEX_DEMO_JOIN)
using ThisSystem = WithNetwork<App::DemoRunPadd>;
// (the demo's join code: the host makes it so, a joiner types it; and
// its first tap, once the title's in, the splash's pictures all drawn)
constexpr const char *kDemoCode = "K7QM";
constexpr double kDemoStartAfter = 20;
#elif defined(__3DS__)
using ThisSystem = WithNetwork<>;
#else
using ThisSystem = AppSystem<>;
#endif

} // namespace

int main() {
  namespace ConsoleScreens = ScratchPadd::ConsoleScreens;
  spdlog::set_level(spdlog::level::off); // the screens are for the padds
#if defined(COSMIC_HEX_BENCH) && defined(__NDS__)
  // The -bench build: its timings on the bottom screen, nothing else
  // running, then wait to be switched off
  consoleDemoInit();
  CosmicHexBench::run();
  while (ConsoleScreens::keepRunning())
    ConsoleScreens::waitForTheRefresh();
  return 0;
#endif
  // (black until the splash fades in: the setup below shows nothing)
  ScratchPadd::StartupSplash::darkenScreens();
  const ConsoleScreens::Graphics graphics; // (before ScreenPadd's Display)
#if defined(SAKBOX_DEBUG)
  ScratchPadd::DebugLog::Session log; // a debug build's log, over Wi-Fi
  // (and why it stopped, if an error stops it; on a DS, how deep the
  // main thread's stack goes, measured)
  const ScratchPadd::DebugLog::LastWords lastWords;
  ScratchPadd::StackDepth::paintThisThread("main", true);
#endif
#if defined(COSMIC_HEX_DEMO_HOST)
  // (starting once two are in)
  App::DemoRunPadd::ask({.name = "3DS",
                         .demo = App::DemoRun::Demo::Host,
                         .code = kDemoCode,
                         .people = 2,
                         .startAfter = kDemoStartAfter});
#elif defined(COSMIC_HEX_DEMO_JOIN)
  App::DemoRunPadd::ask({.name = "3DS",
                         .demo = App::DemoRun::Demo::Join,
                         .code = kDemoCode,
                         .startAfter = kDemoStartAfter});
#endif
  {
    ThisSystem system;
    system.instantiate();
    system.start(); // returns when ScreenPadd stops it (START)
  }
  ScratchPadd::AppEnded::show(); // ("<its title> has ended.")
  return 0;
}
