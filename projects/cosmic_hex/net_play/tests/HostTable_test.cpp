// The host's table and the seats' joined directly, no network: messages
// queued and handed on in order, on a clock of the test's own. Whole games
// of people (the scripted player on each seat's touch panel) and bots over
// many seeds, every seat's view in step with the host's after every move,
// none of them sent another's card, and the host's log at the end replaying
// to the same result; intents refused (stale, not theirs, not allowed)
// without the game stopping; the order roll; a device away pausing the
// game and catching up when it's back; a bot standing in after a while;
// the bots waiting for the seats' screens; a checksum out of step caught
// up; the host gone; another rules version refused.
#include "ScriptedSeat.hpp"

#include <CosmicHex/NetPlay/HostTable.hpp>
#include <CosmicHex/NetPlay/SeatTable.hpp>
#include <CosmicHex/Views.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <deque>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::NetPlay;
using namespace std::chrono_literals;

namespace {

// A host and its seats' devices (device seat n is seats[n - 1]; the host's
// own person is device 1, as at the bridge), every message queued and
// handed on in the order sent; the clock moved by the test
class DirectTable {
public:
  struct Options {
    int people = 4, players = 4;
    std::uint64_t seed = 1;
    bool shortGame = true;
    std::chrono::milliseconds showFor{0}, paceCap{3000};
    std::optional<std::chrono::milliseconds> botTakesOverAfter;
  };

  explicit DirectTable(const Options &options)
      : options_(options), host_(hostSettings(options), [this](DeviceSeat to, const ToSeat &m) {
          if (linked_[to])
            down_.emplace_back(to, m);
        }) {
    for (int person = 1; person <= options.people; ++person) {
      const auto device = static_cast<DeviceSeat>(person);
      seats_.push_back(
          std::make_unique<SeatTable>(SeatSettings{.name = "Person " + std::to_string(person),
                                                   .rulesVersion = Game::kRulesVersion,
                                                   .showFor = options.showFor,
                                                   .hostGoneAfter = 5s},
                                      [this, device](const ToHost &m) {
                                        if (linked_[device])
                                          up_.emplace_back(device, m);
                                      }));
      players_.push_back(std::make_unique<ScriptedSeat>(options.seed * 10 + device));
      linked_[device] = true;
    }
  }

  static HostSettings hostSettings(const Options &options) {
    HostSettings settings;
    settings.table.seed = options.seed;
    settings.table.botIterations = 4;
    if (options.shortGame) { // (ScriptedRuns' short games)
      settings.table.winPoints = 8;
      settings.table.exhaustHomesAt = 4;
    }
    settings.paceCap = options.paceCap;
    settings.botTakesOverAfter = options.botTakesOverAfter;
    return settings;
  }

  HostTable &host() { return host_; }
  SeatTable &seat(DeviceSeat device) { return *seats_[device - 1u]; }
  ScriptedSeat &player(DeviceSeat device) { return *players_[device - 1u]; }
  int devices() const { return static_cast<int>(seats_.size()); }
  Clock::time_point now() const { return now_; }
  // Its clock moved on, and every device's turn (by its scripted player,
  // unless `play` is off)
  bool play = true;
  // Messages to a device dropped on their way (its checksum tampered with: false)
  std::function<bool(DeviceSeat, ToSeat &)> tamper;

