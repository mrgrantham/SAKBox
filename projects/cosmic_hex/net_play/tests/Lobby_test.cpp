// The lobby: a networked table as it fills at its host, before its game.
// Who sits where (the host first, the rest as they joined), names told
// apart, bots in the seats no one takes, the roll that orders everyone at
// the start, the board for the count (three players a three-home board),
// what happens when a device drops out, another rules version and a full
// table refused, a device leaving, the host closing the table, and the
// lobby as bytes. The host's table and the seats' joined directly, as
// HostTable_test does, on a clock of the test's own.
#include <CosmicHex/NetPlay/HostTable.hpp>
#include <CosmicHex/NetPlay/Lobby.hpp>
#include <CosmicHex/NetPlay/SeatTable.hpp>
#include <CosmicHex/NetPlay/TableWire.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::NetPlay;
using namespace std::chrono_literals;

namespace {

// A host's table and what it sends each device, kept by device
struct Host {
  std::map<DeviceSeat, std::vector<ToSeat>> sent;
  HostTable table;

  explicit Host(HostSettings settings = {})
      : table(std::move(settings),
              [this](DeviceSeat to, const ToSeat &message) { sent[to].push_back(message); }) {}

  void hello(DeviceSeat device, std::string name, std::int32_t version = Game::kRulesVersion) {
    table.hello(device, {.rulesVersion = version, .name = std::move(name)}, now);
  }
  // The last message of type T sent to `device` (none: an empty one)
  template <typename T> std::optional<T> last(DeviceSeat device) const {
    const auto found = sent.find(device);
    if (found == sent.end())
      return std::nullopt;
    for (auto m = found->second.rbegin(); m != found->second.rend(); ++m)
      if (const T *message = std::get_if<T>(&*m))
        return *message;
    return std::nullopt;
  }
  // Bit n for each device seat n linked to the bridge (the host's own: 1)
  static std::uint32_t linked(std::initializer_list<DeviceSeat> devices) {
    std::uint32_t taken = 0;
    for (const DeviceSeat device : devices)
      taken |= 1u << device;
    return taken;
  }

  Clock::time_point now = Clock::now();
};

} // namespace

// The host's own person first, whenever its hello comes, the others as
// they joined; each device told the lobby with its own place in it
TEST(LobbyTest, TheHostFirstThenAsTheyJoined) {
  Host host;
  host.hello(3, "Lee");
  host.hello(1, "James");
  host.hello(2, "Vega");
  EXPECT_EQ(host.table.lobby().viewFor(1).people,
            (std::vector<std::string>{"James", "Lee", "Vega"}));
  EXPECT_EQ(host.last<LobbyState>(1)->you, 0);
  EXPECT_EQ(host.last<LobbyState>(3)->you, 1);
  EXPECT_EQ(host.last<LobbyState>(2)->you, 2);
  EXPECT_EQ(host.last<LobbyState>(2)->people, host.last<LobbyState>(1)->people);
  // (a hello again, its name changed: the same place)
  host.hello(3, "Leo");
  EXPECT_EQ(host.last<LobbyState>(1)->people, (std::vector<std::string>{"James", "Leo", "Vega"}));
}

// Two people of one name told apart, and one with none named by their
// place
TEST(LobbyTest, NamesAreToldApart) {
  Lobby lobby;
  EXPECT_FALSE(lobby.join(1, "Alex"));
  EXPECT_FALSE(lobby.join(2, "alex"));
  EXPECT_FALSE(lobby.join(3, ""));
  EXPECT_EQ(lobby.viewFor(1).people, (std::vector<std::string>{"Alex", "alex 2", "Player 3"}));
}

// The seats no one takes are bots': in the lobby, and in the game
TEST(LobbyTest, BotsFillTheEmptySeats) {
  Host host;
  host.hello(1, "James");
  host.hello(2, "Lee");
  EXPECT_EQ(host.last<LobbyState>(2)->bots(), 2);
  ASSERT_TRUE(host.table.start(host.now));
  const auto &seats = host.table.game()->settings().seats;
  EXPECT_EQ(std::ranges::count(seats, Handheld::Seat::Remote), 2);
  EXPECT_EQ(std::ranges::count(seats, Handheld::Seat::Bot), 2);
  EXPECT_EQ(host.table.game()->state().players, 4);
}

