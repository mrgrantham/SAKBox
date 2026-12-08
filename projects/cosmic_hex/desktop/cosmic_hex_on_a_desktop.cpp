// Cosmic Hex on a Mac: the consoles' app (../handheld/source) in two
// windows, its top screen and its touch panel (the mouse its stylus:
// ScratchPadd's console_screens:desktop), with the 3DS's screens and bots,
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
//   DesktopRunPadd the command line's asks: a name for this run, a demo
//
//   bazel run -c opt //projects/cosmic_hex/desktop:cosmic_hex -- [--name NAME] [--at LEFT,TOP]
//       [--demo host --code CODE --people N | --demo join --code CODE [--address ADDRESS]]
//                           (a joiner without an address picks the host from those nearby)
//       [--after SECONDS]   (the demo's first tap: after the title's come in)
//       [--record FOLDER]   (both screens as frames, ten a second; the windows hidden)
#include "DesktopRunPadd.hpp"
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
#include <string>
#include <string_view>

namespace {

using CosmicHex::Desktop::DesktopRun;

int usage() {
  std::fprintf(stderr, "usage: cosmic_hex [--name NAME] [--at LEFT,TOP] [--demo host|join]\n"
                       "                  [--code CODE] [--address ADDRESS] [--people N]\n"
                       "                  [--after SECONDS] [--record FOLDER]\n");
  return 2;
}

} // namespace

int main(int argc, char **argv) {
  DesktopRun run;
  ScratchPadd::ConsoleScreens::Windows windows{.title = "Cosmic Hex"};
  for (int i = 1; i < argc; ++i) {
    const std::string_view flag = argv[i];
    if (i + 1 >= argc)
      return usage();
    const std::string value = argv[++i];
    if (flag == "--name") {
      run.name = value;
      windows.title = "Cosmic Hex: " + value;
    } else if (flag == "--at") {
      if (std::sscanf(value.c_str(), "%d,%d", &windows.left, &windows.top) != 2)
        return usage();
    } else if (flag == "--demo" && (value == "host" || value == "join")) {
      run.demo = value == "host" ? DesktopRun::Demo::Host : DesktopRun::Demo::Join;
    } else if (flag == "--code") {
      run.code = value;
    } else if (flag == "--address") {
      run.address = value;
    } else if (flag == "--people") {
      run.people = std::atoi(value.c_str());
    } else if (flag == "--after") {
      run.startAfter = std::atof(value.c_str());
    } else if (flag == "--record") {
      windows.record = value;
    } else {
      return usage();
    }
  }
  ScratchPadd::ConsoleScreens::placeWindows(windows);
  CosmicHex::Desktop::DesktopRunPadd::ask(run);
  ScratchPadd::SystemImplementation<
      ScratchPadd::Input::GamePadd, CosmicHex::Handheld::App::ScreenPadd,
      CosmicHex::Handheld::App::TablePadd, ScratchPadd::Storage::StoragePadd, AudioPadd,
      ScratchPadd::Network::NetworkPadd, CosmicHex::NetPlay::TableBridge,
      CosmicHex::NetPlay::TableBeacon, CosmicHex::NetPlay::HostTablePadd,
      CosmicHex::NetPlay::SeatTablePadd, CosmicHex::Desktop::DesktopRunPadd>
      system;
  system.instantiate();
  system.start(); // returns when ScreenPadd stops it (Quit, or a window closed)
  return 0;
}
