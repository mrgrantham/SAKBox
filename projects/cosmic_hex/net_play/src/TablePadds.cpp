// TablePadds.cpp - a networked game on the message bridge (TablePadds.hpp).
#include <CosmicHex/NetPlay/TablePadds.hpp>

#include <CosmicHex/Handheld/PlatformProfile.hpp>
#include <CosmicHex/Handheld/ShowTimes.hpp>

#include <ScratchPadd/Network/Sockets.hpp>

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
  carryTable<LobbyState>();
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
  // From the screens: a table hosted here, the lobby's choices, the start,
  // and leaving (the lobby told first, the bridge left a moment after)
  receive<Handheld::OpenTable>([this](const Handheld::OpenTable &table) {
    configure(openWith_.value_or(forThisConsole()));
    closingSince_.reset();
    code_ = table.code.empty() ? Network::BridgePadd::makeCode() : table.code;
    send(Network::BridgeHost{.code = code_});
  });
  receive<Handheld::ChooseTable>([this](const Handheld::ChooseTable &choice) {
    table_.choose({.players = choice.players,
                   .board = choice.board,
                   .botAfterSeconds = choice.botAfterSeconds});
  });
  receive<Handheld::StartTable>(
      [this](const Handheld::StartTable &) { table_.start(Clock::now()); });
  const auto leave = [this] {
    if (currentState<Network::BridgeState>().value.role != Network::BridgeState::Role::Hosting)
      return;
    table_.close();
    closingSince_ = Clock::now();
  };
  receive<Handheld::LeaveTable>([leave](const Handheld::LeaveTable &) { leave(); });
  receive<Handheld::StopGame>([this, leave](const Handheld::StopGame &) {
    if (table_.started())
      leave();
  });
}

HostSettings HostTablePadd::forThisConsole() {
  const Handheld::PlatformProfile &console = Handheld::kThisPlatform;
  HostSettings settings;
  settings.table.botIterations = console.botIterations;
  settings.table.botSeconds = Handheld::kSecondsABotThinks;
  settings.table.seed = static_cast<std::uint64_t>(Clock::now().time_since_epoch().count());
  settings.table.frameArenaBytes = console.frameArenaBytes;
  settings.table.botArithmetic = console.botArithmetic;
  return settings;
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
  if (closingSince_ && now - *closingSince_ >= std::chrono::milliseconds(300)) {
    closingSince_.reset();
    send(Network::BridgeLeave{});
    configure({});
    return;
  }
  if (bridge.role == Network::BridgeState::Role::Hosting)
    table_.presence(bridge.seats, bridge.quiet, now);
  table_.advance(now);
  announce(bridge);
}

void HostTablePadd::announce(const Network::BridgeState &bridge) {
  std::optional<std::string> details;
  const Lobby &lobby = table_.lobby();
  if (bridge.role == Network::BridgeState::Role::Hosting &&
      bridge.listening == Network::BridgeState::Listening::Yes && !table_.started() &&
      !closingSince_ && !lobby.people().empty())
    details = encode(TableAnnouncement{.host = lobby.people().front().name,
                                       .people = static_cast<std::uint8_t>(lobby.people().size()),
                                       .players = static_cast<std::uint8_t>(lobby.players()),
                                       .code = kCodeAnnounced ? code_ : std::string()});
  if (details == announced_)
    return;
  announced_ = details;
  if (details)
    send(Network::BeaconAnnounce{.port = bridge.port, .details = *details});
  else
    send(Network::BeaconQuiet{});
}

// ---------------------------------------------------------------------------
// A seat's table

SeatTablePadd::SeatTablePadd(ScratchPadd::System *system)
    : Base(system), table_({}, [this](const ToHost &message) { sendUp(message); }) {
  hearFromHost<LobbyState>();
  hearFromHost<Start>();
  hearFromHost<Move>();
  hearFromHost<Refused>();
  hearFromHost<NotSeated>();
  hearFromHost<MovesLog>();
  hearFromHost<Status>();
  hearFromHost<GameOver>();
  // From the screens: a table hosted or joined, left; in its game, their
  // person's moves, their holds, and leaving it
  receive<Handheld::OpenTable>(
      [this](const Handheld::OpenTable &table) { open(table.name, true); });
  receive<Handheld::JoinTable>([this](const Handheld::JoinTable &table) {
    open(table.name, false, table.token);
    address_ = table.address;
    joinCode_ = table.code;
    send(Network::BridgeJoin{.address = table.address, .code = table.code, .port = table.port});
  });
  receive<Handheld::LeaveTable>([this](const Handheld::LeaveTable &) { leaveTable(); });
  // The tables nearby, while the screens look (the beacon listening)
  receive<Handheld::LookForTables>(
      [this](const Handheld::LookForTables &look) { send(Network::BeaconListen{.on = look.on}); });
  receive<Network::BeaconsHeard>(
      [this](const Network::BeaconsHeard &heard) { send(tablesNearby(heard)); });
  // (the bridge's: the code this device's host made, and a refusal. The code
  // can come before the screens' OpenTable does: the host's table was told
  // first, on its own thread)
  receive<Network::BridgeHost>(
      [this](const Network::BridgeHost &host) { hostCode_ = host.code.value_or(""); });
  receive<Network::BridgeRefused>(
      [this](const Network::BridgeRefused &refused) { refused_ = refused.why; });
  receive<Handheld::PlayMove>([this](const Handheld::PlayMove &move) {
    if (screens_ && table_.started())
      table_.play(move.move);
  });
  receive<Handheld::SetHold>([this](const Handheld::SetHold &hold) {
    if (screens_)
      table_.holdShown(hold.on, Clock::now());
  });
  receive<Handheld::StopGame>([this](const Handheld::StopGame &) {
    if (screens_ && table_.started())
      leaveTable();
  });
}

