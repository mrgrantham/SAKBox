// Games between devices with the app's screens on each: the host's table and
// two seats' (HostTable, SeatTable) joined directly, no network, and on each
// seat the shows (GameShows), the touch panel and the scripted player, which
// waits for the shows as a person does, on a clock of the test's own. The
// table goes on after 3 s whatever the screens still show (paceCap), so
// shows queue as they never do in a game on one device: none may stop the
// game, nor hide a player's own dice from them. A device's link can go, and
// come back.
#include <CosmicHex/Handheld/BoardButtons.hpp>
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
#include <numeric>
#include <optional>
#include <random>
#include <string>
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

// How a table's people play
struct Options {
  std::uint64_t seed = 1;
  Handheld::Animations animations = Handheld::Animations::Full;
  Handheld::Bots bots = Handheld::Bots::Normal;
  bool impatient = false; // (B at every other input, while something can be skipped)
  std::optional<std::chrono::milliseconds> botTakesOverAfter;
  int seats = 3; // (those with nobody on a device are bots')
  DeviceSeat devices = 2;
};

// How a person can be away from their device: all of it asleep (its host's
// messages wait for it), its screens stuck (a window being dragged, say: its
// table still follows the game), left behind a view of the cards or the pause
// menu, its link lost, or its app closed and opened again
enum class Away : std::uint8_t { Asleep, ScreensStuck, View, Menu, LinkLost, AppClosed };