  // Every device seated and said hello, then the start
  void start() {
    for (int d = 1; d <= devices(); ++d)
      seat(static_cast<DeviceSeat>(d)).linked(true, now_);
    deliver();
    ASSERT_TRUE(host_.start(options_.players, now_));
    deliver();
  }
  // A device's link cut, or back
  void link(DeviceSeat device, bool on) {
    linked_[device] = on;
    std::erase_if(up_, [&](const auto &m) { return m.first == device; });
    std::erase_if(down_, [&](const auto &m) { return m.first == device; });
    seat(device).linked(on, now_);
    deliver();
  }
  // A device's link quiet at the bridge (nothing heard for a while), still
  // seated, or heard again
  void quiet(DeviceSeat device, bool on) { quiet_[device] = on; }
  // The clock on by `step`, then each device and the host
  void tick(std::chrono::milliseconds step = 10ms) {
    now_ += step;
    std::uint32_t taken = 1u << 1, quiet = 0;
    for (const auto &[device, on] : linked_)
      if (on)
        taken |= 1u << device;
    for (const auto &[device, on] : quiet_)
      if (on)
        quiet |= 1u << device;
    host_.presence(taken, quiet, now_);
    for (int d = 1; d <= devices(); ++d) {
      const auto device = static_cast<DeviceSeat>(d);
      SeatTable &table = seat(device);
      table.advance(now_);
      if (play && linked_[device])
        if (const std::optional<Action> move = player(device).choose(table))
          table.play(*move);
      deliver();
    }
    host_.advance(now_);
    deliver();
  }
  // Ticks until the game's over (and every device has its end), or
  // `mostMoves` are made (a game stuck: a failure)
  bool playToTheEnd(std::uint32_t mostMoves = 4000) {
    for (int i = 0; i < 1000000 && host_.moves() <= mostMoves; ++i) {
      if (host_.over() && everyoneOver())
        return true;
      tick();
    }
    return false;
  }
  // Where it stands, for a failure
  std::string said() {
    const State &state = host_.game()->state();
    std::string text =
        "moves " + std::to_string(host_.moves()) + ", phase " +
        std::to_string(static_cast<int>(state.phase)) + ", turn " + std::to_string(state.turn) +
        ", current " + std::to_string(Game::currentPlayer(state)) + ", paused " +
        std::to_string(host_.paused()) + "; refusals " + std::to_string(host_.refusals().size()) +
        (host_.refusals().empty() ? "" : " (" + host_.refusals().back() + ")");
    for (int d = 1; d <= devices(); ++d) {
      const SeatTable &s = seat(static_cast<DeviceSeat>(d));
      if (!s.refusals().empty())
        text += "; last refused " + Game::writeAction(s.refusals().back().action);
      for (const Action &m : s.moves())
        text += " [" + Game::writeAction(m) + "]";
      if (s.yourMove()) {
        for (const Action &m : host_.game()->personMoves())
          text += " {" + Game::writeAction(m) + "}";
      }
      text += "; device " + std::to_string(d) + ": you " + std::to_string(s.you()) + " applied " +
              std::to_string(s.applied()) + " move " + std::to_string(s.yourMove()) + " roll " +
              std::to_string(s.yourRollWaits()) + " moves " + std::to_string(s.moves().size()) +
              " end " + std::to_string(static_cast<int>(s.end()));
    }
    return text;
  }
  bool everyoneOver() {
    for (int d = 1; d <= devices(); ++d)
      if (linked_[static_cast<DeviceSeat>(d)] &&
          seat(static_cast<DeviceSeat>(d)).end() != SeatTable::End::Over)
        return false;
    return true;
  }
  void deliver() {
    while (!up_.empty() || !down_.empty()) {
      while (!up_.empty()) {
        auto [from, message] = std::move(up_.front());
        up_.pop_front();
        std::visit(
            [&](const auto &m) {
              using T = std::decay_t<decltype(m)>;
              if constexpr (std::is_same_v<T, Hello>)
                host_.hello(from, m, now_);
              else if constexpr (std::is_same_v<T, Intent>)
                host_.intent(from, m, now_);
              else if constexpr (std::is_same_v<T, Shown>)
                host_.shown(from, m, now_);
              else
                host_.catchUp(from);
            },
            message);
      }
      while (!down_.empty()) {
        auto [to, message] = std::move(down_.front());
        down_.pop_front();
        if (!tamper || tamper(to, message))
          seat(to).receive(message, now_);
      }
    }
  }
  // Up to the host from a device, as if its seat sent it
  void sendUp(DeviceSeat from, const ToHost &message) {
    up_.emplace_back(from, message);
    deliver();
  }

private:
  Options options_;
  Clock::time_point now_ = Clock::time_point{} + 1h;
  std::map<DeviceSeat, bool> linked_, quiet_;
  std::deque<std::pair<DeviceSeat, ToHost>> up_;
  std::deque<std::pair<DeviceSeat, ToSeat>> down_;
  HostTable host_;
  std::vector<std::unique_ptr<SeatTable>> seats_;
  std::vector<std::unique_ptr<ScriptedSeat>> players_;
};

// Every device in step with the host and, once it's over, the host's log
// replaying to its view
void expectAllInStep(DirectTable &table, const std::string &what) {
  for (int d = 1; d <= table.devices(); ++d) {
    const SeatTable &seat = table.seat(static_cast<DeviceSeat>(d));
    EXPECT_EQ(seat.mismatches(), 0) << what << " device " << d;
    EXPECT_TRUE(seat.secrets().empty())
        << what << " device " << d << ": " << seat.secrets().front();
    EXPECT_EQ(seat.applied(), table.host().moves()) << what << " device " << d;
    if (table.host().over()) {
      EXPECT_EQ(seat.logAgrees(), std::optional<bool>(true)) << what << " device " << d;
    }
    EXPECT_EQ(publicChecksum(seat.view()), publicChecksum(table.host().game()->state()))
        << what << " device " << d;
    EXPECT_EQ(seat.view().winner, table.host().game()->state().winner) << what << " device " << d;
  }
}

} // namespace

