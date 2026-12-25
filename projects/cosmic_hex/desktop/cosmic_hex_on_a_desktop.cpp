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
//       [--layout desktop|two-screens]  (the app's own layout, the default: the board the
//                           window, the touch panel docked on the right; or the two screens)
//       [--ui-size 1|2]     (the desktop layout's: points to a panel's pixel, and the HUD's)
//       [--screens top-big|touch-big|side-by-side|top-only|touch-only]
//                           (how they're shown at first; the swap button, X, V and C change it)
//       [--small-scale half|same|1..8]  (the small screen: half the big one's scale, the
//                           same, or that many points a console pixel)
//       [--demo host --code CODE --people N | --demo join --code CODE [--address ADDRESS]]
//                           (a joiner without an address picks the host from those nearby)
//       [--after SECONDS]   (the demo's first tap: after the title's come in)
//       [--record FOLDER]   (the window as frames, ten a second; drawn hidden)
//       [--record-as window|stacked]  (the frames as the window shows the screens, or
//                           stacked as a 3DS has them)
// The window opens as it was last closed (its layout, size and place, kept
// in window.txt in the app's files folder); the command line over that. A
// recording neither reads nor keeps it, so it's the same every time.
#include "DemoRunPadd.hpp"
#include "ScreenPadd.hpp"
#include "TablePadd.hpp"