// One device: its seat's table, and its screens as the app runs them
// (SeatTablePadd's and ScreenPadd's parts, without the padds)
class Device {
public:
  Device(std::uint64_t seed, const Options &options, Clock::duration frame, SeatTable::Send send)
      : seat({.name = "Person",
              .showFor = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::duration<double>(Handheld::kSecondsAMove)),
              .screens = true},
             std::move(send)),
        shows(static_cast<float>(kWidth), Time{}), frame_(frame), screen_(kWidth, kHeight),
        map_(kWidth, kHeight, ScratchPadd::TextureRecipe::Smoothing::Coarse), player_(seed),
        impatient_(options.impatient) {
    screen_.setMap(&map_);
    shows.setBottomScreen(&screen_);
    shows.setInGame(true);
    shows.setCloseUps(Handheld::CloseUps::Everyone);
    shows.setAnimations(options.animations);
    shows.setBots(options.bots);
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
                          toTable_.push_back({now_ + kMessage, [this, move] {
                                                ++(seat.play(move) ? movesMade : movesNotTaken);
                                              }});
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
    if (!seat.started() || now_ < nextFrame_ || away_ == Away::ScreensStuck)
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
    if (away_)
      lookElsewhere(*away_);
    else if (impatient_ && now_ >= nextInput_ && shows.skippable() &&
             !std::exchange(skipped_, true))
      play({.kind = ScriptedInput::Kind::Press, .key = BottomScreen::Key::Back});
    else if (!waits && now_ >= nextInput_) {
      play(player_.next(*shows.latest(), screen_, map_, shows.yourRollWaits()));
      skipped_ = false;
    }
    shows.frame();
    noteNumberShown();
  }
  // Its person away from it, its app still open (the rest of it Table's), and
  // back
  void leave(Away how) { away_ = how; }
  void comeBack() {
    if (away_ == Away::Menu) {
      shows.holdFor(GameShows::Hold::Menu, false);
      shows.setInGame(true);
    }
    screen_.lookAway();
    away_.reset();
  }
  bool asleep() const { return away_ == Away::Asleep; }
  // Its person's roll waits, asked for already or not, with their turn's
  // banner or their home's pay still to finish
  bool rollWaitsForShows() const {
    return shows.yourRollWaits() &&
           (shows.banner().moving(shows.gameNow()) || shows.homePay().current() != nullptr);
  }

  SeatTable seat;
  GameShows shows;
  // People's rolls as they came, its own and the other's; and the rolls whose
  // number it never showed (another's shown first), anyone's
  int peoplesRolls = 0, rollsUnseen = 0;
  // Rolls come and not shown yet
  std::size_t rollsToSee() const { return rollsToSee_.size(); }
  // Its person's moves, and those its table wouldn't take
  int movesMade = 0, movesNotTaken = 0;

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
  // The view or the menu its person's left it behind, opened once it can be
  void lookElsewhere(Away how) {
    if (how == Away::Menu) {
      shows.setInGame(false);
      shows.holdFor(GameShows::Hold::Menu, true);
    } else if (how == Away::View && screen_.info() == BottomScreen::Info::None) {
      if (const auto at = screen_.buttonAt(Handheld::BoardButtons::Button::ShowResources))
        screen_.tap((*at)[0], (*at)[1], std::nullopt);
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
    while (seat.screensBehind())
      toScreens_.push_back({now_ + kMessage, [this, snapshot = seat.takeSnapshot()] {
                              noteRolls(snapshot);
                              shows.arrive(snapshot);
                            }});
  }
  void noteRolls(const Handheld::TableSnapshot &snapshot) {
    for (const Handheld::TableGame::Played &move : snapshot.played) {
      if (move.action.kind != Action::Kind::Roll)
        continue;
      rollsToSee_.emplace_back(move.action.a, move.action.b);
      peoplesRolls += seat.isPerson(move.player) ? 1 : 0;
    }
  }
  // A roll's number come up on its badge: the next that came, or those before
  // it were never seen
  void noteNumberShown() {
    using Stage = Handheld::RollDice::Stage;
    const bool shown = shows.roll().stage() == Stage::Showing;
    if (!std::exchange(numberShown_, shown) && shown) {
      while (!rollsToSee_.empty() && rollsToSee_.front() != shows.roll().rolled()) {
        rollsToSee_.pop_front();
        ++rollsUnseen;
      }
      if (!rollsToSee_.empty())
        rollsToSee_.pop_front();
    }
  }
  // A touch or a button, as ScreenPadd answers it
  void play(const ScriptedInput &input) {
    using Key = BottomScreen::Key;
    if (input.kind == ScriptedInput::Kind::None)
      return;
    nextInput_ = now_ + 500ms;
    const bool tap = input.kind == ScriptedInput::Kind::Tap;
    // (any press at all, while a roll's number shows: on, and nothing else)
    if (shows.goOnFromRoll())
      return shows.answerTouch();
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

  Clock::duration frame_;
  BottomScreen screen_;
  Handheld::BoardPicture map_;
  Handheld::ScriptedPlayer player_;
  Time now_{}, nextFrame_{}, nextInput_{};
  std::deque<Later> toTable_, toScreens_;
  bool begun_ = false, impatient_ = false, skipped_ = false;
  std::optional<Away> away_;
  std::deque<std::pair<int, int>> rollsToSee_; // (their faces, as they came)
  bool numberShown_ = false;
};

// A host and its people's devices (two), bots in the seats left (one)
class Table {
public:
  explicit Table(const Options &options)
      : host(hostSettings(options),
             [this](DeviceSeat to, const ToSeat &message) {
               if (linked(to))
                 down_.emplace_back(to, message);
             }),
        options_(options) {
    for (DeviceSeat device = 1; device <= options_.devices; ++device) {
      devices.push_back(opened(device));
      devices.back()->seat.linked(true, now_);
    }
    deliver();
    EXPECT_TRUE(host.start(options_.seats, now_));
    deliver();
  }
  // A device's app closed, and opened again `later`, joining the game
  void reopen(DeviceSeat device, Clock::duration later) {
    link(device, false);
    playFor(later);
    devices[device - 1u] = opened(device);
    link(device, true);
  }

  // Played till `done`, or no move comes for `longest`: whether it got there
  bool playUntil(const std::function<bool()> &done, Clock::duration longest = 60s) {
    std::uint32_t moves = host.moves();
    for (Time last = now_; now_ - last < longest; tick()) {
      if (done())
        return true;
      if (std::exchange(moves, host.moves()) != host.moves())
        last = now_;
    }
    return false;
  }
  // A device left as `how` for `time`, and come back to
  void leave(DeviceSeat device, Away how, Clock::duration time) {
    if (how == Away::AppClosed)
      return reopen(device, time);
    if (how == Away::LinkLost)
      link(device, false);
    devices[device - 1u]->leave(how);
    playFor(time);
    devices[device - 1u]->comeBack();
    if (how == Away::LinkLost)
      link(device, true);
    deliver();
  }
  bool playPast(int round) {
    return playUntil([&] { return host.over() || host.game()->state().round > round; });
  }
  Time now() const { return now_; }
  void playFor(Clock::duration time) {
    for (const Time end = now_ + time; now_ < end;)
      tick();
  }
  // A device's link cut (what's on its way lost with it), or back
  void link(DeviceSeat device, bool on) {
    links_[device - 1u] = on;
    std::erase_if(up_, [&](const auto &message) { return message.first == device; });
    std::erase_if(down_, [&](const auto &message) { return message.first == device; });
    devices[device - 1u]->seat.linked(on, now_);
    deliver();
  }

  HostTable host;
  std::vector<std::unique_ptr<Device>> devices;

private:
  static HostSettings hostSettings(const Options &options) {
    HostSettings settings;
    settings.table.seed = options.seed;
    settings.table.botIterations = 4;
    settings.botTakesOverAfter = options.botTakesOverAfter;
    return settings;
  }
  std::unique_ptr<Device> opened(DeviceSeat device) {
    // (one drawing slowly, as while it's recorded; the other a DS's half)
    constexpr std::array<Clock::duration, 2> kFrames{100ms, 33ms};
    return std::make_unique<Device>(options_.seed * 10 + device, options_, kFrames[device - 1u],
                                    [this, device](const ToHost &message) {
                                      if (linked(device))
                                        up_.emplace_back(device, message);
                                    });
  }
  bool linked(DeviceSeat device) const { return links_[device - 1u]; }
  void tick() {
    now_ += 5ms;
    std::uint32_t seated = 0, quiet = 0;
    for (DeviceSeat device = 1; device <= options_.devices; ++device) {
      seated |= linked(device) ? 1u << device : 0u;
      if (devices[device - 1u]->asleep()) {
        quiet |= 1u << device;
        continue;
      }
      devices[device - 1u]->tick(now_);
      deliver();
    }
    host.presence(seated, quiet, now_);
    host.advance(now_);
    deliver();
  }
  void deliver() {
    // (a device awake again: what came while it slept, first)
    for (DeviceSeat device = 1; device <= options_.devices; ++device)
      if (!devices[device - 1u]->asleep()) {
        std::vector<ToSeat> &kept = unread_[device - 1u];
        for (const ToSeat &message : std::exchange(kept, {}))
          devices[device - 1u]->seat.receive(message, now_);
      }
    while (!up_.empty() || !down_.empty()) {
      if (!up_.empty()) {
        const auto [from, message] = std::move(up_.front());
        up_.pop_front();
        std::visit([this, from](const auto &m) { heard(from, m); }, message);
      } else {
        const auto [to, message] = std::move(down_.front());
        down_.pop_front();
        if (devices[to - 1u]->asleep())
          unread_[to - 1u].push_back(message);
        else
          devices[to - 1u]->seat.receive(message, now_);
      }
    }
  }
  void heard(DeviceSeat from, const Hello &hello) { host.hello(from, hello, now_); }
  void heard(DeviceSeat from, const Intent &intent) { host.intent(from, intent, now_); }
  void heard(DeviceSeat from, const Shown &shown) { host.shown(from, shown, now_); }
  void heard(DeviceSeat from, const CatchUp &) { host.catchUp(from); }

  Options options_;
  Time now_{1s};
  std::array<bool, 2> links_{true, true};
  std::deque<std::pair<DeviceSeat, ToHost>> up_;
  std::deque<std::pair<DeviceSeat, ToSeat>> down_;
  std::array<std::vector<ToSeat>, 2> unread_; // (those asleep haven't)
};

} // namespace

