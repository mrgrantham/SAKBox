// Joining again a game between devices that's going on, by the app's own
// screens: its join screen (MenuScreens, with ScreenFlow), its shows
// (GameShows) and the demo that taps as a person does (DemoRunPadd), over the
// bridge on localhost. An app closed in mid game and opened again is in the
// game once its address and code are typed, on the board as it is; so is one
// sent back to Play together, its host out of reach too long. (The app's
// ScreenPadd, which draws them, is built into no test: its part here is
// AppScreens.)
#include "ScriptedSeat.hpp"

#include <DemoRunPadd.hpp>
#include <MenuScreens.hpp>

#include <CosmicHex/Handheld/GameShows.hpp>
#include <CosmicHex/Handheld/TableMessages.hpp>
#include <CosmicHex/NetPlay/TablePadds.hpp>

#include <RunningSystems.hpp>
#include <ScratchPadd/Network/NetworkPadd.hpp>
#include <ScratchPadd/Storage/Files.hpp>
#include <ScratchPadd/Storage/Folders.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::NetPlay;
using namespace std::chrono_literals;
namespace Network = ScratchPadd::Network;
using Handheld::GameShows;
using Handheld::ScreenFlow;
using Handheld::TableNews;
using Handheld::TableSnapshot;
using Handheld::App::DemoRun;
using Handheld::App::DemoRunPadd;
using Handheld::App::MenuScreens;
using ScratchPadd::onPaddThread;
using ScratchPadd::Testing::eventually;
using ScratchPadd::Testing::freshPort;
using ScratchPadd::Testing::Running;
using Screen = ScreenFlow::Screen;

namespace {

std::uint16_t gPort = 0;
constexpr const char *kCode = "K7QM", *kAddress = "127.0.0.1";

// The people play while fewer moves than this are made (a whole game takes
// them well under a second)
std::atomic<std::uint32_t> gPlayUpTo = 0;
SeatTablePadd::Chooser person(std::uint64_t seed) {
  return [scripted = ScriptedSeat::chooser(seed)](const SeatTable &table) {
    return table.applied() < gPlayUpTo ? scripted(table) : std::nullopt;
  };
}

// The app's settings read from an empty folder of the test's, not from
// whoever's account runs it
class OwnFolder : public ::testing::Environment {
public:
  void SetUp() override {
    const char *made = std::getenv("TEST_TMPDIR"); // (Bazel's)
    const std::string folder = made ? made : ::testing::TempDir();
    for (const char *name : {"HOME", "XDG_DATA_HOME", "LOCALAPPDATA"})
#if defined(_WIN32)
      _putenv_s(name, folder.c_str());
#else
      setenv(name, folder.c_str(), 1);
#endif
  }
};
[[maybe_unused]] const auto *const kOwnFolder =
    ::testing::AddGlobalTestEnvironment(std::make_unique<OwnFolder>().release());

class TestBridge : public TableBridge {
public:
  explicit TestBridge(ScratchPadd::System *system) : TableBridge(system, gPort) {}
};

// The joiner's screens: the app's menus and shows, joined up as ScreenPadd
// has them, its board down at once and its animations off
class AppScreens : public ScratchPadd::Base {
public:
  struct Seen {
    Screen screen = Screen::Title;
    std::vector<Screen> screens; // (each it's been on)
    std::optional<TableSnapshot> first;
    std::size_t played = 0; // (moves told since)
  };

