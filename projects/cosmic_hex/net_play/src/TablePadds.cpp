// TablePadds.cpp - a networked game on the message bridge (TablePadds.hpp).
#include <CosmicHex/NetPlay/TablePadds.hpp>

#include <type_traits>
#include <utility>
#include <variant>

namespace CosmicHex::NetPlay {

namespace Network = ScratchPadd::Network;

TableBridge::TableBridge(ScratchPadd::System *system, std::uint16_t port,
                         Network::Heartbeat heartbeat)
    : BridgePadd(system, port, heartbeat) {
  carryTable<Hello>();
  carryTable<Intent>();
  carryTable<Shown>();
  carryTable<CatchUp>();
  carryTable<Start>();
  carryTable<Move>();
  carryTable<Refused>();
  carryTable<NotSeated>();
  carryTable<MovesLog>();
  carryTable<Status>();
  carryTable<GameOver>();
}

// ---------------------------------------------------------------------------
// The host's table

HostTablePadd::HostTablePadd(ScratchPadd::System *system)
    : Base(system),
      table_({}, [this](DeviceSeat to, const ToSeat &message) { sendDown(to, message); }) {
  receive<Network::From<Hello>>([this](const Network::From<Hello> &hello) {
    table_.hello(hello.seat, hello.message, Clock::now());
  });
  receive<Network::From<Intent>>([this](const Network::From<Intent> &intent) {
    table_.intent(intent.seat, intent.message, Clock::now());
  });
  receive<Network::From<Shown>>([this](const Network::From<Shown> &shown) {
    table_.shown(shown.seat, shown.message, Clock::now());
  });
  receive<Network::From<CatchUp>>(
      [this](const Network::From<CatchUp> &catchUp) { table_.catchUp(catchUp.seat); });
}

void HostTablePadd::configure(HostSettings settings) {
  table_ = HostTable(std::move(settings),
                     [this](DeviceSeat to, const ToSeat &message) { sendDown(to, message); });
}

void HostTablePadd::sendDown(DeviceSeat to, const ToSeat &message) {
  std::visit(
      [&](const auto &m) {
        using T = std::decay_t<decltype(m)>;
        send(Network::To<T>{.seat = to, .message = m});
      },
      message);
}

bool HostTablePadd::start(int players) { return table_.start(players, Clock::now()); }

void HostTablePadd::repeat() {
  const Network::BridgeState bridge = currentState<Network::BridgeState>().value;
  const auto now = Clock::now();
  if (bridge.role == Network::BridgeState::Role::Hosting)
    table_.presence(bridge.seats, bridge.quiet, now);
  table_.advance(now);
}

// ---------------------------------------------------------------------------
// A seat's table

SeatTablePadd::SeatTablePadd(ScratchPadd::System *system)
    : Base(system), table_({}, [this](const ToHost &message) { sendUp(message); }) {
  hearFromHost<Start>();
  hearFromHost<Move>();
  hearFromHost<Refused>();
  hearFromHost<NotSeated>();
  hearFromHost<MovesLog>();
  hearFromHost<Status>();
  hearFromHost<GameOver>();
}

template <typename T> void SeatTablePadd::hearFromHost() {
  receive<Network::From<T>>([this](const Network::From<T> &from) {
    if (from.seat == Network::kHostSeat) // (only the host's: never another seat's)
      arrived(from.message);
  });
}

void SeatTablePadd::configure(SeatSettings settings, Chooser chooser, LinkConditions link) {
  table_ = SeatTable(std::move(settings), [this](const ToHost &message) { sendUp(message); });
  chooser_ = std::move(chooser);
  link_ = LinkSimulator(link);
  up_.clear();
  down_.clear();
}

void SeatTablePadd::arrived(ToSeat message) {
  if (link_.straight())
    table_.receive(message, Clock::now());
  else
    down_.emplace_back(link_.arrives(Clock::now(), LinkSimulator::Way::Down), std::move(message));
  onward();
}

void SeatTablePadd::sendUp(const ToHost &message) {
  if (link_.straight())
    sendNow(message);
  else
    up_.emplace_back(link_.arrives(Clock::now(), LinkSimulator::Way::Up), message);
}

void SeatTablePadd::sendNow(const ToHost &message) {
  std::visit(
      [&](const auto &m) {
        using T = std::decay_t<decltype(m)>;
        send(Network::To<T>{.seat = Network::kHostSeat, .message = m});
      },
      message);
}

void SeatTablePadd::repeat() {
  const Network::BridgeState bridge = currentState<Network::BridgeState>().value;
  const bool seated =
      bridge.seat != Network::kNoSeat && (bridge.role == Network::BridgeState::Role::Joined ||
                                          bridge.role == Network::BridgeState::Role::Hosting);
  table_.linked(seated, Clock::now());
  onward();
}

void SeatTablePadd::onward() {
  const auto now = Clock::now();
  while (!down_.empty() && down_.front().first <= now) {
    table_.receive(down_.front().second, now);
    down_.pop_front();
  }
  while (!up_.empty() && up_.front().first <= now) {
    sendNow(up_.front().second);
    up_.pop_front();
  }
  table_.advance(now);
  if (chooser_ && (table_.yourMove() || table_.yourRollWaits()))
    if (const std::optional<Action> move = chooser_(table_))
      table_.play(*move);
}

} // namespace CosmicHex::NetPlay
