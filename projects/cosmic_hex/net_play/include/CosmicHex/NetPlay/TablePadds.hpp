// TablePadds.hpp - a networked game of Cosmic Hex on ScratchPadd's message
// bridge: the bridge carrying the game's messages (TableBridge), the host's
// table (HostTablePadd: a HostTable) and each seat's (SeatTablePadd: a
// SeatTable). The host's device lists all three, its own person a seat like
// any other (seat 1 at the bridge, its messages delivered on the device);
// every other device lists the bridge and a seat. NetworkPadd runs the
// sockets, as for any bridge.
//
//   ScratchPadd::SystemImplementation<NetworkPadd, TableBridge, HostTablePadd, SeatTablePadd> host;
//   ScratchPadd::SystemImplementation<NetworkPadd, TableBridge, SeatTablePadd> joiner;
//   (on the host)    send(BridgeHost{});  hostTable.start(4);
//   (on a joiner)    send(BridgeJoin{.address = ..., .code = ...});
//
// A seat's moves are its person's, given by a chooser (headless play: a
// scripted player; the screens, later). Messages down are taken only from
// the host's seat, so a joiner can't pose as the host to another.
#pragma once

#include <CosmicHex/NetPlay/HostTable.hpp>
#include <CosmicHex/NetPlay/LinkSimulator.hpp>
#include <CosmicHex/NetPlay/SeatTable.hpp>
#include <CosmicHex/NetPlay/TableWire.hpp>

#include <ScratchPadd/Base.hpp>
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

// The host's table: the game, fed what arrives from the seats, its moves
// sent to each through the bridge (To<T>)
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

private:
  void sendDown(DeviceSeat to, const ToSeat &message);

  HostTable table_;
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

private:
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
};

} // namespace CosmicHex::NetPlay