// Four people, each on a device, the host's own person one of them: whole
// short games over many seeds, each played to its end, every move checked
// on every device
TEST(HostTableTest, PeoplePlayWholeGamesInStep) {
  std::uint32_t moves = 0;
  for (std::uint64_t seed = 1; seed <= 40; ++seed) {
    DirectTable table({.seed = seed});
    table.start();
    EXPECT_TRUE(table.playToTheEnd()) << "seed " << seed << ": " << table.said();
    moves += table.host().moves();
    expectAllInStep(table, "seed " + std::to_string(seed));
    EXPECT_TRUE(table.host().refusals().empty())
        << "seed " << seed << ": " << table.host().refusals().front();
    for (int d = 1; d <= table.devices(); ++d)
      EXPECT_EQ(table.player(static_cast<DeviceSeat>(d)).stalls(), 0) << "seed " << seed;
  }
  std::cout << "40 games of four people: " << moves << " moves\n";
}

// Two people and two bots, three players with one person: the bots' moves
// and rolls made by the host
TEST(HostTableTest, PeopleAndBotsPlayInStep) {
  for (std::uint64_t seed = 1; seed <= 8; ++seed) {
    const int players = seed % 2 == 0 ? 4 : 3;
    DirectTable table({.people = seed % 2 == 0 ? 2 : 1, .players = players, .seed = seed});
    table.start();
    ASSERT_TRUE(table.playToTheEnd()) << "seed " << seed;
    expectAllInStep(table, "seed " + std::to_string(seed));
    EXPECT_EQ(table.host().game()->state().players, players);
  }
}

// One whole game under the agreed rules (not a short one)
TEST(HostTableTest, AWholeGameUnderTheAgreedRules) {
  DirectTable table({.seed = 3, .shortGame = false});
  table.start();
  ASSERT_TRUE(table.playToTheEnd());
  expectAllInStep(table, "the agreed rules");
  EXPECT_GE(table.host().game()->state().winner, 0);
}

// The roll orders everyone, highest first: each device told its seat, the
// names in that order, and the dice of each round by seat
TEST(HostTableTest, TheRollOrdersEveryone) {
  DirectTable table({.people = 3, .players = 4, .seed = 5});
  table.start();
  std::vector<int> yous;
  for (int d = 1; d <= 3; ++d) {
    const SeatTable &seat = table.seat(static_cast<DeviceSeat>(d));
    ASSERT_TRUE(seat.started());
    yous.push_back(seat.you());
    EXPECT_EQ(seat.start().names[static_cast<std::size_t>(seat.you())],
              "Person " + std::to_string(d));
    EXPECT_EQ(seat.start().first, 0);
  }
  std::ranges::sort(yous);
  EXPECT_EQ(std::ranges::unique(yous).begin(), yous.end()) << "two devices in one seat";
  // The first round's dice: the highest is seat 0's (or tied with it, rolled off)
  const Start &start = table.seat(1).start();
  ASSERT_FALSE(start.orderRolls.empty());
  for (const std::uint8_t face : start.orderRolls.front())
    EXPECT_LE(face, start.orderRolls.front()[0]);
  EXPECT_EQ(table.host().playerOf(1), table.seat(1).you());
}

