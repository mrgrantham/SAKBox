// PlayerNames.hpp - who's who at the table, by name rather than seat
// number (the user's: a roll for who goes first means something when you
// see that Josh became the second to play). A person playing alone is
// named as their console's owner (ScratchPadd::OwnerName), or "You";
// people sharing the console (pass-and-play) as they're named at the
// setup, or by their seat's colour. The bots take short star names, a
// different few each game, never a person's. Each player keeps their
// seat's colour. "You" is the person holding the console: the one the
// screens speak to (setPerson as it's passed round).
//
//   const PlayerNames names = PlayerNames::forGame(4, 0, "James", seed);
//   names[2]          // "Orion"
//   names.shortOf(2)  // at most kShortLetters, for narrow tabs
#pragma once

#include <CosmicHex/Describe.hpp>
#include <CosmicHex/Handheld/Seating.hpp>
#include <CosmicHex/Rules.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {

class PlayerNames {
public:
  // `person`: the seat played by a person (-1: all bots), named `yours`
  // ("You" when empty); the others from the stars, chosen by `seed`
  static PlayerNames forGame(int players, int person, std::string_view yours, std::uint64_t seed);
  // A table's seating: each person by the name given (none: "You" alone,
  // else their seat's colour), holding the console the first person
  static PlayerNames forGame(const Seating &seating, std::uint64_t seed);
  // A table between devices, named by its host: every seat's name, whose
  // are people's (each on a device of their own), and this device's (you)
  static PlayerNames ofTable(int players, const std::array<std::string, kMaxPlayers> &names,
                             const std::array<bool, kMaxPlayers> &people, int you);
  // A seat's colour as a name ("Blue"), for a person not named otherwise
  static std::string_view seatName(int seat);
  // Whether two names are the same, whatever their letters' case
  static bool sameName(std::string_view a, std::string_view b);

  const std::string &operator[](int player) const;
  // As many letters as fit a narrow place (a tab): kShortLetters
  static constexpr std::size_t kShortLetters = 7;
  std::string shortOf(int player) const;
  // Upper case, for banners ("ORION'S TURN")
  std::string upperOf(int player) const;
  // The fewest letters from the start of each name that tell the players
  // apart, upper case ("V", "AL" beside "AT"): the points bars' rows
  std::string initialsOf(int player) const;
  // The person holding the console, spoken to as "you" (-1: no one: all
  // bots, or the console being passed)
  int person() const { return person_; }
  void setPerson(int seat) { person_ = isPerson(seat) ? seat : -1; }
  // Whether a seat is a person's (else a bot's), and whether several share
  // the console
  bool isPerson(int seat) const;
  bool shared() const { return people_ > 1 && !apart_; }
  // As the rules' words take them (describe): these names, the person as
  // "you"; people sharing the console each by name (the words are seen by
  // all of them)
  Cast cast() const;
  // Who won, in words, as the cast names them (you: the person's seat):
  // "Vega wins!", "You win!"; a tie on points shared (the rules' winners,
  // more than one): "Vega and Lyra share the win!", "You share the win
  // with Vega!"
  std::string winLine(const std::vector<int> &winners) const;

private:
  std::array<std::string, kMaxPlayers> names_;
  std::array<bool, kMaxPlayers> isPerson_{};
  int people_ = 0; // (how many)
  int person_ = -1;
  bool apart_ = false; // (the people each on a device of their own: ofTable)
};

} // namespace CosmicHex::Handheld