// At the start everyone rolls, ties rolling again among themselves, and
// the table is seated in the roll's order: each device told its seat, the
// names in that order, and the roll
TEST(LobbyTest, TheRollOrdersEveryone) {
  for (std::uint64_t seed = 1; seed <= 20; ++seed) {
    Host host({.table = {.seed = seed}});
    const std::vector<std::string> names{"James", "Lee", "Vega", "Lyra"};
    for (DeviceSeat d = 1; d <= 4; ++d)
      host.hello(d, names[d - 1u]);
    ASSERT_TRUE(host.table.start(host.now));
    const Start start = *host.last<Start>(1);
    ASSERT_FALSE(start.orderRolls.empty());
    // (every round's rolls by seat: the earlier seat higher where they
    // first differ, and no two the same after the last round)
    const auto rollsOf = [&](int seat) {
      std::vector<int> rolls;
      for (const auto &round : start.orderRolls)
        rolls.push_back(round[static_cast<std::size_t>(seat)]);
      return rolls;
    };
    for (int seat = 0; seat + 1 < 4; ++seat) {
      const std::vector<int> mine = rollsOf(seat), next = rollsOf(seat + 1);
      const auto differ = std::ranges::mismatch(mine, next);
      ASSERT_NE(differ.in1, mine.end()) << "seed " << seed << ": two seats tied";
      EXPECT_GT(*differ.in1, *differ.in2) << "seed " << seed << ", seat " << seat;
    }
    // (each device in its seat, under its own name)
    for (DeviceSeat d = 1; d <= 4; ++d) {
      const Start mine = *host.last<Start>(d);
      EXPECT_EQ(mine.names[mine.you], names[d - 1u]) << "seed " << seed;
      EXPECT_EQ(host.table.playerOf(d), mine.you) << "seed " << seed;
    }
    EXPECT_EQ(host.table.game()->state().first, 0);
  }
}

// The board follows the count: three players a three-home board, a board
// for another count refused, and the game on the one chosen
TEST(LobbyTest, TheBoardIsChosenForThePlayerCount) {
  Lobby lobby;
  EXPECT_EQ(lobby.board().name, boardChoices(4).front().name);
  ASSERT_TRUE(lobby.choose({.players = 3, .board = "", .botAfterSeconds = 0}));
  EXPECT_EQ(lobby.board().board.homes.size(), static_cast<std::size_t>(homesFor(3)));
  const std::string fourHomes = boardChoices(4).back().name;
  EXPECT_FALSE(lobby.choose({.players = 3, .board = fourHomes, .botAfterSeconds = 0}));
  for (const NamedBoard &board : boardChoices(3)) {
    lobby.choose({.players = 3, .board = board.name, .botAfterSeconds = 0});
    EXPECT_EQ(lobby.board().name, board.name);
    EXPECT_FALSE(boardMisfit(lobby.board().board.homes.size(), 3));
  }
  // (two players: a four-home board's opposite pair)
  ASSERT_TRUE(lobby.choose({.players = 2, .board = "", .botAfterSeconds = 0}));
  EXPECT_FALSE(boardMisfit(lobby.board().board.homes.size(), 2));

  Host host;
  host.hello(1, "James");
  const std::string chosen = boardChoices(3).back().name;
  ASSERT_TRUE(host.table.choose({.players = 3, .board = chosen, .botAfterSeconds = 0}));
  EXPECT_EQ(host.last<LobbyState>(1)->board, chosen);
  EXPECT_EQ(host.last<LobbyState>(1)->players, 3);
  ASSERT_TRUE(host.table.start(host.now));
  EXPECT_EQ(host.table.game()->state().players, 3);
  EXPECT_EQ(host.table.game()->settings().board.homes, boardChoices(3).back().board.homes);
}

// What happens when a device drops out: the game waits (the default), or a
// bot plays for them after the time chosen; other times refused
TEST(LobbyTest, TheDropOutSetting) {
  Lobby lobby;
  EXPECT_EQ(lobby.botTakesOverAfter(), std::nullopt);
  EXPECT_FALSE(lobby.choose({.players = 4, .board = "", .botAfterSeconds = 45}));
  ASSERT_TRUE(lobby.choose({.players = 4, .board = "", .botAfterSeconds = 60}));
  EXPECT_EQ(lobby.botTakesOverAfter(), std::chrono::milliseconds(60s));
  EXPECT_EQ(Handheld::dropOutWords(0), "Wait for them");
  EXPECT_EQ(Handheld::dropOutWords(60), "A bot after 1 min");

  for (const int botAfter : {0, 60}) {
    Host host({.table = {.seed = 3}});
    host.hello(1, "James");
    host.hello(2, "Lee");
    host.table.choose({.players = 2, .board = "", .botAfterSeconds = botAfter});
    ASSERT_TRUE(host.table.start(host.now));
    const int lee = host.table.playerOf(2);
    host.table.presence(Host::linked({1}), 0, host.now); // (Lee's device gone)
    host.table.advance(host.now + 59s);
    EXPECT_EQ(host.table.status().waitingFor, 1u << lee) << botAfter;
    host.table.advance(host.now + 60s);
    if (botAfter == 0) {
      EXPECT_EQ(host.table.status().waitingFor, 1u << lee);
      EXPECT_EQ(host.table.status().botsFor, 0u);
    } else {
      EXPECT_EQ(host.table.status().waitingFor, 0u);
      EXPECT_EQ(host.table.status().botsFor, 1u << lee);
    }
  }
}

