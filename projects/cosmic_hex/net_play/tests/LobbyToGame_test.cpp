// A game between devices from its lobby to its end, over the bridge on
// localhost, by the messages the app's screens send and get (TableMessages:
// OpenTable, JoinTable, ChooseTable, StartTable; TableNews and each
// TableSnapshot back): a host and three that join it by its code and
// address, each a system as on a device of its own, the screens a stand-in
// that keeps what it's told, every person the scripted player on their
// touch panel. Everyone sees the lobby fill and the host's choices; one
// more is refused, as is a wrong code; the start orders everyone by the
// roll; the game plays to its end, every device in step and never shown
// another's cards. And the host closing the lobby, its joiner told why.
#include "ScriptedSeat.hpp"

#include <CosmicHex/Handheld/TableMessages.hpp>
#include <CosmicHex/NetPlay/TablePadds.hpp>
#include <CosmicHex/Views.hpp>

#include <RunningSystems.hpp>
#include <ScratchPadd/Network/NetworkPadd.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::NetPlay;
using namespace std::chrono_literals;
namespace Network = ScratchPadd::Network;
using ScratchPadd::onPaddThread;
using ScratchPadd::Testing::eventually;
using ScratchPadd::Testing::freshPort;
using ScratchPadd::Testing::Running;