// The first rounds of many games, the shows at every pace and by people who
// skip them, with up to three bots: a move always comes, and every screen shows
// the number of every roll, a person's and a bot's, in the order they came (a
// bot's rolled while the last bot's turn was still to show was lost, one in a
// hundred with three bots: the host goes on after 3 s)
TEST(ScreensBetweenDevicesTest, AMoveAlwaysComesAndEveryRollIsSeen) {
  const std::vector<Options> tables{{.seed = 1},
                                    {.seed = 2},
                                    {.seed = 3},
                                    {.seed = 4},
                                    {.seed = 5},
                                    {.seed = 6},
                                    {.seed = 7, .animations = Handheld::Animations::Quick},
                                    {.seed = 8, .animations = Handheld::Animations::Quick},
                                    {.seed = 9, .animations = Handheld::Animations::Off},
                                    {.seed = 10, .animations = Handheld::Animations::Off},
                                    {.seed = 11, .impatient = true},
                                    {.seed = 12, .impatient = true},
                                    {.seed = 13, .seats = 4},
                                    {.seed = 14, .seats = 4, .devices = 1},
                                    {.seed = 15, .seats = 4, .devices = 1},
                                    {.seed = 16, .impatient = true, .seats = 4, .devices = 1},
                                    {.seed = 17,
                                     .animations = Handheld::Animations::Quick,
                                     .bots = Handheld::Bots::Quick,
                                     .seats = 4,
                                     .devices = 1}};
  for (const Options &options : tables) {
    Table table(options);
    EXPECT_TRUE(table.playPast(options.devices == 1 ? 14 : 6))
        << "seed " << options.seed << " stopped at move " << table.host.moves();
    for (const std::unique_ptr<Device> &device : table.devices) {
      EXPECT_GE(device->peoplesRolls, 12) << "seed " << options.seed;
      EXPECT_EQ(device->rollsUnseen, 0) << "seed " << options.seed;
      EXPECT_LE(device->rollsToSee(), 2u) << "seed " << options.seed; // (nor left behind)
    }
  }
}

