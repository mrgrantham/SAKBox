// The host's table and the seats' joined directly, no network: messages
// queued and handed on in order, on a clock of the test's own. Whole games
// of people (the scripted player on each seat's touch panel) and bots over
// many seeds, every seat's view in step with the host's after every move,
// none of them sent another's card, and the host's log at the end replaying
// to the same result; intents refused (stale, not theirs, not allowed)
// without the game stopping; the order roll; a device away pausing the
// game and catching up when it's back; a bot standing in after a while;
// an app opened again let into its own seat, by its token or its person's
// name, and nobody else let in; a device whose person joined from another
// told so; the bots waiting for the seats' screens; a checksum out of step
// caught up; the host gone; another rules version refused.
#include "ScriptedSeat.hpp"

#include <CosmicHex/NetPlay/HostTable.hpp>
#include <CosmicHex/NetPlay/SeatTable.hpp>
#include <CosmicHex/Views.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <deque>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <utility>
#include <variant>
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
          if (to == 0)
            ++toEveryone;
          else if (linked_[to])
            down_.emplace_back(to, m);
        }) {
    for (int person = 1; person <= options.people; ++person) {
      const auto device = static_cast<DeviceSeat>(person);
      open(device, "Person " + std::to_string(person));
      linked_[device] = true;
    }
  }

  // An app opened (again) on the device in a seat, by name: it knows nothing
  // of any game before. `screens`: it has them, and they say when they're in
  // the game (SeatSettings)
  // ("token": what the app kept of a game it was in, if it has)
  void open(DeviceSeat device, const std::string &name, bool screens = false,
            std::uint64_t token = 0) {
    while (seats_.size() < device) {
      seats_.push_back(nullptr);
      players_.push_back(nullptr);
    }
    seats_[device - 1u] =
        std::make_unique<SeatTable>(SeatSettings{.name = name,
                                                 .rulesVersion = Game::kRulesVersion,
                                                 .showFor = options_.showFor,
                                                 .screens = screens,
                                                 .token = token,
                                                 .hostGoneAfter = 5s},
                                    [this, device](const ToHost &m) {
                                      if (linked_[device])
                                        up_.emplace_back(device, m);
                                    });
    players_[device - 1u] = std::make_unique<ScriptedSeat>(options_.seed * 10 + device);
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
  // Messages the host sent to no seat: the bridge sends those to every device
  int toEveryone = 0;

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
  // Ticks until a person's roll, or their move, waits for them: whose device's
  // (0: none came)
  DeviceSeat untilARollWaits() {
    return untilOne([](const SeatTable &table) { return table.yourRollWaits(); });
  }
  DeviceSeat untilAMoveWaits() {
    return untilOne([](const SeatTable &table) { return table.yourMove(); });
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
  DeviceSeat untilOne(bool (*is)(const SeatTable &table)) {
    for (int i = 0; i < 20000; ++i) {
      for (int d = 1; d <= devices(); ++d)
        if (is(seat(static_cast<DeviceSeat>(d))))
          return static_cast<DeviceSeat>(d);
      tick();
    }
    return 0;
  }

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

// All a seat's screens have still to be told, as its padd tells them, and how
// many moves they come to
std::vector<Handheld::TableSnapshot> toldTo(SeatTable &seat) {
  std::vector<Handheld::TableSnapshot> told;
  while (seat.screensBehind())
    told.push_back(seat.takeSnapshot());
  return told;
}
std::size_t movesIn(const std::vector<Handheld::TableSnapshot> &told) {
  std::size_t moves = 0;
  for (const Handheld::TableSnapshot &snapshot : told)
    moves += snapshot.played.size();
  return moves;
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

// A roll asked for and lost with the link waits to be asked for again: the
// screens tell it from the one they asked for (diceSeed), or Roll never came
// back. It waits only while the host can take it
TEST(HostTableTest, ARollLostWithItsLinkIsAskedForAgain) {
  DirectTable table({.seed = 9});
  table.start();
  const DeviceSeat roller = table.untilARollWaits();
  ASSERT_NE(roller, 0);
  SeatTable &seat = table.seat(roller);
  table.play = false;
  const std::uint32_t made = table.host().moves();
  const std::uint64_t first = toldTo(seat).back().diceSeed;
  const Action roll{.kind = Action::Kind::Roll};
  EXPECT_TRUE(seat.play(roll));
  ASSERT_TRUE(seat.screensBehind());
  EXPECT_FALSE(toldTo(seat).back().waitingForDice);
  table.link(roller, false);
  table.link(roller, true);
  EXPECT_EQ(table.host().moves(), made);
  ASSERT_TRUE(seat.screensBehind());
  const Handheld::TableSnapshot back = toldTo(seat).back();
  EXPECT_TRUE(back.waitingForDice);
  EXPECT_NE(back.diceSeed, first);
  // (and taken, it's made)
  EXPECT_TRUE(seat.play(roll));
  table.deliver();
  EXPECT_EQ(table.host().moves(), made + 1);
}

// The game waits for someone away, on another's turn: their screens are told
// for whom, and the turn stays theirs, its roll or its move still to choose.
// Chosen meanwhile, it's never lost: the host makes it once the game goes on
// (it was refused, and what they'd chosen gone from their screens)
TEST(HostTableTest, AMoveMadeWhileTheGameWaitsIsMadeOnceItGoesOn) {
  for (const bool rolls : {true, false}) {
    DirectTable table({.seed = 9});
    table.start();
    const DeviceSeat mover = rolls ? table.untilARollWaits() : table.untilAMoveWaits();
    ASSERT_NE(mover, 0);
    const DeviceSeat other = mover == 1 ? 2 : 1;
    SeatTable &seat = table.seat(mover);
    table.play = false;
    const std::uint32_t made = table.host().moves();
    const Handheld::TableSnapshot before = toldTo(seat).back();
    EXPECT_EQ(before.waitingFor, 0);
    table.quiet(other, true);
    table.tick();
    ASSERT_TRUE(seat.screensBehind());
    const Handheld::TableSnapshot waiting = toldTo(seat).back();
    EXPECT_EQ(waiting.waitingFor, 1u << table.seat(other).you());
    EXPECT_EQ(waiting.waitingForDice, rolls);
    EXPECT_EQ(waiting.diceSeed, before.diceSeed);
    EXPECT_EQ(waiting.yourMove, !rolls);
    EXPECT_EQ(waiting.moves, before.moves);
    // Theirs is sent, and kept
    const Action move = rolls ? Action{.kind = Action::Kind::Roll} : waiting.moves.front();
    EXPECT_TRUE(seat.play(move));
    EXPECT_FALSE(seat.play(move)); // (once)
    for (int i = 0; i < 20; ++i)
      table.tick();
    EXPECT_EQ(table.host().moves(), made);
    EXPECT_TRUE(table.host().refusals().empty());
    table.quiet(other, false);
    table.tick();
    EXPECT_GT(table.host().moves(), made);
    EXPECT_EQ(table.host().game()->played()[made].action.kind, move.kind);
    EXPECT_EQ(table.host().game()->played()[made].player, seat.you());
    EXPECT_TRUE(table.host().refusals().empty());
    EXPECT_EQ(toldTo(seat).back().waitingFor, 0);
    table.play = true;
    ASSERT_TRUE(table.playToTheEnd()) << table.said();
    expectAllInStep(table, "after a move kept");
  }
}

// ...and only its player's, for the game as it is: another's is refused at
// once; and lost with their own link meanwhile, it's theirs to make again
TEST(HostTableTest, AMoveKeptIsItsPlayersOwn) {
  DirectTable table({.seed = 9});
  table.start();
  const DeviceSeat roller = table.untilARollWaits();
  ASSERT_NE(roller, 0);
  const DeviceSeat away = roller == 1 ? 2 : 1;
  const DeviceSeat other = roller <= 2 ? 3 : 2;
  table.play = false;
  table.quiet(away, true);
  table.tick();
  const std::uint32_t made = table.host().moves();
  const Action roll{.kind = Action::Kind::Roll};
  EXPECT_TRUE(table.seat(roller).play(roll));
  table.deliver();
  table.sendUp(other, Intent{.after = made, .action = roll});
  table.sendUp(roller, Intent{.after = made - 1, .action = roll});
  EXPECT_EQ(table.host().refusals(),
            (std::vector<std::string>{"not your move", "the game has moved on"}));
  table.link(roller, false);
  table.link(roller, true);
  table.quiet(away, false);
  table.tick();
  EXPECT_FALSE(table.host().paused());
  EXPECT_EQ(table.host().moves(), made);
  EXPECT_TRUE(toldTo(table.seat(roller)).back().waitingForDice);
  EXPECT_TRUE(table.seat(roller).play(roll));
  table.deliver();
  EXPECT_EQ(table.host().moves(), made + 1);
}

// ...and goes with them: their device gone from the bridge and its seat there
// given to someone else back, a bot playing for them, there's nobody to refuse
// it to (it was refused to every device)
TEST(HostTableTest, AMoveKeptGoesWithItsPlayer) {
  DirectTable table({.people = 3, .players = 3, .seed = 9, .botTakesOverAfter = 1s});
  table.start();
  const DeviceSeat mover = table.untilAMoveWaits();
  ASSERT_NE(mover, 0);
  const DeviceSeat away = mover == 3 ? 2 : 3;
  table.play = false;
  const int player = table.seat(mover).you();
  table.quiet(away, true);
  table.tick();
  EXPECT_TRUE(table.seat(mover).play(table.seat(mover).moves().front()));
  table.deliver();
  table.link(mover, false);
  table.tick();
  table.open(mover, "Person " + std::to_string(away));
  table.link(mover, true);
  ASSERT_NE(table.host().playerOf(mover), player);
  table.tick(2s);
  EXPECT_EQ(table.host().status().botsFor, 1u << player);
  EXPECT_TRUE(table.host().refusals().empty()) << table.host().refusals().front();
  EXPECT_EQ(table.toEveryone, 0);
}

// The screens are told whom a bot plays for, and how long the game waits
// before one does (the lobby's choice), but never that it waits for their own
// player: a device back hears so for a moment, of itself. An app opened again
// is told all the same, though it never saw the lobby
TEST(HostTableTest, TheScreensAreToldWhomItWaitsFor) {
  DirectTable table({.people = 3, .players = 4, .seed = 6});
  for (DeviceSeat d = 1; d <= 3; ++d)
    table.seat(d).linked(true, table.now());
  table.deliver();
  ASSERT_TRUE(table.host().choose({.players = 4, .board = "", .botAfterSeconds = 30}));
  table.deliver();
  ASSERT_TRUE(table.host().start(table.now()));
  table.deliver();
  table.tick();
  const auto bit = [&](DeviceSeat d) { return 1u << table.seat(d).you(); };
  table.quiet(2, true);
  table.quiet(3, true);
  table.tick();
  const Handheld::TableSnapshot one = table.seat(1).snapshot();
  EXPECT_EQ(one.waitingFor, bit(2) | bit(3));
  EXPECT_EQ(one.botsFor, 0);
  EXPECT_EQ(one.botAfterSeconds, 30);
  EXPECT_EQ(table.seat(2).snapshot().waitingFor, bit(3));
  table.quiet(3, false);
  table.tick(31s);
  EXPECT_EQ(table.seat(1).snapshot().waitingFor, 0);
  EXPECT_EQ(table.seat(1).snapshot().botsFor, bit(2));
  table.link(3, false);
  table.tick();
  table.open(3, "Person 3");
  table.link(3, true);
  EXPECT_EQ(table.seat(3).snapshot().botsFor, bit(2));
  EXPECT_EQ(table.seat(3).snapshot().botAfterSeconds, 30);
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
  const auto tellScreens = [&] { told += movesIn(toldTo(seat)); };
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

// What a device back in the game missed is told as it was just before the last
// roll it missed, then that roll, then what came after it: its number can be
// shown before anything tells it, and nothing on the way asks its person for
// what's been made since
TEST(HostTableTest, TheLastRollMissedIsToldByItself) {
  int rolls = 0, goneOn = 0;
  for (int away = 10; away <= 200; away += 10) {
    DirectTable table({.seed = 9, .botTakesOverAfter = 1s});
    table.start();
    for (int i = 0; i < 60; ++i)
      table.tick();
    SeatTable &seat = table.seat(3);
    toldTo(seat);
    const std::size_t had = seat.applied();
    table.link(3, false);
    for (int i = 0; i < away; ++i)
      table.tick();
    table.link(3, true);
    const std::vector<Handheld::TableGame::Played> missed(
        seat.played().begin() + static_cast<std::ptrdiff_t>(had), seat.played().end());
    const auto isRoll = [](const Handheld::TableGame::Played &move) {
      return move.action.kind == Action::Kind::Roll;
    };
    const auto last = std::ranges::find_last_if(missed, isRoll).begin();
    const std::vector<Handheld::TableSnapshot> told = toldTo(seat);
    ASSERT_FALSE(told.empty()) << away;
    EXPECT_EQ(told.back().state, seat.view()) << away;
    EXPECT_EQ(movesIn(told), missed.size()) << away;
    if (last == missed.end() || last == missed.begin()) {
      EXPECT_EQ(told.size(), 1u) << away;
      continue;
    }
    ++rolls;
    const bool more = last + 1 != missed.end();
    goneOn += more ? 1 : 0;
    ASSERT_EQ(told.size(), more ? 3u : 2u) << away;
    const auto same = [](const Handheld::TableSnapshot &one, auto from, auto to) {
      constexpr auto kAction = &Handheld::TableGame::Played::action;
      return std::ranges::equal(one.played, std::ranges::subrange(from, to), {}, kAction, kAction);
    };
    EXPECT_TRUE(same(told[0], missed.begin(), last)) << away;
    EXPECT_TRUE(same(told[1], last, last + 1)) << away;
    if (more) {
      EXPECT_TRUE(same(told[2], last + 1, missed.end())) << away;
    }
    EXPECT_EQ(told[0].state.phase, Phase::RollDraw) << away;
    EXPECT_NE(told[1].state.phase, Phase::RollDraw) << away;
    for (std::size_t i = 0; i + 1 < told.size(); ++i) {
      EXPECT_LE(told[i].turnsEnded, told[i + 1].turnsEnded) << away;
      EXPECT_FALSE(told[i].yourMove || told[i].waitingForDice) << away;
      EXPECT_TRUE(told[i].moves.empty()) << away;
    }
  }
  EXPECT_GE(rolls, 8);
  EXPECT_GE(goneOn, 6);
}

// An app closed and opened again, joining its game (a new seat, which knows
// nothing of the game so far): its screens are told the game as it is once
// it's all here, none of the moves before as just made, and every one after
TEST(HostTableTest, AnAppOpenedAgainIsToldTheGameAsItIs) {
  DirectTable table({.seed = 9, .botTakesOverAfter = 1s});
  table.start();
  for (int i = 0; i < 60; ++i)
    table.tick();
  const int player = table.seat(3).you();
  table.link(3, false);
  for (int i = 0; i < 150; ++i)
    table.tick();
  table.open(3, "Person 3");
  const std::uint32_t moves = table.host().moves();
  std::vector<Handheld::TableSnapshot> told;
  const auto tellScreens = [&] {
    while (table.seat(3).screensBehind())
      told.push_back(table.seat(3).takeSnapshot());
  };
  table.tamper = [&](DeviceSeat, ToSeat &) { // (as each message comes: SeatTablePadd)
    tellScreens();
    EXPECT_EQ(table.seat(3).started(), !told.empty()); // (not till it's all here)
    return true;
  };
  table.link(3, true);
  tellScreens();
  ASSERT_FALSE(told.empty());
  EXPECT_TRUE(told.front().underWay);
  EXPECT_TRUE(told.front().played.empty()) << told.front().played.size() << " moves told as new";
  EXPECT_EQ(told.front().viewer, player);
  EXPECT_EQ(told.front().state.round, table.host().game()->state().round);
  EXPECT_EQ(told.front().turnsEnded, table.seat(3).snapshot().turnsEnded);
  EXPECT_GE(table.seat(3).applied(), moves);
  for (int i = 0; i < 40; ++i) {
    table.tick();
    tellScreens();
  }
  ASSERT_GT(table.host().moves(), moves + 10);
  std::size_t since = 0;
  for (const Handheld::TableSnapshot &snapshot : told)
    since += snapshot.played.size();
  EXPECT_EQ(moves + since, table.seat(3).applied());
  table.tamper = nullptr;
  ASSERT_TRUE(table.playToTheEnd()) << table.said();
  expectAllInStep(table, "after an app opened again");
}

// A person's back once their screens are in the game, not their device alone:
// till then a bot goes on playing for them, or the game waits (one whose
// screens never got there stopped the game for everyone, its bot stood down)
TEST(HostTableTest, APersonIsBackOnceTheirScreensAre) {
  for (const bool bot : {true, false}) {
    DirectTable table(
        {.seed = 11,
         .botTakesOverAfter = bot ? std::optional<std::chrono::milliseconds>(1s) : std::nullopt});
    table.start();
    for (int i = 0; i < 60; ++i)
      table.tick();
    const int player = table.seat(2).you();
    const auto bit = static_cast<std::uint8_t>(1u << player);
    table.link(2, false);
    for (int i = 0; i < 120; ++i)
      table.tick();
    ASSERT_EQ(table.host().status(),
              (bot ? Status{.waitingFor = 0, .botsFor = bit} : Status{.waitingFor = bit}));
    table.open(2, "Person 2", true);
    table.link(2, true);
    const std::uint32_t moves = table.host().moves();
    for (int i = 0; i < 200; ++i)
      table.tick();
    if (bot) {
      EXPECT_GT(table.host().moves(), moves + 20) << "the game didn't go on";
      EXPECT_EQ(table.host().status().botsFor, bit);
    } else {
      EXPECT_EQ(table.host().status().waitingFor, bit);
    }
    // (nor is it theirs to move while a bot plays for them)
    EXPECT_FALSE(table.seat(2).yourMove() || table.seat(2).yourRollWaits());
    EXPECT_EQ(table.seat(2).applied(), table.host().moves());
    table.seat(2).holdShown(false, table.now()); // (the board down, and looked at)
    table.deliver();
    EXPECT_EQ(table.host().status(), Status{}) << bot;
    EXPECT_EQ(table.host().game()->settings().seats[static_cast<std::size_t>(player)],
              Handheld::Seat::Remote);
    ASSERT_TRUE(table.playToTheEnd()) << table.said();
    expectAllInStep(table, "after its screens were back");
  }
}

// ...nor by their link going and coming as the game's told them, the last of
// it not here: their screens have yet to open on it
TEST(HostTableTest, ALinkLostAsTheGameComesDoesntCountThemBack) {
  DirectTable table({.seed = 11});
  table.start();
  for (int i = 0; i < 60; ++i)
    table.tick();
  const auto bit = 1u << table.seat(2).you();
  table.link(2, false);
  table.tick();
  table.open(2, "Person 2", true);
  table.tamper = [](DeviceSeat to, ToSeat &message) {
    return to != 2 || !std::holds_alternative<Status>(message);
  };
  table.link(2, true);
  ASSERT_FALSE(table.seat(2).started());
  table.tamper = nullptr;
  table.link(2, false);
  table.link(2, true);
  ASSERT_TRUE(table.seat(2).started());
  table.tick();
  EXPECT_EQ(table.host().status().waitingFor, bit) << "counted back, its screens not in it";
  table.seat(2).holdShown(false, table.now());
  table.deliver();
  EXPECT_FALSE(table.host().paused());
}

// A device back with its app still in the game is back at once, whatever its
// screens are showing (a menu left open doesn't keep the others waiting)
TEST(HostTableTest, ADeviceBackIsBackWhateverItsScreensShow) {
  DirectTable table({.seed = 11});
  table.start();
  for (int i = 0; i < 60; ++i)
    table.tick();
  table.seat(2).holdShown(true, table.now());
  table.link(2, false);
  table.tick();
  ASSERT_TRUE(table.host().paused());
  table.link(2, true);
  EXPECT_FALSE(table.host().paused());
}

// Two people away, the bridge gives the first back whichever seat is free: the
// app is its person's by the name it says, never the other's (whose cards it
// would show); and the other's, back in the seat that's left, is theirs
TEST(HostTableTest, AnAppOpenedAgainIsItsOwnPersons) {
  DirectTable table({.seed = 13});
  table.open(2, "Ada");
  table.open(3, "Lee");
  table.open(4, "Ada"); // (told apart in the lobby: "Ada 2")
  table.start();
  for (int i = 0; i < 60; ++i)
    table.tick();
  const int lee = table.seat(3).you(), secondAda = table.seat(4).you();
  ASSERT_EQ(table.seat(4).start().names[static_cast<std::size_t>(secondAda)], "Ada 2");
  table.link(3, false);
  table.link(4, false);
  table.tick();
  table.open(3, "Ada");
  table.open(4, "Lee");
  table.link(3, true);
  EXPECT_EQ(table.host().playerOf(3), secondAda);
  EXPECT_EQ(table.seat(3).you(), secondAda);
  EXPECT_TRUE(table.host().paused());
  table.link(4, true);
  EXPECT_EQ(table.host().playerOf(4), lee);
  EXPECT_EQ(table.seat(4).you(), lee);
  EXPECT_FALSE(table.host().paused());
  ASSERT_TRUE(table.playToTheEnd()) << table.said();
  expectAllInStep(table, "after two apps opened again");
}

// Two of the same name, told apart in the lobby ("Ada" and "Ada 2"), both
// away: whichever says "Ada" first gets the seat that's exactly hers, though
// the bridge gave her the other's
TEST(HostTableTest, ANameExactlyTheirsComesFirst) {
  DirectTable table({.people = 3, .players = 3, .seed = 13});
  table.open(2, "Ada");
  table.open(3, "Ada");
  table.start();
  for (int i = 0; i < 60; ++i)
    table.tick();
  const int ada = table.seat(2).you(), second = table.seat(3).you();
  table.link(2, false);
  table.link(3, false);
  table.tick();
  table.open(2, "nobody"); // (no apps till they're opened)
  table.open(3, "Ada");
  table.link(3, true);
  EXPECT_EQ(table.host().playerOf(3), ada);
  table.open(2, "Ada");
  table.link(2, true);
  EXPECT_EQ(table.host().playerOf(2), second);
  EXPECT_FALSE(table.host().paused());
}

// An app opened again that kept its token (Start::token) gets its own seat,
// whatever its person's called now, whichever seat the bridge gives it, and
// though its old link isn't seen to be gone; and two of the same name each
// theirs. No device is told another's token
TEST(HostTableTest, ATokenKeptIsItsOwnSeat) {
  DirectTable table({.people = 4, .players = 4, .seed = 13});
  table.open(2, "Ada");
  table.open(3, "Ada");
  table.open(4, "Bo");
  std::map<std::uint64_t, std::set<DeviceSeat>> tokens;
  table.tamper = [&](DeviceSeat to, ToSeat &message) {
    if (const Start *start = std::get_if<Start>(&message))
      tokens[start->token].insert(to);
    return true;
  };
  table.start();
  EXPECT_EQ(tokens.size(), 4u);
  for (const auto &[token, devices] : tokens) {
    EXPECT_NE(token, 0u);
    EXPECT_EQ(devices.size(), 1u);
  }
  table.tamper = nullptr;
  for (int i = 0; i < 60; ++i)
    table.tick();
  const auto kept = [&](DeviceSeat d) { return table.seat(d).start().token; };
  const int first = table.seat(2).you(), second = table.seat(3).you(), bo = table.seat(4).you();
  const std::uint64_t firsts = kept(2), seconds = kept(3), bos = kept(4);
  table.link(2, false);
  table.link(3, false);
  table.tick();
  table.open(2, "Ada", false, seconds);
  table.open(3, "Ada", false, firsts);
  table.link(2, true);
  EXPECT_EQ(table.host().playerOf(2), second);
  table.link(3, true);
  EXPECT_EQ(table.host().playerOf(3), first);
  EXPECT_FALSE(table.host().paused());
  // (Bo's app closed and opened at once, his name changed)
  table.open(5, "Zed", false, bos);
  table.link(5, true);
  EXPECT_EQ(table.seat(5).end(), SeatTable::End::Playing) << table.seat(5).why();
  EXPECT_EQ(table.host().playerOf(5), bo);
  EXPECT_EQ(table.seat(4).why(), "you joined from another device");
  table.link(4, false);
  // (another game's token is none: by name, as ever)
  table.link(2, false);
  table.tick();
  table.open(2, "Ada", false, 12345);
  table.link(2, true);
  EXPECT_EQ(table.host().playerOf(2), second);
  ASSERT_TRUE(table.playToTheEnd()) << table.said();
  for (const DeviceSeat d : {DeviceSeat{2}, DeviceSeat{3}, DeviceSeat{5}}) {
    EXPECT_EQ(table.seat(d).applied(), table.host().moves());
    EXPECT_EQ(table.seat(d).mismatches(), 0);
  }
}

// A device back by itself after its bridge seat went to another keeps the
// game its screens have, and is told only what it missed, though its token's
// a new one (someone had joined as them meanwhile, and gone)
TEST(HostTableTest, BackAfterAnotherDeviceItsToldOnlyWhatItMissed) {
  DirectTable table({.people = 3, .players = 3, .seed = 9});
  table.start();
  for (int i = 0; i < 60; ++i)
    table.tick();
  SeatTable &seat = table.seat(2);
  const std::size_t had = movesIn(toldTo(seat));
  ASSERT_GT(had, 0u);
  ASSERT_EQ(had, seat.applied());
  table.link(2, false);
  table.tick();
  table.open(4, "Person 2");
  table.link(4, true);
  for (int i = 0; i < 40; ++i)
    table.tick();
  table.link(4, false);
  table.tick();
  const std::uint64_t before = seat.start().token;
  table.link(2, true);
  ASSERT_EQ(seat.end(), SeatTable::End::Playing) << seat.why();
  EXPECT_NE(seat.start().token, before);
  ASSERT_TRUE(seat.screensBehind());
  EXPECT_EQ(movesIn(toldTo(seat)), seat.applied() - had);
}

// A device that went without a goodbye (its power gone) stays seated at the
// bridge a while, quiet: its app opened again gets another seat there, and is
// let into the game all the same
TEST(HostTableTest, AnAppOpenedAgainWhileItsOldLinkIsQuietIsLetIn) {
  DirectTable table({.seed = 13});
  table.start();
  for (int i = 0; i < 60; ++i)
    table.tick();
  const int player = table.seat(3).you();
  table.quiet(3, true);
  table.tick();
  ASSERT_TRUE(table.host().paused());
  table.open(5, "Person 3");
  table.link(5, true);
  EXPECT_EQ(table.seat(5).end(), SeatTable::End::Playing) << table.seat(5).why();
  EXPECT_EQ(table.host().playerOf(5), player);
  EXPECT_FALSE(table.host().paused());
  // (but nobody whose name isn't missing)
  table.open(6, "Person 2");
  table.link(6, true);
  EXPECT_EQ(table.seat(6).end(), SeatTable::End::NotSeated);
  EXPECT_EQ(table.host().playerOf(6), -1);
}

// A name nobody away has, in a game that's going on: refused, and told whose
// name would be let in, whichever seat at the bridge it's given (the lowest
// free: the one of whoever's away) and whether the host has seen them gone
// yet. It was given their cards and their turns, and they, back, were told the
// game had started
TEST(HostTableTest, AStrangerIsntGivenSomeonesSeat) {
  for (const bool seenGone : {false, true}) {
    DirectTable table({.people = 3, .players = 3, .seed = 9});
    table.start();
    for (int i = 0; i < 60; ++i)
      table.tick();
    const int player = table.seat(2).you();
    table.link(2, false);
    if (seenGone)
      table.tick();
    table.open(2, "Zoe");
    table.link(2, true);
    EXPECT_EQ(table.seat(2).end(), SeatTable::End::NotSeated) << seenGone;
    EXPECT_EQ(table.seat(2).why(), "the game has started. If you're Person 2, join with that name");
    EXPECT_FALSE(table.seat(2).started());
    EXPECT_EQ(table.host().playerOf(2), -1);
    // (nor does she count as them, or hear any more)
    int toZoe = 0;
    table.tamper = [&](DeviceSeat to, ToSeat &) {
      toZoe += to == 2 ? 1 : 0;
      return true;
    };
    const std::uint32_t made = table.host().moves();
    for (int i = 0; i < 40; ++i)
      table.tick();
    EXPECT_EQ(table.host().status().waitingFor, 1u << player);
    EXPECT_EQ(table.host().moves(), made);
    EXPECT_EQ(toZoe, 0);
    // They're let in still, at another seat
    table.open(4, "Person 2");
    table.link(4, true);
    EXPECT_EQ(table.seat(4).end(), SeatTable::End::Playing) << table.seat(4).why();
    EXPECT_EQ(table.host().playerOf(4), player);
    EXPECT_FALSE(table.host().paused());
    table.link(2, false);
    ASSERT_TRUE(table.playToTheEnd()) << table.said();
    EXPECT_EQ(table.seat(4).applied(), table.host().moves());
    EXPECT_EQ(table.seat(4).mismatches(), 0);
  }
}

// ...every name that would be let in, and none when nobody's away
TEST(HostTableTest, AStrangerIsToldEveryNameThatsAway) {
  DirectTable table({.people = 4, .players = 4, .seed = 9});
  table.open(2, "Ada");
  table.open(3, "Bo");
  table.open(4, "Cy");
  table.start();
  const auto whyZoeIsnt = [&] {
    table.open(5, "Zoe");
    table.link(5, true);
    const std::string why = table.seat(5).why();
    table.link(5, false);
    table.tick();
    return why;
  };
  EXPECT_EQ(whyZoeIsnt(), "the game has started");
  for (const DeviceSeat d : {DeviceSeat{2}, DeviceSeat{3}, DeviceSeat{4}})
    table.quiet(d, true);
  table.tick();
  std::vector<std::string> names; // (in the seats' order)
  for (const std::string &name : table.seat(1).start().names)
    if (name == "Ada" || name == "Bo" || name == "Cy")
      names.push_back(name);
  ASSERT_EQ(names.size(), 3u);
  EXPECT_EQ(whyZoeIsnt(), "the game has started. If you're " + names[0] + ", " + names[1] + " or " +
                              names[2] + ", join with that name");
}

// Someone whose place in the game is taken from another device (the first
// gone quiet: its lid shut, say) is told so on the first as it's heard again,
// or as it's linked again; and that one takes nothing back by itself, the
// other away too (it was left on its board for good, nothing on it alive)
TEST(HostTableTest, TheDeviceTheyLeftIsToldTheyJoinedFromAnother) {
  for (const bool linkLost : {false, true}) {
    DirectTable table({.people = 3, .players = 3, .seed = 9});
    table.start();
    for (int i = 0; i < 60; ++i)
      table.tick();
    const int player = table.seat(2).you();
    if (linkLost)
      table.link(2, false);
    else
      table.quiet(2, true);
    table.tick();
    table.open(4, "Person 2");
    table.link(4, true);
    ASSERT_EQ(table.host().playerOf(4), player) << table.seat(4).why();
    if (linkLost)
      table.link(2, true);
    else
      table.quiet(2, false);
    table.tick();
    EXPECT_EQ(table.seat(2).end(), SeatTable::End::NotSeated) << linkLost;
    EXPECT_EQ(table.seat(2).why(), "you joined from another device");
    EXPECT_FALSE(table.host().paused());
    // (the first linked again while the other's away)
    table.link(4, false);
    table.tick();
    table.link(2, false);
    table.link(2, true);
    table.tick();
    EXPECT_EQ(table.host().status().waitingFor, 1u << player);
    table.link(4, true);
    EXPECT_EQ(table.host().playerOf(4), player);
    EXPECT_EQ(table.seat(4).end(), SeatTable::End::Playing) << table.seat(4).why();
    table.link(2, false);
    ASSERT_TRUE(table.playToTheEnd()) << table.said();
    EXPECT_EQ(table.seat(4).mismatches(), 0);
  }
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
  const std::size_t told = movesIn(toldTo(seat));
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
  EXPECT_EQ(movesIn(toldTo(seat)), seat.applied());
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

// ...and its screens, told as each message comes, never show the board that
// was wrong: told it, and it another player's move, they kept it until the
// next, as nothing they're told had changed once it was put right
TEST(HostTableTest, ABoardOutOfStepIsNeverShown) {
  DirectTable table({.seed = 8});
  std::uint32_t wrongAt = 0;
  std::optional<Handheld::TableSnapshot> told;
  const auto tellScreens = [&] {
    while (table.seat(2).screensBehind())
      told = table.seat(2).takeSnapshot();
  };
  table.tamper = [&](DeviceSeat to, ToSeat &message) {
    if (to != 2)
      return true;
    tellScreens();
    // (another's roll, heard wrong: other homes paid)
    Move *move = std::get_if<Move>(&message);
    if (move && !wrongAt && move->number > 40 && move->action.kind == Action::Kind::Roll &&
        table.seat(2).view().turn != table.seat(2).you()) {
      move->action.a = move->action.a % 6 + 1;
      wrongAt = move->number;
      table.play = false;
    }
    return true;
  };
  table.start();
  for (int i = 0; i < 400 && !wrongAt; ++i)
    table.tick();
  ASSERT_GT(wrongAt, 0u);
  tellScreens();
  table.tick(100ms);
  tellScreens();
  EXPECT_EQ(table.seat(2).catchUps(), 1);
  ASSERT_EQ(table.seat(2).applied(), table.host().moves());
  ASSERT_TRUE(told.has_value());
  EXPECT_EQ(publicChecksum(told->state), publicChecksum(table.host().game()->state()));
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