// A move made after the game moved on, from a seat whose move it isn't, or
// one the rules don't allow: refused to that device, which stays seated,
// and the game goes on to its end
TEST(HostTableTest, StaleAndWrongIntentsAreRefused) {
  DirectTable table({.seed = 7});
  table.start();
  table.play = false;
  // On to a person's main move (not the dice), all shown
  for (int i = 0; i < 20000 && !table.seat(1).yourMove(); ++i) {
    table.play = true;
    table.tick();
    table.play = false;
  }
  const auto devices = table.devices();
  DeviceSeat mover = 0, other = 0;
  for (int d = 1; d <= devices; ++d)
    (table.seat(static_cast<DeviceSeat>(d)).yourMove() ? mover : other) =
        static_cast<DeviceSeat>(d);
  ASSERT_NE(mover, 0);
  const std::uint32_t made = table.host().moves();
  const Action move = table.seat(mover).moves().front();
  table.sendUp(mover, Intent{.after = made - 1, .action = move});
  table.sendUp(other, Intent{.after = made, .action = move});
  table.sendUp(mover, Intent{.after = made, .action = {.kind = Action::Kind::PlaceShip, .a = -5}});
  ASSERT_EQ(table.host().refusals().size(), 3u);
  EXPECT_EQ(table.host().refusals()[0], "the game has moved on");
  EXPECT_EQ(table.host().refusals()[1], "not your move");
  EXPECT_EQ(table.host().refusals()[2], "not a move you can make");
  EXPECT_EQ(table.host().moves(), made);
  EXPECT_EQ(table.seat(mover).refusals().size(), 2u);
  EXPECT_EQ(table.seat(other).refusals().size(), 1u);
  table.play = true;
  ASSERT_TRUE(table.playToTheEnd());
  expectAllInStep(table, "after refusals");
}

// A device whose link goes on its move: the game waits (no move made, the
// others told whom for); back, it says hello, gets the game from its start
// and its whole stream, and the game goes on
TEST(HostTableTest, ADeviceAwayPausesTheGameUntilItsBack) {
  DirectTable table({.seed = 9});
  table.start();
  for (int i = 0; i < 20000 && !table.seat(3).yourMove() && !table.seat(3).yourRollWaits(); ++i)
    table.tick();
  ASSERT_TRUE(table.seat(3).yourMove() || table.seat(3).yourRollWaits());
  const std::uint32_t made = table.host().moves();
  const int player = table.seat(3).you();
  table.link(3, false);
  for (int i = 0; i < 100; ++i)
    table.tick(100ms);
  EXPECT_EQ(table.host().moves(), made) << "a move made while waiting";
  EXPECT_EQ(table.host().status().waitingFor, 1u << player);
  EXPECT_TRUE(table.seat(1).paused());
  EXPECT_EQ(table.seat(1).status().waitingFor, 1u << player);
  table.link(3, true);
  EXPECT_FALSE(table.host().paused());
  EXPECT_EQ(table.seat(3).applied(), made);
  ASSERT_TRUE(table.playToTheEnd()) << table.said();
  expectAllInStep(table, "after a device away");
}

// A roll asked for and never taken (the link gone with it on its way, or the
// game paused as it was asked) waits to be asked for again: the screens tell
// it from the one they asked for (diceSeed), or Roll never came back. It
// waits only while the host can take it
TEST(HostTableTest, ARollNeverTakenIsAskedForAgain) {
  DirectTable table({.seed = 9});
  table.start();
  DeviceSeat roller = 0;
  for (int i = 0; i < 20000 && roller == 0; ++i) {
    for (DeviceSeat d = 1; d <= 4 && roller == 0; ++d)
      if (table.seat(d).yourRollWaits())
        roller = d;
    if (roller == 0)
      table.tick();
  }
  ASSERT_NE(roller, 0);
  const DeviceSeat other = roller == 1 ? 2 : 1;
  SeatTable &seat = table.seat(roller);
  table.play = false;
  const std::uint32_t made = table.host().moves();
  const std::uint64_t first = seat.takeSnapshot().diceSeed;
  const Action roll{.kind = Action::Kind::Roll};
  // Another device away: no roll to ask for till it's back, and one asked
  // for all the same isn't taken
  table.quiet(other, true);
  table.tick();
  ASSERT_TRUE(seat.paused());
  ASSERT_TRUE(seat.screensBehind());
  EXPECT_FALSE(seat.takeSnapshot().waitingForDice);
  EXPECT_FALSE(seat.play(roll));
  table.quiet(other, false);
  table.tick();
  ASSERT_TRUE(seat.screensBehind());
  const Handheld::TableSnapshot again = seat.takeSnapshot();
  EXPECT_TRUE(again.waitingForDice);
  EXPECT_NE(again.diceSeed, first);
  // Its own link gone with the roll on its way
  EXPECT_TRUE(seat.play(roll));
  ASSERT_TRUE(seat.screensBehind());
  EXPECT_FALSE(seat.takeSnapshot().waitingForDice);
  table.link(roller, false);
  table.link(roller, true);
  EXPECT_EQ(table.host().moves(), made);
  ASSERT_TRUE(seat.screensBehind());
  const Handheld::TableSnapshot back = seat.takeSnapshot();
  EXPECT_TRUE(back.waitingForDice);
  EXPECT_NE(back.diceSeed, again.diceSeed);
  // (and taken, it's made)
  EXPECT_TRUE(seat.play(roll));
  table.deliver();
  EXPECT_EQ(table.host().moves(), made + 1);
}