// A game that once stopped: a person rolled, traded and moved a ship under
// their turn's banner, before their home had paid, and the ship's salvage
// took the stage with the pay queued behind it, its choice never made. (The
// turn doesn't run ahead of its pay now; GameShows_test has the pay behind a
// salvage on its own)
TEST(ScreensBetweenDevicesTest, AGameThatStoppedAtASalvageGoesOn) {
  Table table({.seed = 27});
  EXPECT_TRUE(table.playPast(3)) << "stopped at move " << table.host.moves();
}

// A device whose link goes while its person's Roll waits for their turn's
// shows, and comes back: they roll once the shows are done (told the whole
// game again, its every home's pay came first)
TEST(ScreensBetweenDevicesTest, ADeviceGoneWhileItsRollWaitsStillRolls) {
  for (DeviceSeat gone = 1; gone <= 2; ++gone) {
    Table table({.seed = 3});
    Device &device = *table.devices[gone - 1u];
    ASSERT_TRUE(table.playUntil(
        [&] { return table.host.game()->state().round >= 5 && device.rollWaitsForShows(); }));
    const std::uint32_t moves = table.host.moves();
    table.link(gone, false);
    table.playFor(8s);
    EXPECT_EQ(table.host.moves(), moves);
    table.link(gone, true);
    EXPECT_TRUE(table.playUntil([&] { return table.host.moves() > moves; }, 12s)) << int{gone};
    EXPECT_TRUE(table.playPast(7)) << "stopped at move " << table.host.moves();
    EXPECT_EQ(device.rollsUnseen, 0);
  }
}

// The other device's link going meanwhile pauses the game, and the shows
// finish while it's paused: the roll is asked for once it's back
TEST(ScreensBetweenDevicesTest, ARollWaitsOutAPause) {
  for (DeviceSeat rolling = 1; rolling <= 2; ++rolling) {
    const auto other = static_cast<DeviceSeat>(3 - rolling);
    Table table({.seed = 4});
    Device &device = *table.devices[rolling - 1u];
    ASSERT_TRUE(table.playUntil(
        [&] { return table.host.game()->state().round >= 3 && device.rollWaitsForShows(); }));
    const std::uint32_t moves = table.host.moves();
    table.link(other, false);
    table.playFor(20s);
    EXPECT_EQ(table.host.moves(), moves);
    table.link(other, true);
    EXPECT_TRUE(table.playUntil([&] { return table.host.moves() > moves; }, 5s)) << int{rolling};
    EXPECT_TRUE(table.playPast(5)) << "stopped at move " << table.host.moves();
  }
}

// A device in and out of reach all through a game: the other's screens say
// whom the game waits for each time, once what's to show has shown, and stop as
// they're back; and nothing its person chose is lost, a move made while the
// game waited or on its way as it paused, and never asked for again
TEST(ScreensBetweenDevicesTest, NothingChosenIsLostToAPause) {
  int said = 0;
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    Table table({.seed = seed});
    Device &here = *table.devices[0];
    for (int pause = 0; pause < 12; ++pause) {
      const auto step = static_cast<int>((seed * 7 + static_cast<std::uint64_t>(pause) * 5) % 11);
      table.playFor(std::chrono::milliseconds(1500 + 700 * step));
      table.link(2, false);
      const Time until = table.now() + std::chrono::milliseconds(300 + 1100 * step);
      bool told = false;
      table.playUntil([&] {
        told = told || here.shows.saysWhomItWaitsFor();
        return table.now() >= until;
      });
      said += told ? 1 : 0;
      table.link(2, true);
      table.playUntil([&] { return !table.host.paused(); }, 5s);
      table.playFor(300ms);
      EXPECT_FALSE(here.shows.saysWhomItWaitsFor()) << "seed " << seed << ", pause " << pause;
    }
    EXPECT_TRUE(here.seat.refusals().empty()) << "seed " << seed;
    EXPECT_EQ(here.movesNotTaken, 0) << "seed " << seed;
    EXPECT_TRUE(table.playPast(table.host.game()->state().round + 2))
        << "seed " << seed << " stopped at move " << table.host.moves();
    EXPECT_EQ(here.rollsUnseen, 0) << "seed " << seed;
  }
  EXPECT_GT(said, 48); // (half of them at least: the rest shorter than the shows)
}

