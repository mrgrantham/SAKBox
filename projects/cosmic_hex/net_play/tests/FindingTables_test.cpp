// Finding a table nearby and joining it, over the real UDP beacon and the
// bridge on this computer, by the messages the app's screens send and get:
// a host whose open lobby announces itself (TableBeacon), and a joiner
// whose screens look for tables (LookForTables), are told of the host's
// (TablesNearby: its name, how many are in, its seats, the same rules),
// join it where it was heard (JoinTable with its address and port, and
// the code the host's screen shows) and come into its lobby; the
// announcement then says two are in; once the game starts the host goes
// quiet and the table is forgotten.
//
// The host's beacon also announces straight to 127.0.0.1, beside its
// broadcasts: Bazel's macOS sandbox lets broadcasts through on this
// computer (Beacon_test's HeardByBroadcast says when one doesn't), but a
// machine without a network, or a sandbox that refuses them, would hear
// only that. Each device a system as on a device of its own.
#include <CosmicHex/Handheld/TableMessages.hpp>
#include <CosmicHex/NetPlay/TablePadds.hpp>

#include <RunningSystems.hpp>
#include <ScratchPadd/Network/NetworkPadd.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::NetPlay;
using namespace std::chrono_literals;
namespace Network = ScratchPadd::Network;
using ScratchPadd::onPaddThread;
using ScratchPadd::Testing::eventually;
using ScratchPadd::Testing::freshPort;
using ScratchPadd::Testing::freshUdpPort;
using ScratchPadd::Testing::Running;

