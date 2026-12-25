// TablePadds.hpp - a networked game of Cosmic Hex on ScratchPadd's message
// bridge: the bridge carrying the game's messages (TableBridge), the host's
// table (HostTablePadd: a HostTable) and each seat's (SeatTablePadd: a
// SeatTable). The host's device lists all three, its own person a seat like
// any other (seat 1 at the bridge, its messages delivered on the device);
// every other device lists the bridge and a seat. NetworkPadd runs the
// sockets, as for any bridge. With a beacon (TableBeacon) listed too, a
// host announces its open lobby on the local network, and a joiner's
// screens are told the tables it hears (TablesNearby).
//
//   ScratchPadd::SystemImplementation<NetworkPadd, TableBridge, TableBeacon, HostTablePadd,
//                                     SeatTablePadd> host;
//   ScratchPadd::SystemImplementation<NetworkPadd, TableBridge, TableBeacon, SeatTablePadd> joiner;
//   (on the host)    send(BridgeHost{});  hostTable.start(4);
//   (on a joiner)    send(BridgeJoin{.address = ..., .code = ...});
//
// A seat's moves are its person's, given by a chooser (headless play: a
// scripted player) or by the screens. Messages down are taken only from
// the host's seat, so a joiner can't pose as the host to another.
//
// With screens (the app's ScreenPadd, by TableMessages.hpp): OpenTable has
// this device host (the HostTablePadd making the table and the bridge
// hosting, the seat taking its person's place at it, the beacon announcing
// it while its lobby is open), LookForTables has it listen for tables
// nearby (TablesNearby back), JoinTable has it join a host; the lobby's
// choices and the start are the host's (ChooseTable, StartTable);
// LeaveTable leaves. The seat tells the screens where it's got
// (TableNews) and, in the game, sends them each state as its person sees
// it (TableSnapshot), its person's moves coming back as PlayMove.
#pragma once

#include <CosmicHex/Handheld/TableMessages.hpp>
#include <CosmicHex/NetPlay/HostTable.hpp>
#include <CosmicHex/NetPlay/LinkSimulator.hpp>
#include <CosmicHex/NetPlay/SeatTable.hpp>
#include <CosmicHex/NetPlay/TableAnnouncement.hpp>
#include <CosmicHex/NetPlay/TableWire.hpp>