  explicit AppScreens(ScratchPadd::System *system)
      : Base(system), menus_(flow_, {.step = [this](ScreenFlow::Event event) { step(event); },
                                     .settingsChanged = {},
                                     .save = [](const char *, std::string_view) {},
                                     .table =
                                         [this](const Handheld::App::TableAsk &ask) {
                                           std::visit([this](const auto &m) { send(m); }, ask);
                                         }}) {
    menus_.offerTogether();
    shows_.setAnimations(Handheld::Animations::Off);
    shows_.setHooks({.hold = [this](bool on) { send(Handheld::SetHold{on}); }});
    receive<TableNews>([this](const TableNews &news) { menus_.tableNews(news); });
    receive<TableSnapshot>([this](const TableSnapshot &snapshot) {
      shows_.setNow(std::chrono::steady_clock::now());
      shows_.arrive(snapshot);
      const std::lock_guard lock(mutex_);
      seen_.first = seen_.first ? seen_.first : snapshot;
      seen_.played += snapshot.played.size();
    });
    receive<Handheld::ThisRun>([this](const Handheld::ThisRun &run) { menus_.thisRun(run); });
    receive<Handheld::TapScreen>(
        [this](const Handheld::TapScreen &tap) { menus_.tap(tap.x, tap.y, 0); });
  }
  std::string name() override { return "ScreenPadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::optional<std::chrono::duration<double>> repeatInterval() override { return 5ms; }
  void repeat() override {
    shows_.setNow(std::chrono::steady_clock::now());
    shows_.frame();
  }
  Seen seen() {
    const std::lock_guard lock(mutex_);
    return seen_;
  }

private:
  // (ScreenPadd::apply, and its startNetworkedGame)
  void step(ScreenFlow::Event event) {
    const ScreenFlow::Step step = flow_.on(event);
    if (step.stopGame) {
      send(Handheld::StopGame{});
      shows_.stopGame();
    }
    if (step.leaveTable)
      send(Handheld::LeaveTable{});
    if (step.startGame) {
      const TableNews &news = menus_.news();
      shows_.setNow(std::chrono::steady_clock::now());
      shows_.startGame(
          true, Handheld::PlayerNames::ofTable(news.players, news.names, news.people, news.you),
          true);
      shows_.boardDown();
    }
    const std::lock_guard lock(mutex_);
    seen_.screen = flow_.screen();
    seen_.screens.push_back(seen_.screen);
  }

  ScreenFlow flow_;
  MenuScreens menus_;
  GameShows shows_{256};
  std::mutex mutex_;
  Seen seen_;
};

// The host's screens: what they're told of the lobby, and what they ask
class HostScreens : public ScratchPadd::Base {
public:
  explicit HostScreens(ScratchPadd::System *system) : Base(system) {
    receive<TableNews>(
        [this](const TableNews &news) { inLobby_ = static_cast<int>(news.lobby.people.size()); });
  }
  std::string name() override { return "ScreenPadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  template <typename T> void ask(const T &message) {
    onPaddThread(*this, [&](HostScreens &p) { ScratchPadd::PaddTestAccess::send(p, message); });
  }
  int inLobby() const { return inLobby_; }

private:
  std::atomic<int> inLobby_ = 0;
};

using HostDevice =
    Running<Network::NetworkPadd, TestBridge, HostTablePadd, SeatTablePadd, HostScreens>;
using JoinerDevice = Running<TestBridge, SeatTablePadd, DemoRunPadd, AppScreens>;

// A host, a bot playing for anyone away
class Host {
public:
  Host() {
    onPaddThread(device_.padd<HostTablePadd>(), [](HostTablePadd &p) {
      HostSettings settings;
      settings.table.seed = 7;
      settings.table.botIterations = 4;
      settings.botTakesOverAfter = 300ms;
      p.openWith(settings);
    });
    onPaddThread(device_.padd<SeatTablePadd>(), [](SeatTablePadd &p) {
      p.configure({}, person(1));
      p.showEachMoveFor(0ms);
    });
    device_.padd<HostScreens>().ask(Handheld::OpenTable{.name = "Lee", .code = kCode});
  }
  HostScreens &screens() { return device_.padd<HostScreens>(); }
  template <typename Look> auto table(Look look) {
    return onPaddThread(device_.padd<HostTablePadd>(),
                        [&](HostTablePadd &p) { return look(p.table()); });
  }
  std::uint32_t moves() {
    return table([](const HostTable &t) { return t.moves(); });
  }
  Status status() {
    return table([](const HostTable &t) { return t.status(); });
  }

private:
  HostDevice device_;
};

// Ada's app, opened: joining by the address and the code, tapped as a person
// would; in the game, the scripted player
std::unique_ptr<JoinerDevice> adasApp() {
  DemoRunPadd::ask({.name = "Ada",
                    .demo = DemoRun::Demo::Join,
                    .code = kCode,
                    .address = kAddress,
                    .startAfter = 0.1});
  auto app = std::make_unique<JoinerDevice>();
  onPaddThread(app->padd<SeatTablePadd>(), [](SeatTablePadd &p) {
    p.configure({}, person(2));
    p.showEachMoveFor(0ms);
  });
  return app;
}

} // namespace

// The app closed in mid game, a bot playing for Ada meanwhile; opened again,
// she's in the game by the join screen (which stayed on "Looking for the
// table", the host counting her back and waiting for good), on the board as it
// is, nothing before shown again; and both play on
TEST(JoiningAgainTest, AnAppClosedInMidGameIsInItAgain) {
  gPort = freshPort();
  gPlayUpTo = 60;
  Host host;
  auto ada = adasApp();
  ASSERT_TRUE(eventually([&] { return host.screens().inLobby() == 2; }, 30s));
  host.screens().ask(Handheld::ChooseTable{.players = 3});
  host.screens().ask(Handheld::StartTable{});
  ASSERT_TRUE(eventually([&] { return ada->padd<AppScreens>().seen().screen == Screen::Game; }));
  ASSERT_TRUE(eventually([&] { return host.moves() >= gPlayUpTo; }, 30s));
  const int player =
      onPaddThread(ada->padd<SeatTablePadd>(), [](SeatTablePadd &p) { return p.table().you(); });
  const auto bit = static_cast<std::uint8_t>(1u << player);

  ada.reset();
  ASSERT_TRUE(eventually([&] { return host.status().botsFor == bit; }));
  gPlayUpTo = host.moves() + 30; // (and then as far as Lee's next move)
  ASSERT_TRUE(eventually([&] { return host.moves() >= gPlayUpTo; }, 30s));

  ada = adasApp();
  AppScreens &screens = ada->padd<AppScreens>();
  ASSERT_TRUE(eventually([&] { return screens.seen().screen == Screen::Join; }, 30s));
  ASSERT_TRUE(eventually([&] { return screens.seen().screen == Screen::Game; }, 30s))
      << "still looking for the table";
  ASSERT_TRUE(eventually([&] { return screens.seen().first.has_value(); }));
  ASSERT_TRUE(eventually([&] { return host.status() == Status{}; })) << "not counted back";
  const AppScreens::Seen seen = screens.seen();
  EXPECT_TRUE(seen.first->underWay);
  EXPECT_EQ(seen.first->viewer, player);
  EXPECT_EQ(seen.first->played.size(), 0u);
  EXPECT_EQ(seen.first->state.round,
            host.table([](const HostTable &t) { return t.game()->state().round; }));

  gPlayUpTo = host.moves() + 60;
  ASSERT_TRUE(eventually([&] { return host.moves() >= gPlayUpTo; }, 30s)) << "the game stopped";
  EXPECT_EQ(host.status(), Status{});
  onPaddThread(ada->padd<SeatTablePadd>(), [](SeatTablePadd &p) {
    EXPECT_EQ(p.table().mismatches(), 0);
    EXPECT_TRUE(p.table().secrets().empty());
  });
}

// The demo's address (--address) is the one joined, whatever the last one
// joined was: it was typed after that, kept on the card, and neither was found
TEST(JoiningAgainTest, TheDemoJoinsByItsOwnAddress) {
  const std::string kept = ScratchPadd::Storage::Folders::forApp().files + "host_address.txt";
  const std::string last = "10.0.0.9";
  std::string error;
  ASSERT_TRUE(ScratchPadd::Storage::saveFile(
      kept, std::vector<std::uint8_t>(last.begin(), last.end()), error))
      << error;
  gPort = freshPort();
  Host host;
  const auto ada = adasApp();
  EXPECT_TRUE(eventually([&] { return host.screens().inLobby() == 2; }, 30s));
  std::remove(kept.c_str());
}

// Out of the host's reach too long, the app open: its screens go back to Play
// together. Join a game has the address and the code still there, and the game
// that's going on takes them back in, as often as it happens
TEST(JoiningAgainTest, SentBackToPlayTogetherTheyJoinItAgain) {
  ScreenFlow flow;
  std::vector<Handheld::App::TableAsk> asked;
  std::vector<ScreenFlow::Step> steps;
  MenuScreens menus(flow,
                    {.step = [&](ScreenFlow::Event event) { steps.push_back(flow.on(event)); },
                     .settingsChanged = {},
                     .save = [](const char *, std::string_view) {},
                     .table = [&](const Handheld::App::TableAsk &ask) { asked.push_back(ask); }});
  menus.offerTogether();
  const auto tapMiddle = [&](const auto &area) {
    const int x = static_cast<int>(area.x + area.width / 2);
    const int y = static_cast<int>(area.y + area.height / 2);
    menus.tap(x, y, 0.0);
  };
  const auto tapMenu = [&](std::size_t buttons, std::size_t button) {
    const auto at = Handheld::ButtonMenu{std::vector<std::string>(buttons)}.buttons(
        Handheld::App::kTouchWidth, Handheld::App::kTouchHeight)[button];
    tapMiddle(at);
  };
  const auto tapJoin = [&](int id) {
    const Handheld::JoinScreen join(Handheld::App::kTouchWidth, Handheld::App::kTouchHeight);
    for (const auto &button : join.buttons())
      if (button.id == id)
        tapMiddle(button.area);
  };
  const auto type = [&](const std::string &text) {
    using Keyboard = ScratchPadd::OnScreenKeyboard;
    Keyboard keyboard({}, 40, Keyboard::Keys::WithDigits);
    keyboard.layOut(Handheld::App::kTouchWidth, Handheld::App::kTouchHeight);
    for (const int key : std::vector<int>(text.begin(), text.end()))
      for (const auto &button : keyboard.keys())
        if (button.id == key)
          tapMiddle(button.area);
    for (const auto &button : keyboard.keys())
      if (button.id == Keyboard::KeyDone)
        tapMiddle(button.area);
  };
  tapMenu(5, 1);
  tapMenu(3, 1);
  ASSERT_EQ(flow.screen(), Screen::Join);
  tapJoin(Handheld::JoinScreen::IdCode);
  type(kCode);
  tapJoin(Handheld::JoinScreen::IdAddress);
  type(kAddress);
  TableNews playing{.stage = TableNews::Stage::Playing, .players = 3, .you = 1};
  playing.names = {"Lee", "Ada", "Vega"};
  playing.people = {true, true, false};
  for (int again = 0; again < 3; ++again) {
    asked.clear();
    tapJoin(Handheld::JoinScreen::IdJoin);
    ASSERT_EQ(asked.size(), 1u) << again;
    const auto *join = std::get_if<Handheld::JoinTable>(&asked[0]);
    ASSERT_NE(join, nullptr);
    EXPECT_EQ(join->code, kCode);
    EXPECT_EQ(join->address, kAddress);
    menus.tableNews({.stage = TableNews::Stage::Joining});
    EXPECT_EQ(flow.screen(), Screen::Join);
    menus.tableNews(playing);
    ASSERT_EQ(flow.screen(), Screen::Game) << again;
    EXPECT_TRUE(flow.networked());
    EXPECT_TRUE(steps.back().startGame);
    // (the beacons no longer listened for)
    ASSERT_EQ(asked.size(), 2u);
    ASSERT_NE(std::get_if<Handheld::LookForTables>(&asked[1]), nullptr);
    EXPECT_FALSE(std::get<Handheld::LookForTables>(asked[1]).on);
    menus.tableNews({.stage = TableNews::Stage::Ended, .why = "the host left"});
    EXPECT_EQ(flow.screen(), Screen::Together);
    tapMenu(3, 1);
    ASSERT_EQ(flow.screen(), Screen::Join);
  }
}