#include <AudioPadd.hpp>
#include <CosmicHex/Handheld/DesktopKeys.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/NetPlay/TablePadds.hpp>
#include <ScratchPadd/ConsoleScreens/ConsoleScreens.hpp>
#include <ScratchPadd/Input/GamePadd.hpp>
#include <ScratchPadd/Network/NetworkPadd.hpp>
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/Storage/StoragePadd.hpp>

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace {

using CosmicHex::Handheld::App::DemoRun;
using ScratchPadd::ConsoleScreens::Arrangement;
using ScratchPadd::ConsoleScreens::Recorded;
using ScratchPadd::ConsoleScreens::Screen;
using ScratchPadd::ConsoleScreens::ScreenChoice;
using ScratchPadd::ConsoleScreens::SmallSize;
using ScratchPadd::ConsoleScreens::Window;
using ScratchPadd::ConsoleScreens::WindowLayout;

int usage() {
  std::fprintf(
      stderr,
      "usage: cosmic_hex [--name NAME] [--at LEFT,TOP] [--size WIDTH,HEIGHT]\n"
      "                  [--layout desktop|two-screens] [--ui-size 1|2]\n"
      "                  [--screens top-big|touch-big|side-by-side|top-only|touch-only]\n"
      "                  [--small-scale half|same|1..8]\n"
      "                  [--demo host|join] [--code CODE] [--address ADDRESS] [--people N]\n"
      "                  [--after SECONDS] [--record FOLDER] [--record-as window|stacked]\n");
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

// The pad, the keyboard laid onto it with the desktop's keys
// (DesktopKeys::keyMap: the game's commands' keys left to them)
class DesktopGamePadd : public ScratchPadd::Input::GamePadd {
public:
  explicit DesktopGamePadd(ScratchPadd::System *system) : GamePadd(system) {
    reader().setKeyMap(CosmicHex::Handheld::DesktopKeys::keyMap());
  }
};

// What the command line asks of the window, each over what's remembered
struct WindowAsked {
  std::optional<std::string> title;
  std::optional<std::pair<int, int>> at, size;
  std::optional<ScreenChoice> screens;
  std::optional<SmallSize> small;
  std::optional<WindowLayout> layout;
  std::optional<int> uiSize;
  std::string record;
  Recorded recordAs = Recorded::AsShown;

  Window over(Window window) const {
    if (title)
      window.title = *title;
    if (at)
      std::tie(window.left, window.top) = *at;
    if (size)
      std::tie(window.width, window.height) = *size;
    if (screens) {
      // (the small screen's size is its own setting)
      const SmallSize kept = window.screens.small;
      window.screens = *screens;
      window.screens.small = kept;
    }
    if (small)
      window.screens.small = *small;
    if (layout)
      window.layout = *layout;
    if (uiSize)
      window.uiSize = uiSize;
    window.record = record;
    window.recordAs = recordAs;
    return window;
  }
};

// Two whole numbers as "A,B" (none: not that)
std::optional<std::pair<int, int>> pairFrom(const std::string &value) {
  std::pair<int, int> pair;
  const char *end = value.data() + value.size();
  const auto first = std::from_chars(value.data(), end, pair.first);
  if (first.ec != std::errc{} || first.ptr == end || *first.ptr != ',')
    return std::nullopt;
  const auto second = std::from_chars(first.ptr + 1, end, pair.second);
  if (second.ec != std::errc{} || second.ptr != end)
    return std::nullopt;
  return pair;
}

} // namespace

int main(int argc, char **argv) {
  DemoRun run;
  WindowAsked asked;
  for (int i = 1; i < argc; ++i) {
    const std::string_view flag = argv[i];
    if (i + 1 >= argc)
      return usage();
    const std::string value = argv[++i];
    if (flag == "--name") {
      run.name = value;
      asked.title = "Cosmic Hex: " + value;
    } else if (flag == "--at") {
      asked.at = pairFrom(value);
      if (!asked.at)
        return usage();
    } else if (flag == "--size") {
      asked.size = pairFrom(value);
      if (!asked.size)
        return usage();
    } else if (flag == "--screens") {
      asked.screens = screensNamed(value);
      if (!asked.screens)
        return usage();
    } else if (flag == "--small-scale") {
      asked.small = ScratchPadd::ConsoleScreens::smallSizeNamed(value);
      if (!asked.small)
        return usage();
    } else if (flag == "--layout" && (value == "desktop" || value == "two-screens")) {
      asked.layout = value == "desktop" ? WindowLayout::Desktop : WindowLayout::TwoScreens;
    } else if (flag == "--ui-size") {
      asked.uiSize = ScratchPadd::ConsoleScreens::uiSizeNamed(value);
      if (!asked.uiSize)
        return usage();
    } else if (flag == "--demo" && (value == "host" || value == "join")) {
      run.demo = value == "host" ? DemoRun::Demo::Host : DemoRun::Demo::Join;
    } else if (flag == "--code") {
      run.code = value;
    } else if (flag == "--address") {
      run.address = value;
    } else if (flag == "--people") {
      const auto [end, error] =
          std::from_chars(value.data(), value.data() + value.size(), run.people);
      if (error != std::errc{} || end != value.data() + value.size())
        return usage();
    } else if (flag == "--after") {
      char *end = nullptr;
      run.startAfter = std::strtod(value.c_str(), &end);
      if (end != value.c_str() + value.size())
        return usage();
    } else if (flag == "--record") {
      asked.record = value;
    } else if (flag == "--record-as" && (value == "window" || value == "stacked")) {
      asked.recordAs = value == "window" ? Recorded::AsShown : Recorded::Stacked;
    } else {
      return usage();
    }
  }
  // (a recording is the same every time: nothing remembered read or kept)
  Window window =
      asked.record.empty()
          ? asked.over(ScratchPadd::ConsoleScreens::remembered(
                {.title = "Cosmic Hex", .layout = WindowLayout::Desktop, .remember = "window.txt"}))
          : asked.over({.title = "Cosmic Hex", .layout = WindowLayout::Desktop});
  // (the folded dock's tab under the HUD's badges, top right: as low as
  // they reach at their console size, and drawn bigger on a wider board)
  window.cornerKept = static_cast<int>(std::ceil(CosmicHex::Handheld::badgesBottom(400)));
  window.cornerGrowsPast = static_cast<int>(CosmicHex::Handheld::kConsoleSizeUpTo);
  ScratchPadd::ConsoleScreens::placeWindow(window);
  CosmicHex::Handheld::App::DemoRunPadd::ask(run);
  ScratchPadd::SystemImplementation<
      DesktopGamePadd, CosmicHex::Handheld::App::ScreenPadd, CosmicHex::Handheld::App::TablePadd,
      ScratchPadd::Storage::StoragePadd, AudioPadd, ScratchPadd::Network::NetworkPadd,
      CosmicHex::NetPlay::TableBridge, CosmicHex::NetPlay::TableBeacon,
      CosmicHex::NetPlay::HostTablePadd, CosmicHex::NetPlay::SeatTablePadd,
      CosmicHex::Handheld::App::DemoRunPadd>
      system;
  system.instantiate();
  system.start(); // returns when ScreenPadd stops it (Quit, a window closed, or none to open)
  return ScratchPadd::ConsoleScreens::stageError().empty() ? 0 : 1;
}
