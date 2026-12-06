// A networked game over the bridge on localhost: the host's device (its
// bridge, its table and its own person's seat) and three that join it,
// each a system as on a device of its own, every person the scripted
// player on their touch panel. Whole games over several seeds, every
// device's view in step with the host's after every move and none sent
// another's card, the host's log at the end replaying to the same result;
// the bytes each kind of message took; a stale move refused; a device
// dropped on its move and back (the game waiting, then catching it up); a
// bot taking the seat of one that doesn't come back; the host leaving;
// another rules version refused; and a game through a slower link (delays,
// jitter, stalls).
#include "ScriptedSeat.hpp"

#include <CosmicHex/NetPlay/TablePadds.hpp>
#include <CosmicHex/Views.hpp>

#include <RunningSystems.hpp>
#include <ScratchPadd/Network/NetworkPadd.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <memory>
#include <mutex>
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

class TestBridge : public TableBridge {
public:
  explicit TestBridge(ScratchPadd::System *system) : TableBridge(system, gPort) {}
};

// A device's own hand at the bridge: an intent sent up as its seat (a stale
// one), and what's refused it
class IntentPadd : public ScratchPadd::Base {
public:
  explicit IntentPadd(ScratchPadd::System *system) : Base(system) {
    receive<Network::From<Refused>>([this](const Network::From<Refused> &refused) {
      std::lock_guard lock(mutex_);
      refused_.push_back(refused.message.why);
    });
  }
  std::string name() override { return "IntentPadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::vector<std::string> refused() {
    std::lock_guard lock(mutex_);
    return refused_;
  }

private:
  std::mutex mutex_;
  std::vector<std::string> refused_;
};

using HostDevice = Running<Network::NetworkPadd, TestBridge, HostTablePadd, SeatTablePadd>;
using JoinerDevice = Running<TestBridge, SeatTablePadd, IntentPadd>;

// A seat as the test sees it, read on its padd's thread
struct Look {
  SeatTable::End end = SeatTable::End::Playing;
  std::string why;
  bool started = false, moving = false;
  int you = -1;
  std::uint32_t applied = 0;
  int mismatches = 0, catchUps = 0;
  std::vector<std::string> secrets;
  std::optional<bool> logAgrees;
  std::uint32_t checksum = 0;
};

struct Options {
  std::uint64_t seed = 1;
  int joiners = 3, players = 4;
  bool shortGame = true;
  std::chrono::milliseconds showFor{0}, hostGoneAfter{30000};
  LinkConditions link;
  std::optional<std::chrono::milliseconds> botTakesOverAfter;
  std::int32_t lastJoinersVersion = Game::kRulesVersion;
};

// The host's device and those that join it, linked on a fresh port, each
// person the scripted player (any held: their moves wait)
class LinkedTable {
public:
  explicit LinkedTable(const Options &options) : options_(options) {
    gPort = freshPort();
    host_ = std::make_unique<HostDevice>();
    HostSettings settings;
    settings.table.seed = options.seed;
    settings.table.botIterations = 4;
    if (options.shortGame) {
      settings.table.winPoints = 8;
      settings.table.exhaustHomesAt = 4;
    }
    settings.botTakesOverAfter = options.botTakesOverAfter;
    onPaddThread(hostTable(), [&](HostTablePadd &p) { p.configure(settings); });
    holds_.push_back(std::make_shared<std::atomic<bool>>(false));
    configure(host_->padd<SeatTablePadd>(), 0, {}, Game::kRulesVersion);
    onPaddThread(host_->padd<SeatTablePadd>(), [](SeatTablePadd &p) {
      ScratchPadd::PaddTestAccess::send(p, Network::BridgeHost{.code = ""});
    });
    for (int j = 1; j <= options.joiners; ++j) {
      joiners_.push_back(std::make_unique<JoinerDevice>());
      holds_.push_back(std::make_shared<std::atomic<bool>>(false));
      configure(seatPadd(j), j, options.link,
                j == options.joiners ? options.lastJoinersVersion : Game::kRulesVersion);
      join(j);
    }
  }

  HostTablePadd &hostTable() { return host_->padd<HostTablePadd>(); }
  // Device 0 is the host's; 1 to 3 join it
  SeatTablePadd &seatPadd(int device) {
    return device == 0 ? host_->padd<SeatTablePadd>()
                       : joiners_[device - 1u]->padd<SeatTablePadd>();
  }
  JoinerDevice &joiner(int device) { return *joiners_[device - 1u]; }
  int devices() const { return 1 + options_.joiners; }
  void hold(int device, bool on) { *holds_[static_cast<std::size_t>(device)] = on; }