namespace {

std::uint16_t gPort = 0;
constexpr const char *kCode = "K7QM";

class TestBridge : public TableBridge {
public:
  explicit TestBridge(ScratchPadd::System *system) : TableBridge(system, gPort) {}
};

// The screens' stand-in: what they're told (the news, each state), and
// what they ask (sent from here, as ScreenPadd sends it)
class ScreensPadd : public ScratchPadd::Base {
public:
  explicit ScreensPadd(ScratchPadd::System *system) : Base(system) {
    receive<Handheld::TableNews>([this](const Handheld::TableNews &news) {
      std::lock_guard lock(mutex_);
      news_ = news;
      stages_.insert(news.stage);
    });
    receive<Handheld::TableSnapshot>([this](const Handheld::TableSnapshot &snapshot) {
      std::lock_guard lock(mutex_);
      ++snapshots_;
      if (snapshot.viewer != news_.you)
        wrongViewer_ = true;
      for (const std::string &secret : Handheld::secretsIn(snapshot, true))
        secrets_.push_back(secret);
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
  bool saw(Handheld::TableNews::Stage stage) {
    std::lock_guard lock(mutex_);
    return stages_.contains(stage);
  }
  int snapshots() {
    std::lock_guard lock(mutex_);
    return snapshots_;
  }
  bool wrongViewer() {
    std::lock_guard lock(mutex_);
    return wrongViewer_;
  }
  std::vector<std::string> secrets() {
    std::lock_guard lock(mutex_);
    return secrets_;
  }

private:
  std::mutex mutex_;
  Handheld::TableNews news_;
  std::set<Handheld::TableNews::Stage> stages_;
  int snapshots_ = 0;
  bool wrongViewer_ = false;
  std::vector<std::string> secrets_;
};

using HostDevice =
    Running<Network::NetworkPadd, TestBridge, HostTablePadd, SeatTablePadd, ScreensPadd>;
using JoinerDevice = Running<TestBridge, SeatTablePadd, ScreensPadd>;
using Stage = Handheld::TableNews::Stage;

// The host's table for these tests: short games (ScriptedRuns'), bots that
// think little
HostSettings hostSettings(std::uint64_t seed) {
  HostSettings settings;
  settings.table.seed = seed;
  settings.table.botIterations = 4;
  settings.table.winPoints = 8;
  settings.table.exhaustHomesAt = 4;
  return settings;
}

// A device's seat, its person the scripted player, its screens headless
void prepare(SeatTablePadd &seat, std::uint64_t seed) {
  onPaddThread(seat, [&](SeatTablePadd &p) {
    p.configure({}, ScriptedSeat::chooser(seed));
    p.showEachMoveFor(0ms);
  });
}

struct Look {
  std::uint32_t applied = 0, checksum = 0;
  int mismatches = 0;
  std::optional<bool> logAgrees;
  SeatTable::End end = SeatTable::End::Playing;
  Start start;
};
Look look(SeatTablePadd &seat) {
  return onPaddThread(seat, [](SeatTablePadd &p) {
    const SeatTable &t = p.table();
    return Look{.applied = t.applied(),
                .checksum = publicChecksum(t.view()),
                .mismatches = t.mismatches(),
                .logAgrees = t.logAgrees(),
                .end = t.end(),
                .start = t.start()};
  });
}

} // namespace

// The host and three joiners through the lobby into a whole game. The
// scripted people now and then build too little for anyone to win: a game
// stopped at 4,000 moves is played again on the next seed (this test's
// allowance), at most four seeds, and one must end
TEST(LobbyToGameTest, AHostAndThreeJoinersPlayFromTheLobbyToTheEnd) {
  const std::vector<std::string> names{"James", "Lee", "Vega", "Lyra"};
  bool ended = false;
  for (std::uint64_t seed = 1; seed <= 4 && !ended; ++seed) {
    gPort = freshPort();
    auto host = std::make_unique<HostDevice>();
    onPaddThread(host->padd<HostTablePadd>(),
                 [&](HostTablePadd &p) { p.openWith(hostSettings(seed)); });
    prepare(host->padd<SeatTablePadd>(), seed * 10);
    host->padd<ScreensPadd>().ask(Handheld::OpenTable{.name = names[0], .code = kCode});
    ASSERT_TRUE(eventually([&] { return host->padd<ScreensPadd>().news().stage == Stage::Lobby; }));
    EXPECT_TRUE(eventually([&] { return host->padd<ScreensPadd>().news().code == kCode; }));
    EXPECT_TRUE(host->padd<ScreensPadd>().news().hosting);

    std::vector<std::unique_ptr<JoinerDevice>> joiners;
    for (std::size_t j = 1; j < names.size(); ++j) {
      joiners.push_back(std::make_unique<JoinerDevice>());
      prepare(joiners.back()->padd<SeatTablePadd>(), seed * 10 + j);
      joiners.back()->padd<ScreensPadd>().ask(
          Handheld::JoinTable{.address = "127.0.0.1", .code = kCode, .name = names[j]});
      // (each in before the next: the lobby keeps the order they joined)
      ASSERT_TRUE(eventually([&] {
        return joiners.back()->padd<ScreensPadd>().news().lobby.people.size() == j + 1;
      })) << "seed "
          << seed << ", joiner " << j;
    }
    // Everyone sees the same lobby, the host first, each their own place
    for (std::size_t d = 0; d < names.size(); ++d) {
      ScreensPadd &screens =
          d == 0 ? host->padd<ScreensPadd>() : joiners[d - 1]->padd<ScreensPadd>();
      ASSERT_TRUE(eventually([&] { return screens.news().lobby.people == names; }))
          << "device " << d;
      EXPECT_EQ(screens.news().lobby.you, static_cast<int>(d));
      EXPECT_EQ(screens.news().lobby.bots(), 0);
    }

    // The host's choices, seen by everyone: a board for four, and a bot
    // after a minute for one who drops
    const std::string board = boardChoices(4).back().name;
    host->padd<ScreensPadd>().ask(
        Handheld::ChooseTable{.players = 4, .board = board, .botAfterSeconds = 60});
    for (auto &joiner : joiners)
      EXPECT_TRUE(eventually([&] {
        const Handheld::TableLobby lobby = joiner->padd<ScreensPadd>().news().lobby;
        return lobby.board == board && lobby.botAfterSeconds == 60;
      }));

    // One more is refused (the table's full), and so is a wrong code
    if (seed == 1) {
      JoinerDevice late, wrong;
      late.padd<ScreensPadd>().ask(
          Handheld::JoinTable{.address = "127.0.0.1", .code = kCode, .name = "Orion"});
      wrong.padd<ScreensPadd>().ask(
          Handheld::JoinTable{.address = "127.0.0.1", .code = "AAAA", .name = "Nova"});
      EXPECT_TRUE(eventually([&] {
        const Handheld::TableNews news = late.padd<ScreensPadd>().news();
        return news.stage == Stage::Ended && news.why == "the game is full";
      }));
      EXPECT_TRUE(eventually([&] {
        const Handheld::TableNews news = wrong.padd<ScreensPadd>().news();
        return news.stage == Stage::Ended && news.why == "wrong code";
      }));
    }

    // The start: everyone ordered by the roll, each told who sits where
    host->padd<ScreensPadd>().ask(Handheld::StartTable{});
    std::vector<SeatTablePadd *> seats{&host->padd<SeatTablePadd>()};
    std::vector<ScreensPadd *> screens{&host->padd<ScreensPadd>()};
    for (auto &joiner : joiners) {
      seats.push_back(&joiner->padd<SeatTablePadd>());
      screens.push_back(&joiner->padd<ScreensPadd>());
    }
    for (ScreensPadd *s : screens)
      ASSERT_TRUE(eventually([&] { return s->news().stage == Stage::Playing; }));
    std::set<int> places;
    for (std::size_t d = 0; d < seats.size(); ++d) {
      const Handheld::TableNews news = screens[d]->news();
      places.insert(news.you);
      EXPECT_EQ(news.names[static_cast<std::size_t>(news.you)], names[d]);
      EXPECT_EQ(news.names, screens[0]->news().names);
      EXPECT_EQ(news.players, 4);
      EXPECT_FALSE(look(*seats[d]).start.orderRolls.empty());
    }
    EXPECT_EQ(places.size(), names.size()) << "two devices in one seat";

    // The game to its end (or the scripted people's stall, at 4,000 moves)
    const auto hostMoves = [&] {
      return onPaddThread(host->padd<HostTablePadd>(),
                          [](HostTablePadd &p) { return p.table().moves(); });
    };
    bool stalled = false;
    ASSERT_TRUE(eventually(
        [&] {
          stalled = hostMoves() > 4000;
          return stalled || std::ranges::all_of(seats, [](SeatTablePadd *seat) {
                   return look(*seat).end == SeatTable::End::Over;
                 });
        },
        180s))
        << "seed " << seed << ": " << hostMoves() << " moves";
    if (stalled)
      continue;
    ended = true;
    const std::uint32_t moves = hostMoves();
    for (std::size_t d = 0; d < seats.size(); ++d) {
      const Look seat = look(*seats[d]);
      EXPECT_EQ(seat.applied, moves) << "device " << d;
      EXPECT_EQ(seat.mismatches, 0) << "device " << d;
      EXPECT_EQ(seat.logAgrees, std::optional<bool>(true)) << "device " << d;
      EXPECT_GT(screens[d]->snapshots(), 0) << "device " << d;
      EXPECT_FALSE(screens[d]->wrongViewer()) << "device " << d;
      const std::vector<std::string> secrets = screens[d]->secrets();
      EXPECT_TRUE(secrets.empty()) << "device " << d << ": " << secrets.front();
    }
    std::printf("Seed %llu: from the lobby to the end in %u moves\n",
                static_cast<unsigned long long>(seed), moves);
  }
  EXPECT_TRUE(ended) << "no game ended in four seeds";
}

// The host closing the table while someone waits in the lobby: they're
// told at once why
TEST(LobbyToGameTest, TheHostClosingTheLobbyTellsTheJoiner) {
  gPort = freshPort();
  HostDevice host;
  JoinerDevice joiner;
  onPaddThread(host.padd<HostTablePadd>(), [](HostTablePadd &p) { p.openWith(hostSettings(1)); });
  prepare(host.padd<SeatTablePadd>(), 1);
  prepare(joiner.padd<SeatTablePadd>(), 2);
  host.padd<ScreensPadd>().ask(Handheld::OpenTable{.name = "James", .code = kCode});
  joiner.padd<ScreensPadd>().ask(
      Handheld::JoinTable{.address = "127.0.0.1", .code = kCode, .name = "Lee"});
  ASSERT_TRUE(
      eventually([&] { return joiner.padd<ScreensPadd>().news().lobby.people.size() == 2; }, 10s));
  host.padd<ScreensPadd>().ask(Handheld::LeaveTable{});
  EXPECT_TRUE(eventually([&] {
    const Handheld::TableNews news = joiner.padd<ScreensPadd>().news();
    return news.stage == Stage::Ended && news.why == "the host closed the table";
  }));
  EXPECT_TRUE(eventually([&] { return host.padd<ScreensPadd>().news().stage == Stage::Off; }));
}

// The host's code can reach its seat's table before the screens' OpenTable
// does (the screens tell the host's table first, on a thread of its own):
// it's the host's to show all the same. Ignored, the lobby had no code, for
// good
TEST(LobbyToGameTest, TheHostsCodeIsShownHoweverSoonItComes) {
  gPort = freshPort();
  JoinerDevice device; // (no host's table: the test is that part)
  ScreensPadd &screens = device.padd<ScreensPadd>();
  screens.ask(Network::BridgeHost{.code = kCode});
  screens.ask(Handheld::OpenTable{.name = "James"});
  EXPECT_TRUE(eventually([&] { return screens.news().hosting && screens.news().code == kCode; }));
  // (left, and another hosted: never the last one's)
  screens.ask(Handheld::LeaveTable{});
  ASSERT_TRUE(eventually([&] { return !screens.news().hosting; }));
  screens.ask(Handheld::OpenTable{.name = "James"});
  ASSERT_TRUE(eventually([&] { return screens.news().hosting; }));
  EXPECT_EQ(screens.news().code, "");
}