namespace {

std::uint16_t gPort = 0, gBeaconPort = 0;
constexpr const char *kCode = "K7QM";

class TestBridge : public TableBridge {
public:
  explicit TestBridge(ScratchPadd::System *system) : TableBridge(system, gPort) {}
};

// Announcing twice a second, a silent table forgotten after 1.5 s; straight
// to 127.0.0.1 too
class TestBeacon : public TableBeacon {
public:
  explicit TestBeacon(ScratchPadd::System *system)
      : TableBeacon(system, gBeaconPort, {.every = 500ms, .forgetAfter = 1500ms}) {
    alsoTo({"127.0.0.1"});
  }
};

// The screens' stand-in: what they're told, and what they ask
class ScreensPadd : public ScratchPadd::Base {
public:
  explicit ScreensPadd(ScratchPadd::System *system) : Base(system) {
    receive<Handheld::TableNews>([this](const Handheld::TableNews &news) {
      std::lock_guard lock(mutex_);
      news_ = news;
    });
    receive<Handheld::TablesNearby>([this](const Handheld::TablesNearby &nearby) {
      std::lock_guard lock(mutex_);
      nearby_ = nearby.tables;
    });
  }
  std::string name() override { return "ScreensPadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }

  template <typename T> void ask(const T &message) {
    onPaddThread(*this, [&](ScreensPadd &p) { ScratchPadd::PaddTestAccess::send(p, message); });
  }
  Handheld::TableNews news() {
    std::lock_guard lock(mutex_);
    return news_;
  }
  std::vector<Handheld::TableNearby> nearby() {
    std::lock_guard lock(mutex_);
    return nearby_;
  }

private:
  std::mutex mutex_;
  Handheld::TableNews news_;
  std::vector<Handheld::TableNearby> nearby_;
};

// The network played by the test: whatever would listen can't, for this reason
class NothingListens {
public:
  NothingListens(Network::ListenProblem why, const std::string &error) {
    Network::services().listen([why, error](Network::Service *added, Network::Service *) {
      if (added)
        added->listening(why, error);
    });
  }
  ~NothingListens() { Network::services().listen(nullptr); }
  NothingListens(const NothingListens &) = delete;
  NothingListens &operator=(const NothingListens &) = delete;
};

using HostDevice = Running<Network::NetworkPadd, TestBridge, TestBeacon, HostTablePadd,
                           SeatTablePadd, ScreensPadd>;
using JoinerDevice = Running<TestBridge, TestBeacon, SeatTablePadd, ScreensPadd>;
using Stage = Handheld::TableNews::Stage;

} // namespace

TEST(FindingTablesTest, AJoinerFindsTheHostNearbyAndJoinsIt) {
  gPort = freshPort();
  gBeaconPort = freshUdpPort();
  HostDevice host;
  JoinerDevice joiner;
  ScreensPadd &hostScreens = host.padd<ScreensPadd>();
  ScreensPadd &joinerScreens = joiner.padd<ScreensPadd>();
  onPaddThread(host.padd<HostTablePadd>(), [](HostTablePadd &p) { p.openWith({}); });

  // The joiner looks before the host opens its table: nothing yet
  joinerScreens.ask(Handheld::LookForTables{.on = true});
  hostScreens.ask(Handheld::OpenTable{.name = "James", .code = kCode});
  ASSERT_TRUE(eventually([&] { return hostScreens.news().stage == Stage::Lobby; }));

  // The host's table heard: its name, one in of four, the same rules,
  // where it is (its bridge's port), and no code (typed from its screen)
  ASSERT_TRUE(eventually([&] { return joinerScreens.nearby().size() == 1; }));
  const Handheld::TableNearby found = joinerScreens.nearby().front();
  EXPECT_EQ(found.host, "James");
  EXPECT_EQ(found.people, 1);
  EXPECT_EQ(found.players, 4);
  EXPECT_TRUE(found.sameRules);
  EXPECT_TRUE(found.canJoin());
  EXPECT_EQ(found.port, gPort);
  EXPECT_FALSE(found.address.empty());
  EXPECT_TRUE(found.code.empty());

  // Joined where it was heard, with the code: into the lobby
  joinerScreens.ask(Handheld::JoinTable{
      .address = found.address, .code = kCode, .name = "Lee", .port = found.port});
  ASSERT_TRUE(eventually([&] {
    const Handheld::TableNews news = joinerScreens.news();
    return news.stage == Stage::Lobby && news.lobby.people.size() == 2;
  }));
  EXPECT_EQ(joinerScreens.news().lobby.people, (std::vector<std::string>{"James", "Lee"}));
  // The announcement follows the lobby: two in now; three seats when the
  // host chooses three
  EXPECT_TRUE(eventually([&] {
    const auto nearby = joinerScreens.nearby();
    return nearby.size() == 1 && nearby[0].people == 2;
  }));
  hostScreens.ask(Handheld::ChooseTable{.players = 3, .board = "", .botAfterSeconds = 0});
  EXPECT_TRUE(eventually([&] {
    const auto nearby = joinerScreens.nearby();
    return nearby.size() == 1 && nearby[0].players == 3 && nearby[0].id == found.id;
  }));

  // Started: the lobby's closed, the host goes quiet, and the table's forgotten
  hostScreens.ask(Handheld::StartTable{});
  ASSERT_TRUE(eventually([&] { return joinerScreens.news().stage == Stage::Playing; }));
  EXPECT_TRUE(eventually([&] { return joinerScreens.nearby().empty(); }));

  // Done looking: the beacon stops listening
  joinerScreens.ask(Handheld::LookForTables{.on = false});
  EXPECT_TRUE(eventually([&] { return joinerScreens.nearby().empty(); }));
  hostScreens.ask(Handheld::StopGame{});
}

// A host that closes its lobby goes quiet; one that leaves without saying
// so (its device switched off) is forgotten once it's silent
TEST(FindingTablesTest, AClosedTableIsForgotten) {
  gPort = freshPort();
  gBeaconPort = freshUdpPort();
  JoinerDevice joiner;
  ScreensPadd &joinerScreens = joiner.padd<ScreensPadd>();
  joinerScreens.ask(Handheld::LookForTables{.on = true});
  {
    HostDevice host;
    onPaddThread(host.padd<HostTablePadd>(), [](HostTablePadd &p) { p.openWith({}); });
    host.padd<ScreensPadd>().ask(Handheld::OpenTable{.name = "James", .code = kCode});
    ASSERT_TRUE(eventually([&] { return joinerScreens.nearby().size() == 1; }));
    host.padd<ScreensPadd>().ask(Handheld::LeaveTable{});
    EXPECT_TRUE(eventually([&] { return joinerScreens.nearby().empty(); }));
    host.padd<ScreensPadd>().ask(Handheld::OpenTable{.name = "James", .code = kCode});
    ASSERT_TRUE(eventually([&] { return joinerScreens.nearby().size() == 1; }));
  } // (the host's device gone, mid-announcement)
  EXPECT_TRUE(eventually([&] { return joinerScreens.nearby().empty(); }));
}

// A table whose port another app has isn't announced, as joining there
// wouldn't reach it, and its host's screen says why; once the port's free,
// both put themselves right
TEST(FindingTablesTest, ATableNoOneCanReachIsntAnnounced) {
  std::string error;
  Network::Socket holding = Network::Socket::listenTcp(0, error);
  ASSERT_TRUE(holding.valid()) << error;
  gPort = holding.port();
  gBeaconPort = freshUdpPort();
  JoinerDevice joiner;
  HostDevice host;
  ScreensPadd &hostScreens = host.padd<ScreensPadd>();
  ScreensPadd &joinerScreens = joiner.padd<ScreensPadd>();
  joinerScreens.ask(Handheld::LookForTables{.on = true});
  onPaddThread(host.padd<HostTablePadd>(), [](HostTablePadd &p) { p.openWith({}); });
  hostScreens.ask(Handheld::OpenTable{.name = "James", .code = kCode});
  EXPECT_TRUE(eventually([&] {
    const Handheld::TableNews news = hostScreens.news();
    return news.stage == Stage::Lobby && !news.problem.empty();
  }));
  EXPECT_EQ(hostScreens.news().problem, Handheld::TableNews::portInUse(gPort));
  EXPECT_FALSE(eventually([&] { return !joinerScreens.nearby().empty(); }, 1s));

  holding.close();
  EXPECT_TRUE(eventually([&] { return joinerScreens.nearby().size() == 1; }));
  EXPECT_EQ(hostScreens.news().problem, "");
}

// A table no one can reach for another reason than its port: its host's screen
// says which it is in a player's words, never that the port's in use, nor the
// system's own words
TEST(FindingTablesTest, AHostIsToldWhyNoOneCanJoin) {
  gPort = 5007;
  gBeaconPort = freshUdpPort();
  using Problem = Network::ListenProblem;
  for (const auto &[why, error, words] :
       {std::tuple{Problem::Other, "port 5007: Permission denied",
                   Handheld::TableNews::kSomethingElse},
        std::tuple{Problem::Other, "no socket: Too many open files",
                   Handheld::TableNews::kSomethingElse},
        std::tuple{Problem::NoNetwork, "no network (Wi-Fi off?)",
                   Handheld::TableNews::kNoNetwork}}) {
    const NothingListens network(why, error);
    Running<TestBridge, TestBeacon, HostTablePadd, SeatTablePadd, ScreensPadd> host;
    ScreensPadd &screens = host.padd<ScreensPadd>();
    onPaddThread(host.padd<HostTablePadd>(), [](HostTablePadd &p) { p.openWith({}); });
    screens.ask(Handheld::OpenTable{.name = "James", .code = kCode});
    EXPECT_TRUE(eventually([&] { return !screens.news().problem.empty(); })) << error;
    EXPECT_EQ(screens.news().problem, words) << error;
  }
}