#include <ScratchPadd/Base.hpp>
#include <ScratchPadd/Network/BeaconPadd.hpp>
#include <ScratchPadd/Network/BridgePadd.hpp>

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace CosmicHex::NetPlay {

// The bridge, carrying a networked game's messages (TableWire)
class TableBridge : public ScratchPadd::Network::BridgePadd {
public:
  explicit TableBridge(ScratchPadd::System *system, std::uint16_t port = kPort,
                       ScratchPadd::Network::Heartbeat heartbeat = kHeartbeat);
  std::string name() override { return "TableBridge"; }

private:
  template <typename T> void carryTable() {
    carry<T>(
        std::string(wireName<T>()), [](const T &message) { return encode(message); },
        [](std::string_view bytes) { return decode<T>(bytes); });
  }
};

// The beacon: a host's open lobby announced on the local network (who
// hosts, how many are in, the seats, the rules version:
// TableAnnouncement), and the tables nearby heard while a joiner looks.
// Only Cosmic Hex's are heard, on their own port (5008)
class TableBeacon : public ScratchPadd::Network::BeaconPadd {
public:
  static constexpr const char *kApp = "CosmicHex";
  explicit TableBeacon(ScratchPadd::System *system,
                       std::uint16_t port = ScratchPadd::Network::Beacon::kPort,
                       ScratchPadd::Network::BeaconTiming timing = {})
      : BeaconPadd(system, kApp, port, timing) {}
  std::string name() override { return "TableBeacon"; }
};

// The host's table: the game, fed what arrives from the seats, its moves
// sent to each through the bridge (To<T>), and its lobby announced nearby
// while it's open (TableBeacon)
class HostTablePadd : public ScratchPadd::Base {
public:
  explicit HostTablePadd(ScratchPadd::System *system);
  std::string name() override { return "HostTablePadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    return std::chrono::milliseconds(5);
  }
  void repeat() override;

  // On its thread: the table's settings (before the start), the start
  // (false once started), and the table
  void configure(HostSettings settings);
  bool start(int players);
  const HostTable &table() const { return table_; }

  // A table hosted from the screens (OpenTable): this console's bots, a
  // seed from the clock; or these (a test's)
  static HostSettings forThisConsole();
  void openWith(HostSettings settings) { openWith_ = std::move(settings); }

private:
  void sendDown(DeviceSeat to, const ToSeat &message);
  // Its open lobby announced (again, when it changes); quiet once it
  // starts, closes, or isn't hosted, and while its port can't be opened
  void announce(const ScratchPadd::Network::BridgeState &bridge);

  HostTable table_;
  std::optional<HostSettings> openWith_;
  std::string code_;                     // (the table's join code)
  std::optional<std::string> announced_; // (what the beacon was last asked to say)
  // (closing: the bridge left once the lobby's been told, a moment after)
  std::optional<Clock::time_point> closingSince_;
};

// A seat's table: the game as its player sees it, kept in step by the host's
// moves, its person's moves sent up
class SeatTablePadd : public ScratchPadd::Base {
public:
  // A move for the seat's person to make (Action::Kind::Roll: throw the
  // dice), looking at the game as they see it; nothing: not yet
  using Chooser = std::function<std::optional<Action>(const SeatTable &)>;

  explicit SeatTablePadd(ScratchPadd::System *system);
  std::string name() override { return "SeatTablePadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    return std::chrono::milliseconds(5);
  }
  void repeat() override;

  // On its thread: who plays here and how, and the link to the host (a
  // test's slower one: LinkSimulator)
  void configure(SeatSettings settings, Chooser chooser = {}, LinkConditions link = {});
  const SeatTable &table() const { return table_; }

  // How long the screens take to show a move, at the least, before the
  // host's bots go on (the app's table's pace between moves); a test's
  // headless screens, none
  static std::chrono::milliseconds showingAMove();
  void showEachMoveFor(std::chrono::milliseconds showFor) { showFor_ = showFor; }
  // How long its link to the host may be gone before the game's over for it
  // (SeatSettings::hostGoneAfter), for a table the screens join; a test's, less
  void giveUpHostAfter(std::chrono::milliseconds gone) { hostGoneAfter_ = gone; }

private:
  // From the screens: a table hosted or joined as `name`, or left
  // (`token`: a joiner's, of a game it's been in there: JoinTable)
  void open(const std::string &name, bool hosting, std::uint64_t token = 0);
  void leaveTable();
  // To the screens: where it's got, and the game as its person sees it
  Handheld::TableNews news() const;
  void tellScreens();
  // The tables a listening beacon hears, as the screens list them
  static Handheld::TablesNearby tablesNearby(const ScratchPadd::Network::BeaconsHeard &heard);
  template <typename T> void hearFromHost();
  void arrived(ToSeat message);
  void sendUp(const ToHost &message);  // (across the link)
  void sendNow(const ToHost &message); // (to the bridge)
  // What's due across the link, then the table's turn
  void onward();

  SeatTable table_;
  Chooser chooser_;
  LinkSimulator link_;
  // (on their way across a simulated link, each when it arrives)
  std::deque<std::pair<Clock::time_point, ToHost>> up_;
  std::deque<std::pair<Clock::time_point, ToSeat>> down_;
  // (the screens': whether they follow it, whether it hosts, its address;
  // what they were last told)
  std::chrono::milliseconds showFor_ = showingAMove();
  std::chrono::milliseconds hostGoneAfter_ = SeatSettings{}.hostGoneAfter;
  bool screens_ = false, opened_ = false, hosting_ = false;
  std::string address_, joinCode_, refused_, problem_;
  std::string hostCode_; // (its host's table's here, if it's hosting: news)
  Handheld::TableNews toldNews_;
};

} // namespace CosmicHex::NetPlay
