// DiceInTurn.hpp - dice thrown into the glass one after another, each to
// land on a number already chosen: who goes first (the user's), a die for
// each player, thrown in turn, each staying where it settles.
//
// The physics decides how a die lands; the game has already decided the
// number. A die is the same whichever number is on which face, so each
// throw is rehearsed first, unseen, from the same start (a seed): that
// shows which side will land up, and the die is drawn with its numbers
// turned so that side shows the chosen number (opposite faces still add
// to 7). Then it's thrown for real and lands exactly as rehearsed: the
// steps are fixed and the start is the same. Dice already settled are
// fixed in place, so a later die bounces off them but can't turn them over.
// In lanes several can be thrown together (a tie thrown again), each
// readied first (its rehearsal: a moment of a DS's time, so one a frame).
//
//   DiceInTurn dice(1.0 / 30);                 // the step every step() takes
//   dice.throwDie(0, seed, 4);                 // die 0, to show a 4
//   while (!dice.settled(0)) dice.step();
//   dice.settleNow(0);                         // or: at rest at once (A)
//   dice.ready(1, seed, 6); dice.ready(2, seed2, 6); dice.throwReady();  // (in lanes: together)
//   draw die i at dice.position(i), turned dice.orientation(i)
//
// The container is DiceTray's (its size, walls and glass, and anything
// standing in it: TrayObstacles). With lanes (the
// user's), the glass is split across into one lane a die, walls between
// them, and each die is thrown down its own lane from the top (z = -depth
// / 2, towards +z), so no die hits another: each lane's throw is a world of
// its own, the others' dice out of its reach.
#pragma once

#include <CosmicHex/Dice/TrayObstacles.hpp>

#include <cyclone/collide_fine.h>
#include <cyclone/world.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace CosmicHex::Dice {

// Lanes: how many (0: none, the whole glass, thrown in from the left), and
// the dice's size
struct DiceLanes {
  int count = 0;
  double dieSize = 1.2; // (DiceTray::kDieSize)
};

class DiceInTurn {
public:
  static constexpr int kMostDice = 4;

  // ...with `obstacles` standing in the glass, which every throw bounces
  // off (TrayObstacles: a desktop's pieces on the board; the numbers are
  // the game's whatever they do)
  explicit DiceInTurn(double stepSeconds, DiceLanes lanes = {},
                      std::vector<Obstacle> obstacles = {});
  // Lane `lane`'s middle, across the glass (x), and its width
  double laneMiddle(int lane) const;
  double laneWidth() const;
  double dieSize() const { return lanes_.dieSize; }
  ~DiceInTurn();
  DiceInTurn(const DiceInTurn &) = delete;
  DiceInTurn &operator=(const DiceInTurn &) = delete;

  // Die `die` thrown from `seed` to land showing `face` (1 to 6). A die
  // still moving is set at rest first (settleNow)
  void throwDie(int die, std::uint64_t seed, int face);
  // Die `die` readied to be thrown from `seed` showing `face`: its throw
  // rehearsed, unseen; then the dice readied thrown together
  // (throwReady), dice still moving set at rest first. With lanes only
  // (each in a world of its own: dice thrown together never meet)
  void ready(int die, std::uint64_t seed, int face);
  void throwReady();
  bool readied(int die) const;
  // One step of the simulation (stepSeconds), for every die moving
  void step();

  bool thrown(int die) const;
  bool settled(int die) const;
  // A moving die put where it lands, at once (impatient: the user's A)
  void settleNow(int die);
  // Whether any thrown die is still moving
  bool moving() const;

  // Where die `die` is and how it's drawn turned (its numbers turned
  // included), in the container's frame (DiceTray's units)
  cyclone::Vector3 position(int die) const;
  cyclone::Quaternion orientation(int die) const;

private:
  struct Die;
  struct Throw;
  struct Slot {
    bool readied = false, thrown = false, settled = false;
    std::uint64_t seed = 0; // (readied: the throw to make)
    cyclone::Vector3 restAt;
    cyclone::Quaternion restTurn;
    cyclone::Quaternion numbersTurned; // (the drawing's turn inside the die)
    double still = 0, time = 0;        // (while it moves)
  };
  // A world with the glass, the settled dice fixed (out of lanes: in one,
  // they're out of reach), and die `die` thrown from `seed`: built the
  // same way for the rehearsal and for real
  std::unique_ptr<Throw> makeThrow(int die, std::uint64_t seed) const;
  // Every moving die set at rest
  void settleAll();

  double step_;
  DiceLanes lanes_;
  std::vector<Obstacle> obstacles_;
  std::array<Slot, kMostDice> slots_{};
  std::array<std::unique_ptr<Throw>, kMostDice> live_; // (each die's while it moves)
};

// The turn inside a die that puts its `face` side where its `up` side is
// (both 1 to 6, as DiceTray numbers them: +x 1, -x 6, +y 2, -y 5, +z 3,
// -z 4): on its own, to test
cyclone::Quaternion turnFaceTo(int face, int up);

} // namespace CosmicHex::Dice