// Another rules version isn't let in, and is told why
TEST(LobbyTest, AnotherVersionIsRefused) {
  Host host;
  host.hello(1, "James");
  host.hello(2, "Lee", Game::kRulesVersion + 1);
  EXPECT_EQ(host.last<NotSeated>(2)->why, *versionMismatch(Game::kRulesVersion + 1));
  EXPECT_FALSE(host.last<LobbyState>(2));
  EXPECT_EQ(host.table.waiting(), 1);
}

// A full table: one more refused ("the game is full"), and the count can't
// go below the people in it; a device leaving frees its seat
TEST(LobbyTest, AFullTableIsRefused) {
  Host host;
  host.hello(1, "James");
  host.hello(2, "Lee");
  ASSERT_TRUE(host.table.choose({.players = 2, .board = "", .botAfterSeconds = 0}));
  host.hello(3, "Vega");
  EXPECT_EQ(host.last<NotSeated>(3)->why, "the game is full");
  EXPECT_TRUE(host.last<LobbyState>(1)->full());
  EXPECT_EQ(host.table.waiting(), 2);
  host.hello(4, "Lyra");
  host.hello(5, "Orion");
  EXPECT_EQ(host.last<NotSeated>(5)->why, "the game is full");
  // (three in, at four players: not down to two)
  Host three;
  for (DeviceSeat d = 1; d <= 3; ++d)
    three.hello(d, "Person " + std::to_string(d));
  EXPECT_FALSE(three.table.choose({.players = 2, .board = "", .botAfterSeconds = 0}));
  EXPECT_EQ(three.table.lobby().players(), 4);
  // (Lee leaves: the seat is free again, and the others told)
  host.table.presence(Host::linked({1}), 0, host.now);
  EXPECT_EQ(host.last<LobbyState>(1)->people, std::vector<std::string>{"James"});
  host.hello(3, "Vega");
  EXPECT_EQ(host.last<LobbyState>(3)->people, (std::vector<std::string>{"James", "Vega"}));
}

// The host closing the table: everyone in the lobby told at once; a device
// whose link to the host goes, with no word, gives up after the bridge's
// quiet time
TEST(LobbyTest, TheHostLeavingTheLobby) {
  Host host;
  std::vector<ToHost> up;
  SeatTable lee({.name = "Lee"}, [&](const ToHost &message) { up.push_back(message); });
  lee.linked(true, host.now);
  ASSERT_EQ(up.size(), 1u);
  host.table.hello(2, std::get<Hello>(up[0]), host.now);
  lee.receive(*host.last<LobbyState>(2), host.now);
  ASSERT_TRUE(lee.lobby());
  EXPECT_EQ(lee.lobby()->people, std::vector<std::string>{"Lee"});
  host.table.close();
  lee.receive(*host.last<NotSeated>(2), host.now);
  EXPECT_EQ(lee.end(), SeatTable::End::NotSeated);
  EXPECT_EQ(lee.why(), "the host closed the table");
  EXPECT_EQ(host.table.waiting(), 0);

  SeatTable vega({.name = "Vega"}, [](const ToHost &) {});
  vega.linked(true, host.now);
  vega.receive(Handheld::TableLobby{.players = 4, .board = "R3", .people = {"Vega"}, .you = 0},
               host.now);
  vega.linked(false, host.now);
  vega.advance(host.now + 5s);
  EXPECT_EQ(vega.end(), SeatTable::End::Playing);
  vega.advance(host.now + 6s);
  EXPECT_EQ(vega.end(), SeatTable::End::HostLeft);
}

// The lobby as bytes, and back
TEST(LobbyTest, TheLobbyAsBytes) {
  const LobbyState lobby{
      .players = 3, .board = "T4", .botAfterSeconds = 120, .people = {"James", "Lee"}, .you = 1};
  EXPECT_EQ(decode<LobbyState>(encode(lobby)), lobby);
  const LobbyState nobody{
      .players = 4, .board = "R3", .botAfterSeconds = 0, .people = {}, .you = -1};
  EXPECT_EQ(decode<LobbyState>(encode(nobody)), nobody);
  std::string cut = encode(lobby);
  cut.pop_back();
  EXPECT_EQ(decode<LobbyState>(cut), std::nullopt);
}
