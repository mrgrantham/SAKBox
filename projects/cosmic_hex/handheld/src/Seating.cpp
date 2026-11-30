#include <CosmicHex/Handheld/Seating.hpp>

#include <utility>

namespace CosmicHex::Handheld {

Seating Seating::of(int players, const std::vector<std::string> &people, Seat peopleSit) {
  Seating seating;
  seating.players = players;
  for (std::size_t seat = 0; seat < people.size() && static_cast<int>(seat) < players; ++seat) {
    seating.seats[seat] = peopleSit;
    seating.names[seat] = people[seat];
  }
  return seating;
}

bool Seating::isPerson(int seat) const {
  return seat >= 0 && seat < players && seats[static_cast<std::size_t>(seat)] != Seat::Bot;
}

int Seating::people() const {
  int count = 0;
  for (int seat = 0; seat < players; ++seat)
    count += isPerson(seat) ? 1 : 0;
  return count;
}

int Seating::firstPerson() const {
  for (int seat = 0; seat < players; ++seat)
    if (isPerson(seat))
      return seat;
  return -1;
}

Seating Seating::inOrder(const std::vector<int> &order) const {
  Seating seated = *this;
  for (std::size_t seat = 0; seat < order.size() && static_cast<int>(seat) < players; ++seat) {
    const auto from = static_cast<std::size_t>(order[seat]);
    seated.seats[seat] = seats[from];
    seated.names[seat] = names[from];
  }
  return seated;
}

namespace {

// Those in `group` (by seat) roll a die each, a round of `roll.rounds`,
// and go into `roll.order` by their rolls, the highest first; those tied
// roll again among themselves: every tie (`everyTie`), or only the one
// for the highest (the rest left in seat order). (Face by face from a six
// down, rather than a sort: the DS's program has little room)
void rollAmong(SeededRandom::Generator &random, const std::vector<int> &group, int players,
               bool everyTie, OrderRoll &roll) {
  std::vector<int> round(static_cast<std::size_t>(players), 0);
  for (const int p : group)
    round[static_cast<std::size_t>(p)] = 1 + static_cast<int>(random.below(6));
  roll.rounds.push_back(round);
  bool highest = true;
  for (int face = 6; face >= 1; --face) {
    std::vector<int> tied;
    for (const int p : group)
      if (round[static_cast<std::size_t>(p)] == face)
        tied.push_back(p);
    if (tied.empty())
      continue;
    if (tied.size() > 1 && (everyTie || highest))
      rollAmong(random, tied, players, everyTie, roll);
    else
      roll.order.insert(roll.order.end(), tied.begin(), tied.end());
    highest = false;
  }
}

std::vector<int> everyone(int players) {
  std::vector<int> all(static_cast<std::size_t>(players));
  for (int p = 0; p < players; ++p)
    all[static_cast<std::size_t>(p)] = p;
  return all;
}

} // namespace

OrderRoll rollForOrder(SeededRandom::Generator &random, int players) {
  OrderRoll roll;
  rollAmong(random, everyone(players), players, true, roll);
  return roll;
}

FirstRoll rollForFirst(SeededRandom::Generator &random, int players) {
  OrderRoll roll;
  rollAmong(random, everyone(players), players, false, roll);
  return {.first = roll.order.front(), .rounds = std::move(roll.rounds)};
}

} // namespace CosmicHex::Handheld