// The screens of a device back in the game, told as each message comes
// (SeatTablePadd), are told only what they missed: they were told the whole
// game again, every home's pay since its start queued to show before
// anything else could
TEST(HostTableTest, ADeviceBackIsToldOnlyWhatItMissed) {
  DirectTable table({.seed = 9, .botTakesOverAfter = 1s});
  table.start();
  for (int i = 0; i < 150; ++i)
    table.tick();
  SeatTable &seat = table.seat(3);
  const std::uint32_t had = seat.applied();
  std::size_t told = 0;
  const auto tellScreens = [&] {
    if (seat.screensBehind())
      told += seat.takeSnapshot().played.size();
  };
  tellScreens();
  ASSERT_EQ(told, had);
  table.link(3, false);
  for (int i = 0; i < 300; ++i) // (a bot stands in for it, and the game goes on)
    table.tick();
  ASSERT_GT(table.host().moves(), had);
  table.tamper = [&](DeviceSeat, ToSeat &) {
    tellScreens();
    return true;
  };
  table.link(3, true);
  tellScreens();
  EXPECT_GT(seat.applied(), had);
  EXPECT_EQ(told, seat.applied());
}

// Another game sent to the same seat (its host heard again, a new table
// open) is told to the screens from its start, however far the last had got
TEST(HostTableTest, AnotherGameIsToldFromItsStart) {
  DirectTable table({.seed = 9}), other({.seed = 10});
  table.start();
  for (int i = 0; i < 150; ++i)
    table.tick();
  SeatTable &seat = table.seat(3);
  ASSERT_TRUE(seat.screensBehind());
  const std::size_t told = seat.takeSnapshot().played.size();
  other.tamper = [&](DeviceSeat to, ToSeat &message) {
    if (to == 3)
      seat.receive(message, other.now());
    return true;
  };
  other.start();
  for (int i = 0; i < 20; ++i)
    other.tick();
  ASSERT_GT(seat.applied(), 0u);
  ASSERT_LT(seat.applied(), told);
  ASSERT_TRUE(seat.screensBehind());
  EXPECT_EQ(seat.takeSnapshot().played.size(), seat.applied());
}

// A device gone quiet (still seated: out of range, say) pauses the game
// too; heard again, the game goes on, nothing to catch up
TEST(HostTableTest, AQuietDevicePausesTheGame) {
  DirectTable table({.seed = 10});
  table.start();
  for (int i = 0; i < 200; ++i)
    table.tick();
  const int player = table.seat(4).you();
  table.quiet(4, true);
  table.tick();
  const std::uint32_t made = table.host().moves();
  EXPECT_EQ(table.host().status().waitingFor, 1u << player);
  for (int i = 0; i < 50; ++i)
    table.tick(100ms);
  EXPECT_EQ(table.host().moves(), made);
  table.quiet(4, false);
  table.tick();
  EXPECT_FALSE(table.host().paused());
  ASSERT_TRUE(table.playToTheEnd());
  expectAllInStep(table, "after a quiet device");
  EXPECT_EQ(table.seat(4).catchUps(), 0);
}

// A bot stands in for a person away long enough (the host's setting), the
// game going on; the person back, the seat is theirs again
TEST(HostTableTest, ABotStandsInForAPersonAwayAWhile) {
  DirectTable table({.seed = 11, .botTakesOverAfter = 2s});
  table.start();
  for (int i = 0; i < 300; ++i)
    table.tick();
  const int player = table.seat(2).you();
  table.link(2, false);
  table.tick(10ms); // (seen to be away)
  table.tick(1s);
  EXPECT_TRUE(table.host().paused());
  table.tick(1100ms);
  EXPECT_FALSE(table.host().paused());
  EXPECT_EQ(table.host().status().botsFor, 1u << player);
  const std::uint32_t before = table.host().moves();
  for (int i = 0; i < 2000; ++i)
    table.tick();
  EXPECT_GT(table.host().moves(), before + 20) << "the game didn't go on";
  table.link(2, true);
  EXPECT_EQ(table.host().status().botsFor, 0u);
  EXPECT_EQ(table.host().game()->settings().seats[static_cast<std::size_t>(player)],
            Handheld::Seat::Remote);
  ASSERT_TRUE(table.playToTheEnd());
  expectAllInStep(table, "after a bot stood in");
}

