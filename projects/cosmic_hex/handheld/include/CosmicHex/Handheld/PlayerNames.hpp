// PlayerNames.hpp - who's who at the table, by name rather than seat
// number (the user's: a roll for who goes first means something when you
// see that Josh became the second to play). The person playing is named
// as their console's owner (ScratchPadd::OwnerName), or "You"; the bots
// take short star names, a different few each game, never the person's.
// Each player keeps their seat's colour.
//
//   const PlayerNames names = PlayerNames::forGame(4, 0, "James", seed);
//   names[2]          // "Orion"
//   names.shortOf(2)  // at most kShortLetters, for narrow tabs
#pragma once

#include <CosmicHex/Describe.hpp>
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

  const std::string &operator[](int player) const;
  // As many letters as fit a narrow place (a tab): kShortLetters
  static constexpr std::size_t kShortLetters = 7;
  std::string shortOf(int player) const;
  // Upper case, for banners ("ORION'S TURN")
  std::string upperOf(int player) const;
  // The fewest letters from the start of each name that tell the players
  // apart, upper case ("V", "AL" beside "AT"): the points bars' rows
  std::string initialsOf(int player) const;
  // The seat a person plays (-1: all bots)
  int person() const { return person_; }
  // As the rules' words take them (describe): these names, the person as
  // "you"
  Cast cast() const;
  // Who won, in words, as the cast names them (you: the person's seat):
  // "Vega wins!", "You win!"; a tie on points shared (the rules' winners,
  // more than one): "Vega and Lyra share the win!", "You share the win
  // with Vega!"
  std::string winLine(const std::vector<int> &winners) const;

private:
  std::array<std::string, kMaxPlayers> names_;
  int person_ = -1;
};

} // namespace CosmicHex::Handheld
