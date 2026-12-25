// Games between devices with the app's screens on each: the host's table and
// two seats' (HostTable, SeatTable) joined directly, no network, and on each
// seat the shows (GameShows), the touch panel and the scripted player, which
// waits for the shows as a person does, on a clock of the test's own. The
// table goes on after 3 s whatever the screens still show (paceCap) and a
// person's turn can run ahead of its shows, so shows queue as they never do
// in a game on one device: none may stop the game.
#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/GameShows.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/ScriptedPlayer.hpp>
#include <CosmicHex/Handheld/ShowTimes.hpp>
#include <CosmicHex/NetPlay/HostTable.hpp>
#include <CosmicHex/NetPlay/SeatTable.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::NetPlay;
using namespace std::chrono_literals;

namespace {

using Handheld::BottomScreen;
using Handheld::GameShows;
using Handheld::ScriptedInput;
using Time = Clock::time_point;

constexpr int kWidth = 256, kHeight = 192; // (a DS's touch panel)
constexpr auto kMessage = 5ms;             // (a message between two threads)

// One device: its seat's table, and its screens as the app runs them
// (SeatTablePadd's and ScreenPadd's parts, without the padds)
class Device {
public:
  Device(std::uint64_t seed, Clock::duration frame, SeatTable::Send send)
      : seat({.name = "Person",
              .showFor = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::duration<double>(Handheld::kSecondsAMove))},
             std::move(send)),
        shows(static_cast<float>(kWidth), Time{}), frame_(frame), screen_(kWidth, kHeight),
        map_(kWidth, kHeight, ScratchPadd::TextureRecipe::Smoothing::Coarse), player_(seed) {
    screen_.setMap(&map_);
    shows.setBottomScreen(&screen_);
    shows.setInGame(true);
    shows.setCloseUps(Handheld::CloseUps::Everyone);
    Handheld::Tips tips;
    tips.setOn(true);
    shows.setTips(tips);
    shows.setHooks({.hold =
                        [this](bool on) {
                          toTable_.push_back(
                              {now_ + kMessage, [this, on] { seat.holdShown(on, now_); }});
                        },
                    .play =
                        [this](const Action &move) {
                          toTable_.push_back({now_ + kMessage, [this, move] { seat.play(move); }});
                        },
                    .diceRolled = {},
                    .closeUpTile = {},
                    .tipsSeen = {},
                    .takeConsole = {}});
  }
  // (its hooks hold on to it: it stays where it's made)
  Device(const Device &) = delete;
  Device &operator=(const Device &) = delete;

  void tick(Time now) {
    now_ = now;
    handOn(toTable_);
    seat.advance(now_);
    tellScreens();
    if (!seat.started() || now_ < nextFrame_)
      return;
    nextFrame_ = now_ + frame_;
    shows.setNow(now_);
    if (!begun_)
      begin();
    handOn(toScreens_);
    if (!shows.latest())
      return;
    screen_.setTime(std::chrono::duration<double>(now_ - Time{}).count(), shows.showsNow());
    // (the player heard before the shows' frame, as ScreenPadd's are)
    const bool waits = (shows.showsPlaying() && !shows.dealt().on()) || shows.yourChoiceWaits();
    if (!waits && now_ >= nextInput_)
      play(player_.next(*shows.latest(), screen_, map_, shows.yourRollWaits()));
    shows.frame();
    choicesWaited += queuedBehindAChoice() ? 1 : 0;
  }

  SeatTable seat;
  GameShows shows;
  int choicesWaited = 0; // (frames a find waited for its choice, a home's pay behind it)

private:
  struct Later {
    Time at;
    std::function<void()> act;
  };
  void handOn(std::deque<Later> &messages) {
    while (!messages.empty() && messages.front().at <= now_) {
      const std::function<void()> act = std::move(messages.front().act);
      messages.pop_front();
      act();
    }
  }
  void begin() {
    begun_ = true;
    Handheld::PlayerNames names = Handheld::PlayerNames::ofTable(
        seat.start().players, seat.start().names, seat.people(), seat.you());
    screen_.setNames(names);
    shows.startGame(true, std::move(names), true);
    shows.boardDown();
  }
  // Each new state, its moves since the last (SeatTablePadd::tellScreens)
  void tellScreens() {
    const std::pair told{seat.applied(), seat.yourMove() || seat.yourRollWaits()};
    if (!seat.started() || told_ == told)
      return;
    told_ = told;
    Handheld::TableSnapshot snapshot = seat.snapshot();
    const std::size_t from = std::exchange(playedSent_, snapshot.played.size());
    snapshot.played.erase(snapshot.played.begin(),
                          snapshot.played.begin() + static_cast<std::ptrdiff_t>(from));
    toScreens_.push_back(
        {now_ + kMessage, [this, snapshot = std::move(snapshot)] { shows.arrive(snapshot); }});
  }
  // A touch or a button, as ScreenPadd answers it
  void play(const ScriptedInput &input) {
    using Key = BottomScreen::Key;
    if (input.kind == ScriptedInput::Kind::None)
      return;
    nextInput_ = now_ + 500ms;
    const bool tap = input.kind == ScriptedInput::Kind::Tap;
    if (!tap && input.key == Key::Back && shows.skippable())
      return shows.skip(true);
    if ((tap || input.key == Key::Confirm) && shows.closeTip())
      return;
    if (!tap && input.key == Key::Confirm && shows.yourRollWaits() && screen_.confirmRolls())
      return shows.askRoll();
    const bool board = screen_.mode() == BottomScreen::Mode::Board ||
                       screen_.mode() == BottomScreen::Mode::Placing;
    shows.use(tap ? screen_.tap(input.x, input.y, board ? map_.at(input.x, input.y) : std::nullopt)
                  : screen_.press(input.key));
    shows.endCloseUp();
  }
  bool queuedBehindAChoice() const {
    return shows.discovery().waitingForChoice(shows.showsNow()) && shows.homePay().current();
  }