// An app closed in mid game, wherever it had got, and opened again: its
// screens go on from the board as it is, with no show of what came before
// (who goes first, every home's pay since the start), its person plays on and
// so does everyone, whether a bot played for them meanwhile or the game waited
TEST(ScreensBetweenDevicesTest, AnAppOpenedAgainGoesOnFromTheBoardAsItIs) {
  int waited = 0;
  for (std::uint64_t seed = 1; seed <= 12; ++seed) {
    const auto gone = static_cast<DeviceSeat>(1 + seed % 2);
    const bool bot = seed % 3 != 0;
    Table table(
        {.seed = seed,
         .botTakesOverAfter = bot ? std::optional<std::chrono::milliseconds>(2s) : std::nullopt});
    // (from the placing on, at some move or other)
    const auto till = static_cast<std::uint32_t>(6 + 17 * (seed - 1));
    ASSERT_TRUE(table.playUntil([&] { return table.host.moves() >= till; }));
    table.reopen(gone, bot ? 20s : 5s);
    waited += table.host.paused() ? 1 : 0;
    const std::uint32_t before = table.host.moves();
    Device &device = *table.devices[gone - 1u];
    int startShows = 0, oldPays = 0;
    ASSERT_TRUE(table.playUntil(
        [&] {
          startShows += device.shows.firstRoll().on() ? 1 : 0;
          oldPays += device.shows.homePay().current() && table.host.moves() == before ? 1 : 0;
          return table.host.status() == Status{};
        },
        8s))
        << "seed " << seed << ": not back in the game";
    EXPECT_EQ(startShows, 0) << "seed " << seed;
    EXPECT_EQ(oldPays, 0) << "seed " << seed;
    EXPECT_TRUE(table.playPast(table.host.game()->state().round + 2))
        << "seed " << seed << " stopped at move " << table.host.moves();
    EXPECT_GE(device.peoplesRolls, 3) << "seed " << seed;
    EXPECT_EQ(device.rollsUnseen, 0) << "seed " << seed;
    EXPECT_EQ(device.seat.mismatches(), 0) << "seed " << seed;
    EXPECT_TRUE(device.seat.secrets().empty()) << "seed " << seed;
  }
  EXPECT_GT(waited, 0);
}

// A bot stands in for a person gone while their Roll waited, for a few
// turns: back, they catch up and play on
TEST(ScreensBetweenDevicesTest, ABotStandsInWhileARollWaits) {
  for (DeviceSeat gone = 1; gone <= 2; ++gone) {
    Table table({.seed = 5, .botTakesOverAfter = 2s});
    Device &device = *table.devices[gone - 1u];
    ASSERT_TRUE(table.playUntil(
        [&] { return table.host.game()->state().round >= 3 && device.rollWaitsForShows(); }));
    const std::uint32_t moves = table.host.moves();
    table.link(gone, false);
    table.playFor(60s);
    EXPECT_GT(table.host.moves(), moves + 5);
    table.link(gone, true);
    EXPECT_TRUE(table.playPast(table.host.game()->state().round + 2))
        << "stopped at move " << table.host.moves();
  }
}