// The host's bots wait for every device to have shown the last move, a few
// seconds at most
TEST(HostTableTest, TheBotsWaitForTheScreens) {
  DirectTable table({.people = 1, .players = 4, .seed = 2, .showFor = 500ms, .paceCap = 3000ms});
  table.play = false;
  table.start();
  table.tick(10ms);
  const std::uint32_t first = table.host().moves();
  // (the dealer's draws went at once; a bot's move waits)
  table.tick(200ms);
  const std::uint32_t waiting = table.host().moves();
  table.tick(400ms);
  EXPECT_GT(table.host().moves(), waiting) << "no move once shown";
  EXPECT_GE(waiting, first);

  // A device that never shows: the host waits no longer than its cap
  DirectTable slow({.people = 1, .players = 4, .seed = 2, .showFor = 1h, .paceCap = 2000ms});
  slow.play = false;
  slow.start();
  slow.tick(10ms);
  const std::uint32_t at = slow.host().moves();
  slow.tick(1500ms);
  EXPECT_EQ(slow.host().moves(), at);
  slow.tick(600ms);
  EXPECT_GT(slow.host().moves(), at);
}

// A move whose checksum doesn't match the device's view: it asks for its
// whole stream, replays it, and is in step again
TEST(HostTableTest, ACheckSumOutOfStepIsCaughtUp) {
  DirectTable table({.seed = 8});
  int tampered = 0;
  table.tamper = [&](DeviceSeat to, ToSeat &message) {
    if (Move *move = std::get_if<Move>(&message); move && to == 2 && move->number == 40) {
      move->checksum ^= 1;
      ++tampered;
    }
    return true;
  };
  table.start();
  ASSERT_TRUE(table.playToTheEnd());
  EXPECT_EQ(tampered, 1);
  EXPECT_EQ(table.seat(2).mismatches(), 1);
  EXPECT_EQ(table.seat(2).catchUps(), 1);
  EXPECT_EQ(publicChecksum(table.seat(2).view()), publicChecksum(table.host().game()->state()));
  EXPECT_EQ(table.seat(2).logAgrees(), std::optional<bool>(true));
}

// The host gone: after a while the game's over for each device, its stream kept
TEST(HostTableTest, TheHostLeavingEndsTheGame) {
  DirectTable table({.seed = 6});
  table.start();
  for (int i = 0; i < 200; ++i)
    table.tick();
  const std::uint32_t made = table.seat(2).applied();
  ASSERT_GT(made, 0u);
  table.seat(2).linked(false, table.now());
  table.seat(2).advance(table.now() + 4s);
  EXPECT_EQ(table.seat(2).end(), SeatTable::End::Playing);
  table.seat(2).advance(table.now() + 6s);
  EXPECT_EQ(table.seat(2).end(), SeatTable::End::HostLeft);
  EXPECT_EQ(table.seat(2).stream().size(), made);
  EXPECT_FALSE(table.seat(2).yourMove());
}

// A device on another rules version isn't seated, and is told why
TEST(HostTableTest, AnotherRulesVersionIsRefused) {
  std::vector<std::pair<DeviceSeat, ToSeat>> sent;
  HostTable host({}, [&](DeviceSeat to, const ToSeat &m) { sent.emplace_back(to, m); });
  const auto now = Clock::now();
  host.hello(2, {.rulesVersion = Game::kRulesVersion + 1, .name = "Vega"}, now);
  host.hello(3, {.rulesVersion = Game::kRulesVersion, .name = "Lyra"}, now);
  ASSERT_EQ(sent.size(), 2u); // (Vega refused; Lyra told the lobby)
  EXPECT_EQ(sent[0].first, 2);
  EXPECT_EQ(std::get<NotSeated>(sent[0].second).why, *versionMismatch(Game::kRulesVersion + 1));
  EXPECT_EQ(sent[1].first, 3);
  EXPECT_EQ(std::get<LobbyState>(sent[1].second).people, std::vector<std::string>{"Lyra"});
  EXPECT_EQ(host.waiting(), 1);
}