  Look look(int device) {
    return onPaddThread(seatPadd(device), [](SeatTablePadd &p) {
      const SeatTable &t = p.table();
      return Look{.end = t.end(),
                  .why = t.why(),
                  .started = t.started(),
                  .moving = t.yourMove() || t.yourRollWaits(),
                  .you = t.you(),
                  .applied = t.applied(),
                  .mismatches = t.mismatches(),
                  .catchUps = t.catchUps(),
                  .secrets = t.secrets(),
                  .logAgrees = t.logAgrees(),
                  .checksum = publicChecksum(t.view())};
    });
  }
  template <typename Read> auto onHost(Read read) {
    return onPaddThread(hostTable(), [&](HostTablePadd &p) { return read(p.table()); });
  }
  std::uint32_t hostMoves() {
    return onHost([](const HostTable &t) { return t.moves(); });
  }

  // Everyone in the lobby (the host's own person too), then the start
  bool start(int seated) {
    if (!eventually(
            [&] { return onHost([](const HostTable &t) { return t.waiting(); }) == seated; }, 10s))
      return false;
    return onPaddThread(hostTable(), [&](HostTablePadd &p) { return p.start(options_.players); });
  }
  // The game played to its end, every device told (those in `away` aside);
  // false if it isn't within `within`, or by `mostMoves` (four scripted
  // people now and then build too little for anyone to win)
  bool playToTheEnd(std::chrono::milliseconds within, const std::vector<int> &away = {},
                    std::uint32_t mostMoves = 4000) {
    bool stuck = false;
    const bool ended = eventually(
        [&] {
          stuck = hostMoves() > mostMoves;
          if (stuck)
            return true;
          if (!onHost([](const HostTable &t) { return t.over(); }))
            return false;
          for (int d = 0; d < devices(); ++d)
            if (std::ranges::find(away, d) == away.end() && look(d).end != SeatTable::End::Over)
              return false;
          return true;
        },
        within);
    return ended && !stuck;
  }
  void leave(int device) {
    onPaddThread(seatPadd(device), [](SeatTablePadd &p) {
      ScratchPadd::PaddTestAccess::send(p, Network::BridgeLeave{});
    });
  }
  void join(int device) {
    onPaddThread(seatPadd(device), [](SeatTablePadd &p) {
      ScratchPadd::PaddTestAccess::send(p, Network::BridgeJoin{.address = "127.0.0.1"});
    });
  }
  Network::BridgeTraffic traffic() {
    return onPaddThread(host_->padd<TestBridge>(), [](TestBridge &b) { return b.traffic(); });
  }
  void hostLeaves() { host_.reset(); }

  // Every device (those in `away` aside) in step with the host's game, none
  // sent another's card, and, the game over, the host's log replaying to its
  // view
  void expectInStep(const std::string &what, const std::vector<int> &away = {}) {
    const bool over = onHost([](const HostTable &t) { return t.over(); });
    if (!over) { // (stopped part way: every person's moves held, the game still, everyone at its
                 // last move)
      for (int d = 0; d < devices(); ++d)
        hold(d, true);
      std::uint32_t last = 0;
      eventually([&] {
        const std::uint32_t moves = hostMoves();
        const bool still = moves == last;
        last = moves;
        std::this_thread::sleep_for(100ms);
        for (int d = 0; d < devices(); ++d)
          if (std::ranges::find(away, d) == away.end() && look(d).applied != moves)
            return false;
        return still && hostMoves() == moves;
      });
    }
    const std::uint32_t moves = hostMoves();
    const std::uint32_t checksum =
        onHost([](const HostTable &t) { return publicChecksum(t.game()->state()); });
    for (int d = 0; d < devices(); ++d) {
      if (std::ranges::find(away, d) != away.end())
        continue;
      const Look seat = look(d);
      EXPECT_EQ(seat.mismatches, 0) << what << " device " << d;
      EXPECT_TRUE(seat.secrets.empty()) << what << " device " << d << ": " << seat.secrets.front();
      EXPECT_EQ(seat.applied, moves) << what << " device " << d;
      EXPECT_EQ(seat.checksum, checksum) << what << " device " << d;
      if (over) {
        EXPECT_EQ(seat.logAgrees, std::optional<bool>(true)) << what << " device " << d;
      }
    }
  }

private:
  void configure(SeatTablePadd &padd, int device, LinkConditions link, std::int32_t version) {
    auto scripted = ScriptedSeat::chooser(options_.seed * 10 + static_cast<std::uint64_t>(device));
    auto held = holds_[static_cast<std::size_t>(device)];
    SeatTablePadd::Chooser chooser = [scripted, held](const SeatTable &t) {
      return *held ? std::nullopt : scripted(t);
    };
    const SeatSettings settings{.name = "Person " + std::to_string(device + 1),
                                .rulesVersion = version,
                                .showFor = options_.showFor,
                                .hostGoneAfter = options_.hostGoneAfter};
    link.seed = options_.seed * 100 + static_cast<std::uint64_t>(device);
    onPaddThread(padd, [&](SeatTablePadd &p) { p.configure(settings, chooser, link); });
  }

