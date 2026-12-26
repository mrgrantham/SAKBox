// HostTable.cpp - a networked game as its host plays it (HostTable.hpp).
#include <CosmicHex/NetPlay/HostTable.hpp>

#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/Seating.hpp>
#include <CosmicHex/Views.hpp>

#include <ActionLog/ActionLog.hpp>
#include <GameBots/Bots.hpp>
#include <SeededRandom/Seed.hpp>

#include <algorithm>
#include <memory>
#include <random>
#include <utility>

namespace CosmicHex::NetPlay {

using Handheld::Seat;

namespace {
// (not from the game's seed, which no device may work out; the clock too, in
// case a console's random device gives the same each time)
SeededRandom::Generator tokensOfItsOwn() {
  std::random_device device;
  return SeededRandom::Generator(
      device(), static_cast<std::uint64_t>(Clock::now().time_since_epoch().count()));
}
} // namespace

HostTable::HostTable(HostSettings settings, Send send)
    : settings_(std::move(settings)), send_(std::move(send)), tokens_(tokensOfItsOwn()) {}

std::uint64_t HostTable::newToken() {
  const std::uint64_t high = tokens_.next();
  const std::uint64_t low = tokens_.next();
  return std::max<std::uint64_t>(high << 32 | low, 1); // (0: none)
}

std::uint32_t HostTable::moves() const {
  return game_ ? static_cast<std::uint32_t>(game_->played().size()) : 0;
}

int HostTable::playerOf(DeviceSeat device) const {
  for (std::size_t p = 0; p < people_.size(); ++p)
    if (people_[p].remote && people_[p].device == device)
      return static_cast<int>(p);
  return -1;
}

HostTable::Person *HostTable::personAt(int player) {
  if (player < 0 || static_cast<std::size_t>(player) >= people_.size() ||
      !people_[static_cast<std::size_t>(player)].remote)
    return nullptr;
  return &people_[static_cast<std::size_t>(player)];
}

HostTable::Person HostTable::joinedFrom(DeviceSeat device) {
  Person person;
  person.remote = person.greeted = person.inGame = person.linked = true;
  person.device = device;
  person.token = newToken();
  return person;
}

// Their device gone from the bridge: it says hello again when it's back, a
// move they'd made while the game waited theirs to make again
void HostTable::gone(Person &person) {
  person.greeted = person.linked = false;
  if (kept_ && personAt(kept_->player) == &person)
    kept_.reset();
}

void HostTable::hello(DeviceSeat from, const Hello &hello, Clock::time_point now) {
  if (const std::optional<std::string> why = versionMismatch(hello.rulesVersion))
    return send_(from, NotSeated{.why = *why});
  if (!game_) {
    if (const std::optional<std::string> why = lobby_.join(from, hello.name))
      return send_(from, NotSeated{.why = *why});
    return sendLobby();
  }
  const int player = playerBack(from, hello);
  // (whoever had this seat at the bridge has gone, and has none till they're back)
  if (Person *before = personAt(playerOf(from)); before && playerOf(from) != player) {
    gone(*before);
    before->device = 0;
  }
  Person *person = personAt(player);
  if (!person)
    return send_(from, NotSeated{.why = whyNotSeated(hello)});
  if (person->device != from) {
    if (person->greeted) // (quiet, or there still: told as it's heard again)
      send_(person->device, NotSeated{.why = kJoinedElsewhere});
    person->device = from;
  }
  if (hello.token != person->token) // (another device: the last one's no good now)
    person->lastToken = std::exchange(person->token, newToken());
  if (kept_ && kept_->player == player)
    kept_.reset(); // (it's theirs to make again: SeatTable::begin)
  person->greeted = person->linked = true;
  person->inGame = false; // (till its screens are: shown)
  person->shown = 0;
  sendGame(player);
  updateStatus(now);
  sendStatus();
  if (overSent_)
    send_(from, gameOver());
}

// Back in the game: whose token it says. With none (an app that didn't keep
// it, or another device), whoever's away with the name it says, those with
// just that name before "Ada 2"; or whose seat at the bridge it has, its link
// gone and back before the host saw it go
int HostTable::playerBack(DeviceSeat from, const Hello &hello) const {
  const auto findPerson = [&](auto &&is) {
    for (std::size_t p = 0; p < people_.size(); ++p)
      if (people_[p].remote && is(people_[p], start_.names[p]))
        return static_cast<int>(p);
    return -1;
  };
  const int own = findPerson([&](const Person &person, const std::string &) {
    return hello.token != 0 && person.token == hello.token;
  });
  if (own >= 0 || joinedElsewhere(hello))
    return own;
  const auto mayBe = [&](const Person &person) { return person.away() || person.device == from; };
  const int exactly = findPerson([&](const Person &person, const std::string &name) {
    return mayBe(person) && Handheld::PlayerNames::sameName(hello.name, name);
  });
  return exactly >= 0 ? exactly : findPerson([&](const Person &person, const std::string &name) {
    return mayBe(person) && Lobby::isNameOf(hello.name, name);
  });
}

// Whether it's the device someone was on before the one they're on now
bool HostTable::joinedElsewhere(const Hello &hello) const {
  return hello.token != 0 && std::ranges::any_of(people_, [&](const Person &person) {
           return person.remote && person.lastToken == hello.token && !person.away();
         });
}

// Why a device has no seat in the game: its person's on another now, or it's
// nobody who's away. Someone whose name has changed since is told what to type
std::string HostTable::whyNotSeated(const Hello &hello) const {
  if (joinedElsewhere(hello))
    return kJoinedElsewhere;
  std::vector<std::string> away;
  for (std::size_t p = 0; p < people_.size(); ++p)
    if (people_[p].remote && people_[p].away())
      away.push_back(start_.names[p]);
  std::string why = "the game has started";
  for (std::size_t i = 0; i < away.size(); ++i)
    why += (i == 0 ? ". If you're " : i + 1 == away.size() ? " or " : ", ") + away[i];
  return away.empty() ? why : why + ", join with that name";
}

// Every device in the lobby told it, as it sees it
void HostTable::sendLobby() {
  for (const Lobby::Joined &joined : lobby_.people())
    send_(joined.device, lobby_.viewFor(joined.device));
}

bool HostTable::choose(const LobbyChoices &choices) {
  if (game_ || !lobby_.choose(choices))
    return false;
  sendLobby();
  return true;
}

void HostTable::close() {
  if (game_)
    return;
  for (const Lobby::Joined &joined : lobby_.people())
    send_(joined.device, NotSeated{.why = "the host closed the table"});
  lobby_ = Lobby();
}

bool HostTable::start(Clock::time_point now) { return start(lobby_.players(), now); }

bool HostTable::start(int players, Clock::time_point now) {
  if (game_ || players < 2 || players > kMaxPlayers)
    return false;
  // The people as they joined (their names told apart already: Lobby),
  // the host's first
  std::vector<std::string> names;
  std::vector<DeviceSeat> devices;
  for (const Lobby::Joined &joined : lobby_.people()) {
    if (static_cast<int>(names.size()) == players) {
      send_(joined.device, NotSeated{.why = "the game is full"});
      continue;
    }
    names.push_back(joined.name);
    devices.push_back(joined.device);
  }
  // A person who drops out: the game waits, or a bot plays for them after
  // the lobby's choice
  if (const auto after = lobby_.botTakesOverAfter())
    settings_.botTakesOverAfter = after;
  // Everyone ordered by the roll, the highest in seat 0
  Handheld::TableSettings table = settings_.table;
  SeededRandom::Generator random = SeededRandom::Seed::mixedFrom(table.seed).stream("order");
  const Handheld::OrderRoll roll = Handheld::rollForOrder(random, players);
  const Handheld::Seating seating =
      Handheld::Seating::of(players, names, Seat::Remote).inOrder(roll.order);
  const Handheld::PlayerNames named = Handheld::PlayerNames::forGame(seating, table.seed);
  table.players = players;
  table.seats = seating.seats;
  table.board =
      players == lobby_.players() ? lobby_.board().board : boardChoices(players).front().board;
  table.firstPlayer = 0;
  table.physicsDice = true; // (the host throws them: dealDice)
  table.cast = named.cast();
  game_ = std::make_unique<Handheld::TableGame>(table);

  people_.assign(static_cast<std::size_t>(players), Person{});
  start_ = Start{.you = 0,
                 .players = static_cast<std::uint8_t>(players),
                 .first = 0,
                 .settings = settingsLine(game_->state().settings),
                 .names = {},
                 .orderRolls = {},
                 .checksum = publicChecksum(game_->state()),
                 .botAfterSeconds = botAfterSeconds()};
  for (int p = 0; p < players; ++p) {
    const auto joined = static_cast<std::size_t>(roll.order[static_cast<std::size_t>(p)]);
    start_.names[static_cast<std::size_t>(p)] = named[p];
    if (joined < names.size()) {
      people_[static_cast<std::size_t>(p)] = joinedFrom(devices[joined]);
      start_.people |= static_cast<std::uint8_t>(1u << p);
    }
  }
  for (const std::vector<int> &round : roll.rounds) {
    std::vector<std::uint8_t> bySeat;
    bySeat.reserve(roll.order.size());
    for (const int joined : roll.order)
      bySeat.push_back(static_cast<std::uint8_t>(round[static_cast<std::size_t>(joined)]));
    start_.orderRolls.push_back(bySeat);
  }
  for (int p = 0; p < players; ++p)
    if (personAt(p))
      sendGame(p);
  lastMove_ = now;
  advance(now);
  return true;
}

// How long the game waits before a bot plays for someone away, in whole
// seconds, a part of one as one (0: until they're back)
std::int32_t HostTable::botAfterSeconds() const {
  using std::chrono::seconds;
  const auto after = settings_.botTakesOverAfter;
  return after ? static_cast<std::int32_t>(std::chrono::ceil<seconds>(*after).count()) : 0;
}

// The game so far, for a person's device: its start, then its whole stream
// (none at the start)
void HostTable::sendGame(int player) {
  const Person *person = personAt(player);
  Start start = start_;
  start.you = static_cast<std::uint8_t>(player);
  start.token = person->token;
  send_(person->device, start);
  if (moves() == 0)
    return;
  MovesLog log;
  const auto &played = game_->played();
  log.moves.reserve(played.size());
  for (std::size_t i = 0; i < played.size(); ++i)
    log.moves.push_back({.number = static_cast<std::uint32_t>(i + 1),
                         .action = redactFor(played[i].player, played[i].action, player),
                         .checksum = checksums_[i]});
  send_(person->device, log);
}

void HostTable::announce(Clock::time_point now) {
  const Handheld::TableGame::Played &made = game_->played().back();
  checksums_.push_back(publicChecksum(game_->state()));
  for (std::size_t p = 0; p < people_.size(); ++p)
    if (people_[p].remote && people_[p].greeted)
      send_(people_[p].device,
            Move{.number = moves(),
                 .action = redactFor(made.player, made.action, static_cast<int>(p)),
                 .checksum = checksums_.back()});
  lastMove_ = now;
}

void HostTable::intent(DeviceSeat from, const Intent &intent, Clock::time_point now) {
  const int player = playerOf(from);
  if (!game_ || player < 0)
    return refuse(from, intent, "not seated at the game");
  if (game_->over())
    return refuse(from, intent, "the game is over");
  if (intent.after != moves())
    return refuse(from, intent, "the game has moved on");
  const bool dice = game_->waitingForDice();
  const bool theirs =
      dice ? intent.action.kind == Action::Kind::Roll && game_->state().turn == player &&
                 game_->settings().seats[static_cast<std::size_t>(player)] == Seat::Remote
           : game_->personToMove() == player;
  if (!theirs)
    return refuse(from, intent, "not your move");
  if (paused()) {
    kept_ = Kept{.player = player, .intent = intent}; // (made once the game goes on: advance)
    return;
  }
  if (dice) {
    game_->dealDice();
  } else if (!game_->play(intent.action)) {
    return refuse(from, intent, "not a move you can make");
  }
  announce(now);
  advance(now);
}

void HostTable::refuse(DeviceSeat to, const Intent &intent, std::string why) {
  refusals_.push_back(why);
  send_(to, Refused{.after = intent.after, .action = intent.action, .why = std::move(why)});
}

void HostTable::shown(DeviceSeat from, const Shown &shown, Clock::time_point now) {
  if (Person *person = personAt(playerOf(from))) {
    person->shown = std::max(person->shown, shown.upTo);
    person->inGame = person->inGame || person->greeted; // (its screens in it)
  }
  advance(now);
}

void HostTable::catchUp(DeviceSeat from) {
  const int player = playerOf(from);
  if (const Person *person = personAt(player); person && person->greeted)
    sendGame(player);
}

void HostTable::presence(std::uint32_t taken, std::uint32_t quiet, Clock::time_point now) {
  // (in the lobby: a device gone from the bridge leaves it)
  if (!game_) {
    bool left = false;
    for (const Lobby::Joined &joined : std::vector(lobby_.people()))
      if ((taken & (1u << joined.device)) == 0)
        left = lobby_.leave(joined.device) || left;
    if (left)
      sendLobby();
    return;
  }
  for (Person &person : people_) {
    if (!person.remote)
      continue;
    const std::uint32_t bit = 1u << person.device;
    person.linked = (taken & bit) != 0 && (quiet & bit) == 0;
    if ((taken & bit) == 0)
      gone(person);
  }
  updateStatus(now);
}

// Who's away, and a bot standing in once they've been away long enough
// (and standing down once they're back); every device told of a change
void HostTable::updateStatus(Clock::time_point now) {
  if (!game_)
    return;
  Status status;
  for (std::size_t p = 0; p < people_.size(); ++p) {
    Person &person = people_[p];
    if (!person.remote)
      continue;
    const bool away = !person.linked || !person.greeted || !person.inGame;
    if (!away)
      person.awaySince.reset();
    else if (!person.awaySince)
      person.awaySince = now;
    const Clock::duration awayFor = now - person.awaySince.value_or(now);
    const auto after = settings_.botTakesOverAfter;
    if (away && after.has_value() && !person.botStandsIn && awayFor >= after.value()) {
      person.botStandsIn = true;
      game_->setSeat(static_cast<int>(p), Seat::Bot);
    } else if (!away && person.botStandsIn) {
      person.botStandsIn = false;
      game_->setSeat(static_cast<int>(p), Seat::Remote);
    }
    const auto bit = static_cast<std::uint8_t>(1u << p);
    if (away && !person.botStandsIn)
      status.waitingFor |= bit;
    if (person.botStandsIn)
      status.botsFor |= bit;
  }
  if (status != status_) {
    status_ = status;
    sendStatus();
  }
}

void HostTable::sendStatus() {
  for (const Person &person : people_)
    if (person.remote && person.greeted)
      send_(person.device, status_);
}

// Every device that's here has shown the last move, or the host has waited
// long enough
bool HostTable::everyoneShown(Clock::time_point now) const {
  if (now - lastMove_ >= settings_.paceCap)
    return true;
  return std::ranges::all_of(people_, [&](const Person &person) {
    return !person.remote || !person.greeted || !person.linked || person.botStandsIn ||
           person.shown >= moves();
  });
}

void HostTable::advance(Clock::time_point now) {
  if (!game_)
    return;
  updateStatus(now);
  if (kept_ && !paused()) {
    const Kept kept = *kept_;
    kept_.reset();
    intent(people_[static_cast<std::size_t>(kept.player)].device, kept.intent, now);
  }
  while (!game_->over() && !paused()) {
    const bool dealer = Game::currentPlayer(game_->state()) == GameBots::kDealer;
    if (game_->waitingForDice()) {
      // (a bot's roll, thrown by the host once everyone's seen the last move)
      const int turn = game_->state().turn;
      if (game_->settings().seats[static_cast<std::size_t>(turn)] != Seat::Bot ||
          !everyoneShown(now) || !game_->dealDice())
        return;
    } else if (game_->waitingForPerson() || (!dealer && !everyoneShown(now)) || !game_->step()) {
      return; // (a person's move, a bot waiting for the screens, or a bug)
    }
    announce(now);
  }
  if (game_->over() && !overSent_) {
    overSent_ = true;
    const GameOver over = gameOver();
    for (const Person &person : people_)
      if (person.remote && person.greeted)
        send_(person.device, over);
  }
}

// The whole log, every card in it but not the seed
GameOver HostTable::gameOver() const {
  ActionLog::Log<Game> log = game_->log();
  std::erase_if(log.meta, [](const auto &meta) { return meta.first == "seed"; });
  return {.log = ActionLog::write(log)};
}

} // namespace CosmicHex::NetPlay
