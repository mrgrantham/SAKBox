// TurnLog.hpp - each turn told in one line once it ends (the polish
// review's: a bot's turn left no record): "Lyra: built a station, traded 2
// fuel for 1 water", its player named as the moves' words name them
// (Cast), its deeds in the rules' few words (deedOf), the same deed twice
// counted ("moved a ship x3"), a turn with none "passed". The last few are
// kept, for the turn's line shown as a bot's turn ends and for the log
// screen to look back over. The start's placing isn't a turn here: its
// banners say whose it is.
//
//   TurnLog log(cast);
//   log.record(before, move, after);           // each move, the dealer's too
//   if (log.ended() > seen) show(log.turns().back().line());
#pragma once

#include <CosmicHex/Describe.hpp>
#include <CosmicHex/Rules.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace CosmicHex::Handheld {

class TurnLog {
public:
  // The most turns kept (a round of four players, and the one before)
  static constexpr std::size_t kKept = 8;

  struct Turn {
    int player = 0;
    int round = 0;
    std::string who;  // ("Lyra", "You")
    std::string what; // ("built a station, traded 2 fuel for 1 water"; "passed")
    std::string line() const { return who + ": " + what; }
    bool operator==(const Turn &) const = default;
  };

  explicit TurnLog(Cast cast = {}) : cast_(std::move(cast)) {}

  // A move made (`before` it, `after` it): its deed added to its turn's
  // line, the turn ended when the turn passes on or the game ends
  void record(const State &before, const Action &move, const State &after);

  // The turns ended, oldest first: the last kKept
  const std::vector<Turn> &turns() const { return turns_; }
  // How many have ended in all (more than turns() holds, in a long game)
  int ended() const { return ended_; }

private:
  struct Deed {
    std::string words;
    int times = 1;
  };
  void end();

  Cast cast_;
  std::optional<Turn> open_; // (the turn under way: its who and round)
  std::vector<Deed> deeds_;  // (its deeds so far, in the order first done)
  std::vector<Turn> turns_;
  int ended_ = 0;
};

} // namespace CosmicHex::Handheld
