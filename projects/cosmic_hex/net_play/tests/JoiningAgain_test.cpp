// Joining again a game between devices that's going on, by the app's own
// screens: its join screen (MenuScreens, with ScreenFlow), its shows
// (GameShows) and the demo that taps as a person does (DemoRunPadd), over the
// bridge on localhost. An app closed in mid game and opened again is in the
// game once its address and code are typed, on the board as it is; so is one
// sent back to Play together, its host out of reach too long. Someone else
// with the code stays at the join screen; and a device whose person joins from
// another goes back to Play together. (The app's ScreenPadd, which draws them,
// is built into no test: its part here is AppScreens.)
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
#include <functional>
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

// Where the app keeps a file of its own
std::string kept(const char *file) { return ScratchPadd::Storage::Folders::forApp().files + file; }
constexpr const char *kAddressFile = "host_address.txt", *kTokenFile = "table_token.txt";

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
    std::string why;        // (the last the table ended for it, or refused it)
  };

  explicit AppScreens(ScratchPadd::System *system)
      : Base(system), menus_(flow_, {.step = [this](ScreenFlow::Event event) { step(event); },
                                     .settingsChanged = {},
                                     .save = &AppScreens::keep,
                                     .table =
                                         [this](const Handheld::App::TableAsk &ask) {
                                           std::visit([this](const auto &m) { send(m); }, ask);
                                         }}) {
    menus_.offerTogether();
    shows_.setAnimations(Handheld::Animations::Off);
    shows_.setHooks({.hold = [this](bool on) { send(Handheld::SetHold{on}); }});
    receive<TableNews>([this](const TableNews &news) {
      menus_.tableNews(news);
      const std::lock_guard lock(mutex_);
      seen_.why = news.why.empty() ? seen_.why : news.why;
    });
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
  // (on its thread)
  void tap(int x, int y) { menus_.tap(x, y, 0); }

private:
  // (what the app keeps, in the test's folder)
  static void keep(const char *file, std::string_view bytes) {
    std::string error;
    EXPECT_TRUE(ScratchPadd::Storage::saveFile(
        kept(file), std::vector<std::uint8_t>(bytes.begin(), bytes.end()), error))
        << error;
  }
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

// Ada's app, opened (or another's): joining by the address and the code,
// tapped as a person would; in the game, the scripted player. Every app here
// is on the one device: what one keeps, the next finds
std::unique_ptr<JoinerDevice> adasApp(const std::string &name = "Ada") {
  DemoRunPadd::ask({.name = name,
                    .demo = DemoRun::Demo::Join,
                    .code = kCode,
                    .address = kAddress,
                    .startAfter = 0.1});
  auto app = std::make_unique<JoinerDevice>();
  onPaddThread(app->padd<SeatTablePadd>(), [](SeatTablePadd &p) {
    p.configure({}, person(2));
    p.showEachMoveFor(0ms);
    p.giveUpHostAfter(400ms);
  });
  return app;
}

// The touch panel tapped as a person would, each tap in the middle of what's
// there
class Taps {
public:
  explicit Taps(std::function<void(int x, int y)> tap) : tap_(std::move(tap)) {}
  // The `button`th of a menu of `buttons`
  void menu(std::size_t buttons, std::size_t button) const {
    middle(Handheld::ButtonMenu{std::vector<std::string>(buttons)}.buttons(
        Handheld::App::kTouchWidth, Handheld::App::kTouchHeight)[button]);
  }
  // The join screen's (JoinScreen::Id)
  void join(int id) const {
    const Handheld::JoinScreen join(Handheld::App::kTouchWidth, Handheld::App::kTouchHeight);
    for (const auto &button : join.buttons())
      if (button.id == id)
        middle(button.area);
  }
  // On its keyboard, then Done
  void type(const std::string &text) const {
    using Keyboard = ScratchPadd::OnScreenKeyboard;
    Keyboard keyboard({}, 40, Keyboard::Keys::WithDigits);
    keyboard.layOut(Handheld::App::kTouchWidth, Handheld::App::kTouchHeight);
    for (const int key : std::vector<int>(text.begin(), text.end()))
      for (const auto &button : keyboard.keys())
        if (button.id == key)
          middle(button.area);
    for (const auto &button : keyboard.keys())
      if (button.id == Keyboard::KeyDone)
        middle(button.area);
  }

private:
  template <typename Area> void middle(const Area &area) const {
    tap_(static_cast<int>(area.x + area.width / 2), static_cast<int>(area.y + area.height / 2));
  }
  std::function<void(int x, int y)> tap_;
};

// A game of three on: Lee hosting, Ada in it, a bot, some moves made
class GameWithAda {
public:
  GameWithAda() {
    std::remove(kept(kTokenFile).c_str());
    gPort = freshPort();
    gPlayUpTo = 60;
    host = std::make_unique<Host>();
    ada = adasApp();
    EXPECT_TRUE(eventually([&] { return host->screens().inLobby() == 2; }, 30s));
    host->screens().ask(Handheld::ChooseTable{.players = 3});
    host->screens().ask(Handheld::StartTable{});
    EXPECT_TRUE(eventually([&] { return on(*ada).screen == Screen::Game; }));
    EXPECT_TRUE(eventually([&] { return host->moves() >= gPlayUpTo; }, 30s));
    player = playerOn(*ada);
  }
  static AppScreens::Seen on(JoinerDevice &app) { return app.padd<AppScreens>().seen(); }
  static int playerOn(JoinerDevice &app) {
    return onPaddThread(app.padd<SeatTablePadd>(),
                        [](SeatTablePadd &p) { return p.table().you(); });
  }
  std::uint8_t bit() const { return static_cast<std::uint8_t>(1u << player); }
  // Both people playing on, this many more moves
  bool goesOn(std::uint32_t moves) {
    gPlayUpTo = host->moves() + moves;
    return eventually([&] { return host->moves() >= gPlayUpTo; }, 30s);
  }
  // Someone at the table, on their board
  static bool inTheGame(JoinerDevice &app) {
    return eventually([&] { return on(app).screen == Screen::Game && on(app).first; }, 30s);
  }

  std::unique_ptr<Host> host;
  std::unique_ptr<JoinerDevice> ada;
  int player = -1;
};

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

// ...and by any name: the app kept the token the host gave it, so the seat is
// Ada's though she's changed her name since
TEST(JoiningAgainTest, AnAppOpenedAgainIsInItByAnyName) {
  GameWithAda game;
  game.ada.reset();
  ASSERT_TRUE(eventually([&] { return game.host->status().botsFor == game.bit(); }));
  game.ada = adasApp("Zed");
  ASSERT_TRUE(GameWithAda::inTheGame(*game.ada)) << GameWithAda::on(*game.ada).why;
  EXPECT_EQ(GameWithAda::playerOn(*game.ada), game.player);
  EXPECT_TRUE(eventually([&] { return game.host->status() == Status{}; }));
  EXPECT_TRUE(game.goesOn(30));
}

// Someone else joining while Ada's away: they stay at the join screen, told
// whose name would be let in, and Ada's let in though they're there still
TEST(JoiningAgainTest, AStrangerStaysAtTheJoinScreen) {
  GameWithAda game;
  game.ada.reset();
  ASSERT_TRUE(eventually([&] { return game.host->status().botsFor == game.bit(); }));
  std::remove(kept(kTokenFile).c_str()); // (another device: it has kept nothing)
  const auto zoe = adasApp("Zoe");
  ASSERT_TRUE(eventually([&] { return !GameWithAda::on(*zoe).why.empty(); }, 30s));
  EXPECT_EQ(GameWithAda::on(*zoe).why, "the game has started. If you're Ada, join with that name");
  EXPECT_EQ(GameWithAda::on(*zoe).screen, Screen::Join);
  EXPECT_EQ(game.host->status().botsFor, game.bit());
  game.ada = adasApp();
  ASSERT_TRUE(GameWithAda::inTheGame(*game.ada)) << GameWithAda::on(*game.ada).why;
  EXPECT_EQ(GameWithAda::playerOn(*game.ada), game.player);
  EXPECT_TRUE(eventually([&] { return game.host->status() == Status{}; }));
  EXPECT_TRUE(game.goesOn(30));
  EXPECT_EQ(GameWithAda::on(*zoe).screen, Screen::Join);
  EXPECT_FALSE(GameWithAda::on(*zoe).first.has_value());
}

// Ada joining from another device while her first is in the game still: the
// first goes back to Play together and says why, and the other plays on
TEST(JoiningAgainTest, TheDeviceTheyLeftGoesBackToPlayTogether) {
  GameWithAda game;
  const auto second = adasApp();
  ASSERT_TRUE(GameWithAda::inTheGame(*second)) << GameWithAda::on(*second).why;
  EXPECT_EQ(GameWithAda::playerOn(*second), game.player);
  ASSERT_TRUE(eventually([&] { return GameWithAda::on(*game.ada).screen == Screen::Together; }))
      << "left on its board";
  EXPECT_EQ(GameWithAda::on(*game.ada).why, "you joined from another device");
  EXPECT_TRUE(eventually([&] { return game.host->status() == Status{}; }));
  EXPECT_TRUE(game.goesOn(30));
  EXPECT_EQ(GameWithAda::on(*second).screen, Screen::Game);
}

// Out of the host's reach too long, the app open: back to Play together, and
// from there in the game again, the address and the code still there; and
// once more
TEST(JoiningAgainTest, OutOfReachTooLongTheyJoinItAgain) {
  GameWithAda game;
  AppScreens &screens = game.ada->padd<AppScreens>();
  const Taps taps(
      [&](int x, int y) { onPaddThread(screens, [&](AppScreens &p) { p.tap(x, y); }); });
  for (int again = 0; again < 2; ++again) {
    onPaddThread(game.ada->padd<SeatTablePadd>(),
                 [](SeatTablePadd &p) { EXPECT_EQ(p.table().end(), SeatTable::End::Playing); });
    onPaddThread(screens, [](AppScreens &p) {
      ScratchPadd::PaddTestAccess::send(p, Network::BridgeLeave{});
    });
    ASSERT_TRUE(eventually([&] { return screens.seen().screen == Screen::Together; })) << again;
    EXPECT_EQ(screens.seen().why, "the host left");
    ASSERT_TRUE(eventually([&] { return game.host->status().botsFor == game.bit(); })) << again;
    EXPECT_TRUE(game.goesOn(10));
    const std::size_t played = screens.seen().played;
    const std::uint32_t moves = game.host->moves();
    taps.menu(3, 1);
    ASSERT_EQ(screens.seen().screen, Screen::Join);
    taps.join(Handheld::JoinScreen::IdJoin);
    ASSERT_TRUE(eventually([&] { return screens.seen().screen == Screen::Game; })) << again;
    ASSERT_TRUE(eventually([&] { return game.host->status() == Status{}; })) << "not counted back";
    EXPECT_EQ(GameWithAda::playerOn(*game.ada), game.player);
    EXPECT_LE(screens.seen().played - played, game.host->moves() - moves) << "told the game again";
    EXPECT_TRUE(game.goesOn(20)) << "the game stopped";
  }
}

// The demo's address (--address) is the one joined, whatever the last one
// joined was: it was typed after that, kept on the card, and neither was found
TEST(JoiningAgainTest, TheDemoJoinsByItsOwnAddress) {
  const std::string last = "10.0.0.9";
  std::string error;
  ASSERT_TRUE(ScratchPadd::Storage::saveFile(
      kept(kAddressFile), std::vector<std::uint8_t>(last.begin(), last.end()), error))
      << error;
  gPort = freshPort();
  Host host;
  const auto ada = adasApp();
  EXPECT_TRUE(eventually([&] { return host.screens().inLobby() == 2; }, 30s));
  std::remove(kept(kAddressFile).c_str());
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
  const Taps taps([&](int x, int y) { menus.tap(x, y, 0.0); });
  taps.menu(5, 1);
  taps.menu(3, 1);
  ASSERT_EQ(flow.screen(), Screen::Join);
  taps.join(Handheld::JoinScreen::IdCode);
  taps.type(kCode);
  taps.join(Handheld::JoinScreen::IdAddress);
  taps.type(kAddress);
  TableNews playing{.stage = TableNews::Stage::Playing, .players = 3, .you = 1};
  playing.names = {"Lee", "Ada", "Vega"};
  playing.people = {true, true, false};
  for (int again = 0; again < 3; ++again) {
    asked.clear();
    taps.join(Handheld::JoinScreen::IdJoin);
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
    taps.menu(3, 1);
    ASSERT_EQ(flow.screen(), Screen::Join);
  }
}