  Options options_;
  std::unique_ptr<HostDevice> host_;
  std::vector<std::unique_ptr<JoinerDevice>> joiners_;
  std::vector<std::shared_ptr<std::atomic<bool>>> holds_;
};

// The bytes each kind of message took over a game, as the host's bridge
// counted them
void printTraffic(const Network::BridgeTraffic &traffic, std::uint32_t moves) {
  std::printf("%-8s %8s %9s %9s %9s %6s\n", "message", "frames", "bytes", "per frame", "per move",
              "way");
  std::uint64_t total = 0;
  for (const auto &[name, type] : traffic.byType)
    for (const bool sent : {true, false}) {
      const Network::BridgeTraffic::Count &count = sent ? type.sent : type.received;
      if (count.frames == 0)
        continue;
      total += count.bytes;
      std::printf("%-8s %8llu %9llu %9.1f %9.2f %6s\n", name.c_str(),
                  static_cast<unsigned long long>(count.frames),
                  static_cast<unsigned long long>(count.bytes),
                  static_cast<double>(count.bytes) / static_cast<double>(count.frames),
                  static_cast<double>(count.bytes) / static_cast<double>(moves),
                  sent ? "down" : "up");
    }
  std::printf("all: %llu bytes over %u moves, %.1f a move\n",
              static_cast<unsigned long long>(total), moves,
              static_cast<double>(total) / static_cast<double>(moves));
}

constexpr std::uint64_t kSeeds[] = {1, 2, 3, 5, 6, 7, 8, 9};

} // namespace

// The host's own person and three that join: whole games, every device in
// step after every move, the host's log at the end replaying to the result;
// the first game's bytes by kind of message. The people's moves are the
// scripted player's, made as each device's view arrives, so a game's path
// depends on the timing, and four scripted people now and then build too
// little for anyone to win: such a game stops at 4,000 moves, still in
// step, and most end
TEST(NetTableTest, FourDevicesPlayWholeGames) {
  int ended = 0;
  for (const std::uint64_t seed : kSeeds) {
    LinkedTable table({.seed = seed});
    ASSERT_TRUE(table.start(4)) << "seed " << seed;
    const bool end = table.playToTheEnd(120s);
    ended += end ? 1 : 0;
    table.expectInStep("seed " + std::to_string(seed));
    const std::vector<std::string> refusals =
        onPaddThread(table.hostTable(), [](HostTablePadd &p) { return p.table().refusals(); });
    for (const std::string &why : refusals) // (a move made the moment before the game moved on)
      EXPECT_EQ(why, "the game has moved on") << "seed " << seed;
    if (seed == kSeeds[0]) {
      std::printf("Seed %llu, four people:\n", static_cast<unsigned long long>(seed));
      printTraffic(table.traffic(), table.hostMoves());
    }
  }
  EXPECT_GE(ended, 6);
  std::printf("%d of %zu games ended\n", ended, std::size(kSeeds));
}

// One whole game under the agreed rules, its bytes by kind of message
TEST(NetTableTest, AWholeGameUnderTheAgreedRules) {
  LinkedTable table({.seed = 3, .shortGame = false});
  ASSERT_TRUE(table.start(4));
  ASSERT_TRUE(table.playToTheEnd(240s)) << table.hostMoves();
  table.expectInStep("the agreed rules");
  std::printf("A game under the agreed rules, four people:\n");
  printTraffic(table.traffic(), table.hostMoves());
}

// A move sent after the game's moved on is refused, to that device alone,
// and the game goes on to its end
TEST(NetTableTest, AStaleMoveIsRefused) {
  LinkedTable table({.seed = 2});
  ASSERT_TRUE(table.start(4));
  ASSERT_TRUE(eventually([&] { return table.hostMoves() > 30; }, 30s));
  onPaddThread(table.joiner(1).padd<IntentPadd>(), [](IntentPadd &p) {
    ScratchPadd::PaddTestAccess::send(
        p, Network::To<Intent>{.seat = Network::kHostSeat,
                               .message = {.after = 3, .action = {.kind = Action::Kind::EndTurn}}});
  });
  EXPECT_TRUE(eventually([&] {
    return table.joiner(1).padd<IntentPadd>().refused() ==
           std::vector<std::string>{"the game has moved on"};
  }));
  ASSERT_TRUE(table.playToTheEnd(120s));
  table.expectInStep("after a stale move");
  EXPECT_TRUE(table.joiner(2).padd<IntentPadd>().refused().empty());
}