  Clock::duration frame_;
  BottomScreen screen_;
  Handheld::BoardPicture map_;
  Handheld::ScriptedPlayer player_;
  Time now_{}, nextFrame_{}, nextInput_{};
  std::deque<Later> toTable_, toScreens_;
  bool begun_ = false;
  std::optional<std::pair<std::uint32_t, bool>> told_;
  std::size_t playedSent_ = 0;
};

// A host and two people's devices, a bot in the third seat
class Table {
public:
  explicit Table(std::uint64_t seed)
      : host(hostSettings(seed),
             [this](DeviceSeat to, const ToSeat &message) { down_.emplace_back(to, message); }) {
    // (one drawing slowly, as while it's recorded; the other a DS's half)
    constexpr std::array<Clock::duration, 2> kFrames{100ms, 33ms};
    for (DeviceSeat device = 1; device <= 2; ++device) {
      devices.push_back(std::make_unique<Device>(
          seed * 10 + device, kFrames[device - 1u],
          [this, device](const ToHost &message) { up_.emplace_back(device, message); }));
      devices.back()->seat.linked(true, now_);
    }
    deliver();
    EXPECT_TRUE(host.start(3, now_));
    deliver();
  }

  // Played till `round` is over, or no move comes for `longest`: whether
  // it got there
  bool playPast(int round, Clock::duration longest = 60s) {
    std::uint32_t moves = host.moves();
    for (Time last = now_; now_ - last < longest;) {
      if (host.over() || host.game()->state().round > round)
        return true;
      now_ += 5ms;
      for (const std::unique_ptr<Device> &device : devices) {
        device->tick(now_);
        deliver();
      }
      host.presence(0b110, 0, now_);
      host.advance(now_);
      deliver();
      if (std::exchange(moves, host.moves()) != host.moves())
        last = now_;
    }
    return false;
  }

  HostTable host;
  std::vector<std::unique_ptr<Device>> devices;

private:
  static HostSettings hostSettings(std::uint64_t seed) {
    HostSettings settings;
    settings.table.seed = seed;
    settings.table.botIterations = 4;
    return settings;
  }
  void deliver() {
    while (!up_.empty() || !down_.empty()) {
      if (!up_.empty()) {
        const auto [from, message] = std::move(up_.front());
        up_.pop_front();
        std::visit([this, from](const auto &m) { heard(from, m); }, message);
      } else {
        const auto [to, message] = std::move(down_.front());
        down_.pop_front();
        devices[to - 1u]->seat.receive(message, now_);
      }
    }
  }
  void heard(DeviceSeat from, const Hello &hello) { host.hello(from, hello, now_); }
  void heard(DeviceSeat from, const Intent &intent) { host.intent(from, intent, now_); }
  void heard(DeviceSeat from, const Shown &shown) { host.shown(from, shown, now_); }
  void heard(DeviceSeat from, const CatchUp &) { host.catchUp(from); }

  Time now_{1s};
  std::deque<std::pair<DeviceSeat, ToHost>> up_;
  std::deque<std::pair<DeviceSeat, ToSeat>> down_;
};

} // namespace

// The first rounds of many games: a move always comes
TEST(ScreensBetweenDevicesTest, NoShowStopsTheGame) {
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    Table table(seed);
    EXPECT_TRUE(table.playPast(6)) << "seed " << seed << " stopped at move " << table.host.moves();
  }
}

// A person rolled, traded and moved a ship under their turn's banner, before
// their home had paid: the ship's salvage took the stage with the pay queued
// behind it, and the game stopped there, its choice never made
TEST(ScreensBetweenDevicesTest, SalvageWithAHomesPayBehindItIsChosen) {
  constexpr std::uint64_t kSalvageFoundEarly = 27;
  Table table(kSalvageFoundEarly);
  EXPECT_TRUE(table.playPast(3)) << "stopped at move " << table.host.moves();
  // (it did come to that)
  EXPECT_TRUE(std::ranges::any_of(table.devices, [](const std::unique_ptr<Device> &device) {
    return device->choicesWaited > 0;
  }));
}
