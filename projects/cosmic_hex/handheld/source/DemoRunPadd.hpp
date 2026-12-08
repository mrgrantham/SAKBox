// DesktopRunPadd.hpp - what the desktop app was asked for on its command
// line, carried out on its screens: the person's name for this run (several
// windows on one Mac, each its own person), and a demo that plays itself
// through a game between devices, as a person would, by tapping the touch
// panel: the host opening a table and starting it once enough are in, or a
// joiner picking the host from the tables nearby (or typing its address)
// and typing its code; then the scripted player takes their turns. For
// demos and checks by eye; nothing it does is anything a person couldn't
// (the taps land where the screens' own buttons are).
//
//   DesktopRunPadd::ask({.name = "Lee", .demo = Demo::Join, .code = "K7QM"});
#pragma once

#include <CosmicHex/Handheld/TableMessages.hpp>

#include <ScratchPadd/ScratchPadd.hpp>

#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Desktop {

struct DesktopRun {
  enum class Demo : std::uint8_t { None, Host, Join };
  std::string name; // (none: the settings')
  Demo demo = Demo::None;
  std::string code;      // (the host's code: the host makes it so; a joiner types it)
  std::string address;   // (a joiner types it; none: picks the host from those nearby)
  int people = 3;        // (the host starts once this many are in)
  double startAfter = 5; // (seconds before the first tap: the splash gone, the title in)
};

class DesktopRunPadd : public ScratchPadd::Base {
public:
  // This run's, set before the system starts
  static void ask(DesktopRun run);

  explicit DesktopRunPadd(ScratchPadd::System *system);
  std::string name() override { return "DesktopRunPadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    return std::chrono::milliseconds(50);
  }
  void starting() override;
  void repeat() override;

private:
  using Clock = std::chrono::steady_clock;
  // A step of the demo: once it's ready (always, if none), a wait, then
  // what it does
  struct Step {
    double wait = 0;
    std::function<void()> act;
    std::function<bool()> ready;
  };
  void planHost();
  void planJoin();
  void tap(float x, float y);
  // A tap on a button of the title, on Together's, on the join screen (a
  // table nearby by its row), on its keyboard (a key by its id), on the lobby's
  void tapMenu(std::size_t labels, std::size_t button);
  void tapJoin(int id);
  // The row of the first table nearby that can be joined (none: none yet)
  std::optional<int> joinableRow() const;
  void tapKey(int id, std::size_t most);
  void tapLobby(int id);
  void type(const std::string &text, std::size_t most, double each);

  DesktopRun run_;
  Handheld::TableNews news_;
  std::vector<Handheld::TableNearby> nearby_;
  std::vector<Step> steps_;
  std::size_t next_ = 0;
  std::optional<Clock::time_point> readySince_;
};

} // namespace CosmicHex::Desktop
