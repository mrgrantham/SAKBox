// RollDice.hpp - a roll's two physics dice (Dice::DiceTray) on the top
// screen, from the throw to the roll's number: thrown from the table's seed,
// stepped at a fixed rate on the game's clock until they look still
// (DiceTray::looksStill: about 0.4 s after they stop), read where they lie a
// moment, then pulled under the roll's badge and warped up into it (RollExit,
// DiceExits.hpp), its number coming as they arrive. The number read, their
// faces are handed back once to send to the table, and the badge goes: last,
// so nothing the table does with them tells the roll before it's been seen.
//
//   RollDice dice(1.0 / 30, 2);        // the step, and the most steps a frame
//   dice.throwFrom(seed, now);
//   dice.throwFrom(seed, now, {{3, 5}});  // (a roll decided elsewhere: landing on it)
//   if (const auto faces = dice.update(now)) send(DiceRolled{faces->first, faces->second});
//   for (const Knock &knock : dice.knocks()) ...  // (the frame's hits, to sound)
//   drawRoll(frame, dice);              // (TopViews)
#pragma once

#include <CosmicHex/Dice/DiceTray.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace CosmicHex::Handheld {

class RollDice {
public:
  // Resting, the dice alone; Leaving, on their way into the badge; Showing,
  // the number on it; Going, the badge
  enum class Stage : std::uint8_t { Idle, Rolling, Resting, Leaving, Showing, Going };
  static constexpr double kSecondsResting = 0.2;   // (they've lain there 0.4 s already)
  static constexpr double kSecondsShowing = 1.3;   // (the badge's pop, then a while to read it)
  static constexpr double kSecondsGoing = 0.1;     // (while the table answers)
  static constexpr double kMostSecondsRolling = 8; // (then thrown again: a watchdog)

  RollDice(double stepSeconds, int mostStepsAFrame);

  // Thrown from `seed` at `now` (the game's clock); or to land on
  // `faces`, a roll the host of a game between devices threw: the throw
  // rehearsed unseen in a glass of its own, then thrown for real in a fresh
  // one from the same start (so it lands as rehearsed), its numbers turned
  // to show the faces (DiceTray::showFaces, as who goes first's do)
  // ...with `obstacles` standing in the glass (a desktop's pieces on the
  // board, the dice rolled there: TrayObstacles): the roll is still what
  // the empty glass would say (rehearsed there, unseen, as the seed throws
  // it), and the dice, drawn bouncing off them, land on it the way a host's
  // roll does; so the pieces change how the dice land, never what they say
  void throwFrom(std::uint64_t seed, double now,
                 std::optional<std::pair<int, int>> faces = std::nullopt,
                 std::vector<Dice::Obstacle> obstacles = {});
  // Each frame: the physics stepped to `now` till the dice leave, and still
  // from then on; the faces, once, when their number has been shown (to send
  // to the table)
  std::optional<std::pair<int, int>> update(double now);
  // On (B, or Animations Off): before the number, straight to it (rolling,
  // the physics run on to where they land, all at once: a moment on a DS);
  // the number showing, sent next frame and going; going, gone
  void skip(double now);
  void stop() { stage_ = Stage::Idle; } // (the game stopped)

  Stage stage() const { return stage_; }
  bool idle() const { return stage_ == Stage::Idle; }
  double thrownAt() const { return thrownAt_; }
  std::pair<int, int> rolled() const { return rolled_; }
  // How long this stage has been on (as of the last update)
  float stageSeconds() const { return static_cast<float>(stageSeconds_); }
  const Dice::DiceTray &tray() const { return *tray_; }
  // What stands in the glass (as thrown with): none on a console
  std::span<const Dice::Obstacle> obstacles() const { return obstacles_; }
  // The dice's hits in the last update, while they rolled (none once
  // they've settled, nor when skipped: B goes straight to the number)
  const std::vector<Knock> &knocks() const { return knocks_; }

private:
  void enter(Stage stage, double now);
  // The number, now the dice are in their badge
  void showNumber(double now);
  // The throw's start (and its tray made afresh for a rehearsed one)
  void throwTray(double now);
  // The throw from seed_ rehearsed to rest in a glass with `obstacles`,
  // unseen, stepped as the frames will step it: the faces it lands on (the
  // next seed for a throw that wouldn't settle, as the watchdog would)
  std::pair<int, int> rehearse(std::span<const Dice::Obstacle> obstacles);

  double step_;
  int mostSteps_;
  std::unique_ptr<Dice::DiceTray> tray_;
  std::optional<std::pair<int, int>> landOn_; // (the faces this throw shows)
  std::vector<Dice::Obstacle> obstacles_;     // (what stands in the glass)
  Stage stage_ = Stage::Idle;
  std::uint64_t seed_ = 0;
  double owed_ = 0, last_ = 0, thrownAt_ = 0;
  double rolledFor_ = 0;                  // (how long the physics have been stepped for)
  double stageAt_ = 0, stageSeconds_ = 0; // (since when, and how long)
  std::pair<int, int> rolled_{};
  std::vector<Knock> knocks_;
};

} // namespace CosmicHex::Handheld
