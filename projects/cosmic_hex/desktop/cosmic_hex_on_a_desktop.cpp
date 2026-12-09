// Cosmic Hex on a Mac: the consoles' app (../handheld/source) in one
// window, its top screen and its touch panel, one big and the other small
// or the two side by side (the mouse the stylus: ScratchPadd's
// console_screens:desktop), with the 3DS's screens and bots,
// and a table between devices (../net_play): play together over the
// network, hosting a game or joining one: one heard nearby, or by its
// host's address; with its code.
//
//   ScreenPadd     (main thread)  the screens, as on a console
//   TablePadd      (own thread)   a game on this machine
//   NetworkPadd, TableBridge, TableBeacon, HostTablePadd, SeatTablePadd
//                  a game between devices: hosted here (and announced on
//                  the local network while its lobby is open), or found
//                  nearby and joined, and this machine's person's seat at it
//   AudioPadd      the game's sounds
//   DemoRunPadd    the command line's asks: a name for this run, a demo
//
//   bazel run -c opt //projects/cosmic_hex/desktop:cosmic_hex -- [--name NAME] [--at LEFT,TOP]
//       [--size WIDTH,HEIGHT]  (the window's, in points; as the screens need, at first)
//       [--screens top-big|touch-big|side-by-side|top-only|touch-only]
//                           (how they're shown at first; the swap button, X, V and C change it)
//       [--demo host --code CODE --people N | --demo join --code CODE [--address ADDRESS]]
//                           (a joiner without an address picks the host from those nearby)
//       [--after SECONDS]   (the demo's first tap: after the title's come in)
//       [--record FOLDER]   (the window as frames, ten a second; drawn hidden)
#include "DemoRunPadd.hpp"
#include "ScreenPadd.hpp"
#include "TablePadd.hpp"

#include <AudioPadd.hpp>
#include <CosmicHex/NetPlay/TablePadds.hpp>
#include <ScratchPadd/ConsoleScreens/ConsoleScreens.hpp>
#include <ScratchPadd/Input/GamePadd.hpp>
#include <ScratchPadd/Network/NetworkPadd.hpp>
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/Storage/StoragePadd.hpp>

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

namespace {

using CosmicHex::Handheld::App::DemoRun;
using ScratchPadd::ConsoleScreens::Arrangement;
using ScratchPadd::ConsoleScreens::Screen;
using ScratchPadd::ConsoleScreens::ScreenChoice;

int usage() {
  std::fprintf(
      stderr,
      "usage: cosmic_hex [--name NAME] [--at LEFT,TOP] [--size WIDTH,HEIGHT]\n"
      "                  [--screens top-big|touch-big|side-by-side|top-only|touch-only]\n"
      "                  [--demo host|join] [--code CODE] [--address ADDRESS] [--people N]\n"
      "                  [--after SECONDS] [--record FOLDER]\n");
  return 2;
}

// How --screens names the screens' first arrangement (none: not one of them)
std::optional<ScreenChoice> screensNamed(const std::string &name) {
  if (name == "top-big")
    return ScreenChoice{};
  if (name == "touch-big")
    return ScreenChoice{.main = Screen::Touch};
  if (name == "side-by-side")
    return ScreenChoice{.arrangement = Arrangement::SideBySide};
  if (name == "top-only")
    return ScreenChoice{.smallHidden = true};
  if (name == "touch-only")
    return ScreenChoice{.main = Screen::Touch, .smallHidden = true};
  return std::nullopt;
}

} // namespace

int main(int argc, char **argv) {
  DemoRun run;
  ScratchPadd::ConsoleScreens::Window window{.title = "Cosmic Hex"};
  for (int i = 1; i < argc; ++i) {
    const std::string_view flag = argv[i];
    if (i + 1 >= argc)
      return usage();
    const std::string value = argv[++i];
    if (flag == "--name") {
      run.name = value;
      window.title = "Cosmic Hex: " + value;
    } else if (flag == "--at") {
      if (std::sscanf(value.c_str(), "%d,%d", &window.left, &window.top) != 2)
        return usage();
    } else if (flag == "--size") {
      if (std::sscanf(value.c_str(), "%d,%d", &window.width, &window.height) != 2)
        return usage();
    } else if (flag == "--screens") {
      const std::optional<ScreenChoice> screens = screensNamed(value);
      if (!screens)
        return usage();
      window.screens = *screens;
    } else if (flag == "--demo" && (value == "host" || value == "join")) {
      run.demo = value == "host" ? DemoRun::Demo::Host : DemoRun::Demo::Join;
    } else if (flag == "--code") {
      run.code = value;
    } else if (flag == "--address") {
      run.address = value;
    } else if (flag == "--people") {
      run.people = std::atoi(value.c_str());
    } else if (flag == "--after") {
      run.startAfter = std::atof(value.c_str());
    } else if (flag == "--record") {
      window.record = value;
    } else {
      return usage();
    }
  }
  ScratchPadd::ConsoleScreens::placeWindow(window);
  CosmicHex::Handheld::App::DemoRunPadd::ask(run);
  ScratchPadd::SystemImplementation<
      ScratchPadd::Input::GamePadd, CosmicHex::Handheld::App::ScreenPadd,
      CosmicHex::Handheld::App::TablePadd, ScratchPadd::Storage::StoragePadd, AudioPadd,
      ScratchPadd::Network::NetworkPadd, CosmicHex::NetPlay::TableBridge,
      CosmicHex::NetPlay::TableBeacon, CosmicHex::NetPlay::HostTablePadd,
      CosmicHex::NetPlay::SeatTablePadd, CosmicHex::Handheld::App::DemoRunPadd>
      system;
  system.instantiate();
  system.start(); // returns when ScreenPadd stops it (Quit, or a window closed)
  return 0;
}
