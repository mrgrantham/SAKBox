// Describe.hpp - Cosmic Hex's moves in words, for people: "Lyra builds a
// station." Shared by the balance lab's replays and the console games' move
// lists and histories (the rules' own action text is for log files). The
// words name players as the caller's Cast says (the consoles' star names,
// "You" for the person playing); without one, by seat: "Player 2".
#pragma once

#include <CosmicHex/Rules.hpp>

#include <array>
#include <string>
#include <string_view>

namespace CosmicHex {

// Names to show (the rules' own are for log files)
inline constexpr std::array<std::string_view, kResources> kResourceShown = {
    "minerals", "food", "fuel", "water", "crystals"};
inline constexpr std::array<std::string_view, 7> kKindShown = {
    "asteroid belt", "lush planet", "gas giant", "ice moon", "nebula", "home", "moon"};
inline constexpr std::array<std::string_view, kFinds> kFindShown = {
    "nothing", "salvage", "ruins", "an alien station", "a pirate hideout"};

// Who the words name: each player's name (none given: "Player 2" for
// seat 1), and the player they speak to as "you" (-1: no one, as in the
// balance lab's replays)
struct Cast {
  std::array<std::string, kMaxPlayers> names{};
  int you = -1;
  // With no one as "you": whether the words are for onlookers, who see
  // every card (the balance lab, a game of bots watched), or for people
  // sharing one console, who each see only their own (a stolen card's kind
  // then unsaid)
  bool onlookers = true;

  // How `player` is named: "Lyra", "Player 2", "You" (`opening`: at the
  // start of a sentence; else "you")
  std::string nameOf(int player, bool opening = true) const;
  // ...and what's theirs: "Lyra's", "Your" (or "your")
  std::string ownerOf(int player, bool opening = true) const;
};

// Who takes an action in `before`: "Lyra", "You", or "The dealer"
std::string whoActs(const State &before, const Cast &cast = {});

// What an action did (or would do), in a sentence: "Lyra builds a
// station.", "You build a station."
std::string describe(const State &before, const Action &action, const Cast &cast = {});

// What an action did for the player whose turn it is, in a few words
// without who ("built a station", "traded 2 fuel for 1 water", "traded 1
// food for 1 minerals with Vega"), for a turn told in one line (the
// consoles' turn log): nothing for what such a line leaves out (the
// home's income, the dealer's draws, offers and their answers until one is
// taken, the turn's end)
std::string deedOf(const State &before, const Action &action, const Cast &cast = {});

} // namespace CosmicHex
