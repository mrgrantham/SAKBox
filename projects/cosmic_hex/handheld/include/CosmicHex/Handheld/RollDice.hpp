// RollDice.hpp - a roll's two physics dice (Dice::DiceTray) on the top
// screen, from the throw to their leaving: thrown from the table's seed,
// stepped at a fixed rate on the game's clock until they look still
// (DiceTray::looksStill: about 0.4 s after they stop), shown a moment (the
// roll popping in over them), their faces handed back once to send to the
// table, then leaving: pulled under the roll's badge and warped up into it
// (RollExit, DiceExits.hpp).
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
  enum class Stage : std::uint8_t { Idle, Rolling, Showing, Leaving };
  static constexpr double kSecondsShowing = 1.0;   // (the pop, the words, a moment to read)
  static constexpr float kSecondsPop = 0.3f;       // (the roll's number popping in)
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
  // Each frame: the physics stepped to `now`; the faces, once, when they've
  // been shown long enough (to send to the table), then leaving for
  // RollExit::kSeconds, the physics still
  std::optional<std::pair<int, int>> update(double now);
  // A stage on (B, or Animations Off): rolling, the physics run on to
  // where they land (all at once: a moment on a DS) and the roll shown;
  // showing, sent next frame and leaving; leaving, gone
  void skip(double now);
  void stop() { stage_ = Stage::Idle; } // (the game stopped)

  Stage stage() const { return stage_; }
  bool idle() const { return stage_ == Stage::Idle; }
  double thrownAt() const { return thrownAt_; }
  std::pair<int, int> rolled() const { return rolled_; }
  float shownSeconds() const { return static_cast<float>(shownSeconds_); }
  // How long they've been leaving (as of the last update)
  float leftSeconds() const { return static_cast<float>(leftSeconds_); }
  const Dice::DiceTray &tray() const { return *tray_; }
  // What stands in the glass (as thrown with): none on a console
  std::span<const Dice::Obstacle> obstacles() const { return obstacles_; }
  // The dice's hits in the last update, while they rolled (none once
  // they've settled, nor when skipped: B goes straight to the roll)
  const std::vector<Knock> &knocks() const { return knocks_; }

private:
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
  double owed_ = 0, last_ = 0, thrownAt_ = 0, shownSeconds_ = 0;
  double leftAt_ = 0, leftSeconds_ = 0;
  std::pair<int, int> rolled_{};
  std::vector<Knock> knocks_;
};

} // namespace CosmicHex::Handheld