namespace {
// A game with its people away from their devices at any moment, however a
// device can be, for a moment or for minutes, a bot standing in: each time,
// everyone then gets to their turn and moves
void playWithPeopleAway(std::uint64_t seed) {
  std::mt19937_64 random(seed);
  const auto below = [&](std::uint64_t n) { return random() % n; };
  Options options{.seed = seed, .botTakesOverAfter = 2s};
  options.animations = std::array{Handheld::Animations::Full, Handheld::Animations::Full,
                                  Handheld::Animations::Quick, Handheld::Animations::Off}[below(4)];
  options.impatient = below(4) == 0;
  options.seats = 3 + static_cast<int>(below(2));
  options.bots = seed % 4 == 1 ? Handheld::Bots::Quick : Handheld::Bots::Normal;
  Table table(options);
  for (int time = 0; time < 8 && !table.host.over(); ++time) {
    table.playFor(std::chrono::milliseconds(200 + below(20000)));
    const auto device = static_cast<DeviceSeat>(1 + below(2));
    const auto how = static_cast<Away>(below(6));
    const std::chrono::milliseconds away{below(2) == 0 ? 200 + below(5000) : 5000 + below(90000)};
    const std::uint32_t from = table.host.moves();
    table.leave(device, how, away);
    for (const std::unique_ptr<Device> &any : table.devices) {
      const int before = any->movesMade;
      ASSERT_TRUE(
          table.playUntil([&] { return table.host.over() || any->movesMade > before; }, 120s))
          << "time " << time << ": away as " << static_cast<int>(how) << " for " << away.count()
          << " ms from move " << from << ", stopped at " << table.host.moves();
    }
  }
}
} // namespace

// However a device's person leaves it (asleep, its screens stuck, behind a view
// or the pause menu, its link lost, its app closed and opened again), the game
// never stops for good: nothing its screens wait for is behind what they wait
// to take (GameShows::takeKept)
TEST(ScreensBetweenDevicesTest, EveryoneGetsToTheirTurnHoweverTheyWereAway) {
  std::vector<std::uint64_t> seeds(24);
  std::iota(seeds.begin(), seeds.end(), 1u);
  // (and some that once stopped)
  seeds.insert(seeds.end(), {136, 354, 466, 538, 692, 794});
  for (const std::uint64_t seed : seeds) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    playWithPeopleAway(seed);
  }
}

namespace {
// How far a game has got: its turns so far, and whether this one's been rolled
int turnsInto(const State &state) {
  return state.round * state.players + (state.turn - state.first + state.players) % state.players;
}
bool hasGotTo(const State &state, const State &there) {
  const int turns = turnsInto(state), wanted = turnsInto(there);
  return turns > wanted ||
         (turns == wanted && (state.phase != Phase::RollDraw || there.phase == Phase::RollDraw));
}
} // namespace

// A person back after minutes away, their device asleep or its link lost and a
// bot standing in: where the game was as they came back is on their screens in
// about 10 s, however long they were away, the last roll before it seen (it took
// half a minute for each minute away, every roll and show of them played); and
// from there they see the game as the host has it
TEST(ScreensBetweenDevicesTest, ADeviceFarBehindIsSoonWhereTheGameIs) {
  int returns = 0;
  for (const Away how : {Away::Asleep, Away::LinkLost}) {
    for (const std::chrono::seconds away : {180s, 400s, 600s}) {
      for (std::uint64_t seed = 1; seed <= 6; ++seed) {
        SCOPED_TRACE("seed " + std::to_string(seed) + ", away as " +
                     std::to_string(static_cast<int>(how)) + " for " +
                     std::to_string(away.count()) + " s");
        Table table(
            {.seed = seed, .botTakesOverAfter = 5s, .seats = 3 + static_cast<int>(seed % 2)});
        Device &device = *table.devices[0];
        ASSERT_TRUE(table.playPast(1)); // (the start's placing over)
        const int left = turnsInto(device.shows.latest()->state);
        table.leave(1, how, away);
        if (table.host.over())
          continue;
        const State there = table.host.game()->state();
        ASSERT_GT(turnsInto(there) - left, GameShows::kRollsFarBehind);
        ++returns;
        const Time back = table.now();
        std::optional<Clock::duration> took;
        int numbers = 0;
        bool showing = false;
        while (!took && table.now() - back < 60s) {
          table.playFor(5ms);
          const bool number = device.shows.roll().stage() == Handheld::RollDice::Stage::Showing;
          numbers += number && !std::exchange(showing, number) ? 1 : 0;
          showing = number;
          if (hasGotTo(device.shows.latest()->state, there))
            took = table.now() - back;
        }
        ASSERT_TRUE(took.has_value());
        EXPECT_LT(*took, 13s);
        EXPECT_EQ(numbers, 1);
        const auto level = [&] {
          return device.shows.latest()->state == device.seat.view() && !device.shows.showsPlaying();
        };
        EXPECT_TRUE(table.playUntil([&] { return table.host.over() || level(); }));
      }
    }
  }
  EXPECT_GE(returns, 24);
}