std::chrono::milliseconds SeatTablePadd::showingAMove() {
  return std::chrono::milliseconds(static_cast<int>(Handheld::kSecondsAMove * 1000));
}

void SeatTablePadd::open(const std::string &name, bool hosting, std::uint64_t token) {
  const Chooser chooser = chooser_; // (a scripted person's, if it has one)
  configure({.name = name,
             .showFor = showFor_,
             .screens = true,
             .token = token,
             .hostGoneAfter = hostGoneAfter_},
            chooser);
  screens_ = opened_ = true;
  hosting_ = hosting;
  address_ = hosting ? Network::deviceAddress() : std::string();
  joinCode_.clear();
  refused_.clear();
  problem_.clear();
  tellScreens();
}

void SeatTablePadd::leaveTable() {
  if (!hosting_) // (the host's table leaves the bridge once it's told the lobby)
    send(Network::BridgeLeave{});
  const Chooser chooser = chooser_;
  configure({}, chooser);
  opened_ = hosting_ = false;
  hostCode_.clear();
  tellScreens();
}

Handheld::TableNews SeatTablePadd::news() const {
  using Stage = Handheld::TableNews::Stage;
  Handheld::TableNews news;
  if (!opened_)
    return news;
  news.hosting = hosting_;
  news.code = hosting_ ? hostCode_ : joinCode_;
  news.address = address_;
  if (hosting_ && !table_.started())
    news.problem = problem_;
  const SeatTable::End end = table_.end();
  if (end == SeatTable::End::NotSeated || end == SeatTable::End::HostLeft) {
    news.stage = Stage::Ended;
    news.why = table_.why();
  } else if (!table_.started() && !refused_.empty()) {
    news.stage = Stage::Ended;
    news.why = refused_;
  } else if (table_.started()) {
    news.stage = Stage::Playing;
    const Start &start = table_.start();
    news.players = start.players;
    news.you = start.you;
    news.names = start.names;
    news.people = table_.people();
    news.token = start.token;
  } else if (table_.lobby()) {
    news.stage = Stage::Lobby;
    news.lobby = *table_.lobby();
  } else {
    news.stage = Stage::Joining;
  }
  return news;
}

// Each announcement that's a table (one that isn't, ignored), on another
// version of the rules only if they're listed
Handheld::TablesNearby SeatTablePadd::tablesNearby(const Network::BeaconsHeard &heard) {
  Handheld::TablesNearby nearby;
  for (const Network::HeardBeacon &beacon : heard.beacons) {
    const std::optional<TableAnnouncement> table = decodeAnnouncement(beacon.details);
    if (!table || (!kOtherVersionsListed && table->rulesVersion != Game::kRulesVersion))
      continue;
    nearby.tables.push_back(tableNearby(*table, beacon.address, beacon.port, beacon.id));
  }
  return nearby;
}

// Where it's got, when that changes; in the game, each new state (its
// moves since the last), its person's turn coming or going, who the game
// waits for, and its end
void SeatTablePadd::tellScreens() {
  if (!screens_)
    return;
  Handheld::TableNews now = news();
  if (now != toldNews_) {
    toldNews_ = now;
    send(std::move(now));
  }
  while (table_.screensBehind())
    sendMade<Handheld::TableSnapshot>([this] { return table_.takeSnapshot(); });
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

namespace {

// Why no one can join the table hosted here, in a player's words
std::string whyNoOneCanJoin(const Network::BridgeState &bridge) {
  switch (bridge.problem) {
  case Network::ListenProblem::None:
    return {};
  case Network::ListenProblem::PortInUse:
    return Handheld::TableNews::portInUse(bridge.port);
  case Network::ListenProblem::NoNetwork:
    return Handheld::TableNews::kNoNetwork;
  case Network::ListenProblem::Other:
    break;
  }
  return Handheld::TableNews::kSomethingElse;
}

} // namespace

void SeatTablePadd::repeat() {
  const Network::BridgeState bridge = currentState<Network::BridgeState>().value;
  const bool seated =
      bridge.seat != Network::kNoSeat && (bridge.role == Network::BridgeState::Role::Joined ||
                                          bridge.role == Network::BridgeState::Role::Hosting);
  table_.linked(seated, Clock::now());
  problem_ = whyNoOneCanJoin(bridge);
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
  tellScreens();
}

} // namespace CosmicHex::NetPlay
