// ScriptedGame.hpp - a whole game played with no screens, as the app plays
// it: the table (TableGame, paced as TablePadd paces it: a move each
// kSecondsAMove, a bot's search taking time on its thread, held while the
// shows hold it, its messages answered between moves), the shows
// (GameShows: the app's own), the touch panel (BottomScreen) and the
// people's touches and buttons (ScriptedPlayer: one person, or several
// passing the console round, each taking it as it's passed: PassAndPlay),
// on a clock of its own, a frame at a time. Every show is logged (ShowLog), so the runs find the
// shows cut short or skipped without the player asking (ScriptedGame_test, and the scripted_play
// tool's many seeds), and every sound (SoundLog: the shows' and the touches', as the app plays
// them), so the runs check the sounds line up with the shows (soundsOutOfLine), and every state the
// screens get, so the runs check no one's cards reach another's eyes (secretsIn).
//
//   ScriptedGame game({.seed = 7});
//   game.run();
//   for (const ShowLog::Entry &entry : game.log().entries()) ...
#pragma once

#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/GameShows.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/PassAndPlay.hpp>
#include <CosmicHex/Handheld/ScriptedPlayer.hpp>
#include <CosmicHex/Handheld/SettingsScreen.hpp>
#include <CosmicHex/Handheld/ShowLog.hpp>
#include <CosmicHex/Handheld/ShowTimes.hpp>
#include <CosmicHex/Handheld/TableGame.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

struct ScriptedGameSettings {
  std::uint64_t seed = 1;
  int players = 4;
  // How many people play, by the script, in the first seats (the rest
  // bots): one, several passing the console round, or none (bots watched)
  int people = 1;
  Animations animations = Animations::Full;
  Bots bots = Bots::Normal;       // (Quick: the bots' turns quicker, as the setting has them)
  double frameSeconds = 1.0 / 60; // (the app's frames: a DS's are often slower)
  double thinkSeconds = kSecondsABotThinks; // (a bot's move, on the table's thread, at Bots Normal)
  double tapSeconds = 0.5;                  // (between the player's touches and buttons)
  double messageSeconds = 1.0 / 60;         // (a message between the screens and the table)
  int botIterations = 12;                   // (the bots' search: few, for speed)
  // How often (percent of the player's chances) B is pressed while
  // something animates, as an impatient player does: 0, never
  int impatience = 0;
  // The player's moves by the buttons alone, never a tap (ScriptedPlayer's
  // buttons only)
  bool buttonsOnly = false;
  // The first-time tips, as the settings have them (on: each shown, and
  // closed by the player, at its moment)
  bool tips = true;
  // The bots' shows quieter, as the setting has them (off: as loud as yours)
  bool quieterBots = false;
  double mostSeconds = 3 * 3600; // (a game stopped there if it hasn't ended)
  // The points to win and where a home is exhausted, if not the agreed
  // rules' (TableSettings': the short games)
  std::optional<int> winPoints, exhaustHomesAt;
};

class ScriptedGame {
public:
  explicit ScriptedGame(const ScriptedGameSettings &settings);
  // (it stays where it's made: the shows' hooks hold on to it)
  ScriptedGame(const ScriptedGame &) = delete;
  ScriptedGame &operator=(const ScriptedGame &) = delete;

  // One frame on; false once the game's over (its winner celebrated) or
  // out of time
  bool frame();
  // The whole game
  void run();

  bool over() const { return over_; }
  double seconds() const { return now_; }
  int inputs() const { return inputs_; }
  int taps() const { return taps_; } // (of the inputs, the taps: none, buttons only)
  // Of the inputs, those that came as an offer's trade screen came down,
  // which only put it in place (as the app's touch panel has them)
  int tradeScreensPutInPlace() const { return tradeScreensPutInPlace_; }
  // The player's stalls (ScriptedPlayer::stalls): none in a good run
  int stalls() const { return player_.stalls(); }
  // The console passed from one person to another, and what the screens
  // got that their viewer mayn't see (secretsIn), each in a line: none in
  // a good run
  int passes() const { return passes_; }
  const std::vector<std::string> &secretsShown() const { return secrets_; }
  // The choices the rules asked of the player (the resource picker, the
  // cards to keep) that opened on the touch panel while a show they follow
  // still played (the dice, a home's die, a find, a card played, the cards
  // dealt, a banner from before), each in a line: when, which, over what.
  // None in a good run
  const std::vector<std::string> &choicesBeforeTheirShows() const { return choicesEarly_; }
  int choicesOpened() const { return choicesOpened_; } // (early or not)
  const ShowLog &log() const { return log_; }
  const SoundLog &sounds() const { return soundLog_; }
  // Where the game's sounds and music go, as well as the log (an AudioPadd
  // as the app's: scripted_play --listen hears them)
  void listen(GameSounds::Send send, GameSounds::SendTune sendTune,
              GameSounds::SendStop sendStop = {});
  const TableGame &table() const { return table_; }
  const GameShows &shows() const { return shows_; }
  const BottomScreen &screen() const { return screen_; }
  bool tableHeld() const { return tableHeld_; }

  // Each frame, before the shows move on (a test's own look, or input)
  void onFrame(std::function<void(ScriptedGame &)> look) { onFrame_ = std::move(look); }
  // The player's input, as the app takes it: a tap on the touch panel, or a
  // button (B first takes what's animating to its end, as the app's does)
  void apply(const ScriptedInput &input);

private:
  // An offer's trade screen still coming down (as the app's tradeArriving):
  // a touch or a button then only puts it in place
  bool tradeArriving() const;
  bool putTradeScreenInPlace();
  using Time = GameShows::RealClock::time_point;
  Time at(double seconds) const;
  // The table's thread: its messages, and a move each kSecondsAMove
  void runTable();
  void sendSnapshot(double arrives);
  void post(std::function<void()> message);
  // A move's time on screen, at the bots' pace (TablePadd's)
  double secondsBetweenMoves() const { return kSecondsAMove / rateOf(settings_.bots); }

  ScriptedGameSettings settings_;
  double now_ = 0;
  TableGame table_;
  PassAndPlay seats_;
  GameShows shows_;
  BottomScreen screen_;
  BoardPicture map_;
  ScriptedPlayer player_;
  SeededRandom::Generator impatient_; // (when B is pressed)
  ShowLog log_;
  GameSounds sounds_;
  SoundLog soundLog_;
  // The table: held, busy (a bot thinking) till when, its next move's
  // time, its messages waiting, and the snapshots on their way
  bool tableHeld_ = true;
  double tableBusyUntil_ = 0, nextMove_ = 0;
  std::size_t playedSent_ = 0;
  struct Message {
    double at;
    std::function<void()> act;
  };
  std::deque<Message> messages_;
  struct OnItsWay {
    double arrives;
    TableSnapshot snapshot;
  };
  std::deque<OnItsWay> snapshots_;
  double nextInput_ = 0;
  int inputs_ = 0, taps_ = 0, passes_ = 0, tradeScreensPutInPlace_ = 0;
  std::vector<std::string> secrets_;
  // The touch panel's screen as last seen, and the choices that opened early
  BottomScreen::Mode modeSeen_ = BottomScreen::Mode::Board;
  std::vector<std::string> choicesEarly_;
  int choicesOpened_ = 0;
  void noteChoiceOpening();
  bool over_ = false;
  std::function<void(ScriptedGame &)> onFrame_;
};

} // namespace CosmicHex::Handheld
