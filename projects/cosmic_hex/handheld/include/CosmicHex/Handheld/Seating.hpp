// Seating.hpp - who sits at a table as a game starts: each seat a person,
// by name, or a bot, the bots filling the seats the people leave. On one
// console the people pass it round (pass-and-play: PassAndPlay); in a
// networked game's lobby they'll come from the devices that joined: the
// same seating either way. And the two ways the start's roll orders a
// table: on one console it picks who goes first, play going round the
// seats (rollForFirst, TableGame's); between devices it orders everyone,
// highest first, ties rolling again (rollForOrder), each then seated in
// that order (inOrder), so seat 0 goes first. A person on another device
// (a networked host's table: their moves come over the network) sits in a
// Remote seat: a person all the same, who never holds this console.
//
//   const Seating seating = Seating::of(4, {"James", "Lee"}); // two people, two bots
//   seating.isPerson(1)                                       // true
//   const OrderRoll roll = rollForOrder(random, seating.players);
//   const Seating ordered = seating.inOrder(roll.order);      // the highest roller in seat 0
#pragma once

#include <CosmicHex/Rules.hpp>

#include <SeededRandom/Generator.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

enum class Seat : std::uint8_t { Person, Bot, Remote };

struct Seating {
  int players = 4;
  std::array<Seat, kMaxPlayers> seats{Seat::Bot, Seat::Bot, Seat::Bot, Seat::Bot};
  // Each person's name by seat ("" for a bot, or a person not named)
  std::array<std::string, kMaxPlayers> names{};

  // `players` seats: the people's first, in the order given (as many as
  // there are seats), then bots. The people sit at this console (Person),
  // or each at their own device (Remote: a networked game's host)
  static Seating of(int players, const std::vector<std::string> &people,
                    Seat peopleSit = Seat::Person);
  // Whether a person plays the seat (here, or on another device)
  bool isPerson(int seat) const;
  int people() const;
  // The first person's seat (-1: bots only)
  int firstPerson() const;
  // The same people and bots, seated in `order` (order[0]'s in seat 0)
  Seating inOrder(const std::vector<int> &order) const;
};

// The roll that orders the players: each rolls a die, and those tied roll
// again among themselves until no two are tied. `rounds` holds each
// round's rolls by player (0: not rolling that round), for the start of a
// game to show
struct OrderRoll {
  std::vector<int> order; // (the players, the highest roll first)
  std::vector<std::vector<int>> rounds;
};
OrderRoll rollForOrder(SeededRandom::Generator &random, int players);

// Who goes first: each player rolls a die, and those tied for the highest
// roll again until one is highest (only the highest tie is rolled off)
struct FirstRoll {
  int first = 0;
  std::vector<std::vector<int>> rounds;
  // The roll between devices, which ordered everyone (rollForOrder: each
  // tie thrown again, and the seats in the roll's order already), its
  // words saying so
  bool ordersEveryone = false;
};
FirstRoll rollForFirst(SeededRandom::Generator &random, int players);

} // namespace CosmicHex::Handheld