// A device that drops out on its move: the game waits for it (no move made,
// the others told whom for); back, it gets its seat and catches up, and the
// game goes on to its end
TEST(NetTableTest, ADeviceDroppedOnItsMoveRejoins) {
  LinkedTable table({.seed = 5});
  table.hold(2, true);
  ASSERT_TRUE(table.start(4));
  ASSERT_TRUE(eventually([&] { return table.look(2).moving; }, 60s));
  const std::uint32_t made = table.hostMoves();
  table.leave(2);
  ASSERT_TRUE(
      eventually([&] { return table.onHost([](const HostTable &t) { return t.paused(); }); }));
  EXPECT_TRUE(eventually([&] {
    return onPaddThread(table.seatPadd(1), [](SeatTablePadd &p) { return p.table().paused(); });
  }));
  std::this_thread::sleep_for(500ms);
  EXPECT_EQ(table.hostMoves(), made) << "a move made while waiting";
  table.hold(2, false);
  table.join(2);
  ASSERT_TRUE(
      eventually([&] { return !table.onHost([](const HostTable &t) { return t.paused(); }); }));
  ASSERT_TRUE(table.playToTheEnd(120s));
  table.expectInStep("after a device dropped");
}

// A device that doesn't come back: after a while (the host's setting) a bot
// plays its seat, and the game goes on to its end without it
TEST(NetTableTest, ABotTakesTheSeatOfOneThatDoesntComeBack) {
  LinkedTable table({.seed = 6, .botTakesOverAfter = 500ms});
  ASSERT_TRUE(table.start(4));
  ASSERT_TRUE(eventually([&] { return table.hostMoves() > 20; }, 30s));
  const int player = table.look(1).you;
  table.leave(1);
  EXPECT_TRUE(eventually([&] {
    return table.onHost([](const HostTable &t) { return t.status().botsFor; }) == 1u << player;
  }));
  ASSERT_TRUE(table.playToTheEnd(120s, {1}));
  EXPECT_EQ(table.onHost([](const HostTable &t) { return t.status().botsFor; }), 1u << player);
  table.expectInStep("a bot in a seat", {1});
}

// The host gone mid-game: the others' games end after a while, each keeping
// its stream
TEST(NetTableTest, TheHostLeavingEndsTheGame) {
  LinkedTable table({.seed = 7, .hostGoneAfter = 1000ms});
  ASSERT_TRUE(table.start(4));
  ASSERT_TRUE(eventually([&] { return table.hostMoves() > 40; }, 30s));
  table.hostLeaves();
  for (int d = 1; d <= 3; ++d) {
    EXPECT_TRUE(eventually([&] { return table.look(d).end == SeatTable::End::HostLeft; }, 10s))
        << "device " << d;
    const Look seat = table.look(d);
    EXPECT_GT(seat.applied, 40u) << "device " << d;
    EXPECT_EQ(seat.mismatches, 0) << "device " << d;
  }
}

// A device on another rules version isn't seated, and is told why; the
// others play without it
TEST(NetTableTest, AnotherRulesVersionIsRefused) {
  LinkedTable table({.seed = 8, .lastJoinersVersion = Game::kRulesVersion + 1});
  EXPECT_TRUE(eventually([&] { return table.look(3).end == SeatTable::End::NotSeated; }));
  EXPECT_EQ(table.look(3).why, *versionMismatch(Game::kRulesVersion + 1));
  ASSERT_TRUE(table.start(3));
  EXPECT_LT(table.onHost([](const HostTable &t) { return t.playerOf(4); }), 0);
}

// Through a slower link than localhost's (a delay, jitter, and stalls now
// and then), screens taking a moment to show each move, and a bot: the game
// still plays to its end in step
TEST(NetTableTest, AGameThroughASlowerLink) {
  LinkedTable table(
      {.seed = 9,
       .joiners = 2,
       .players = 4,
       .showFor = 20ms,
       .link = {.delay = 15ms, .jitter = 15ms, .stallEvery = 2000ms, .stallFor = 300ms}});
  ASSERT_TRUE(table.start(3));
  ASSERT_TRUE(table.playToTheEnd(240s)) << table.hostMoves();
  table.expectInStep("a slower link");
}
