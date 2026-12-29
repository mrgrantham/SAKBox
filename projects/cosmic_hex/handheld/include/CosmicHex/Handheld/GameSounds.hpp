// GameSounds.hpp - what the game sounds like: one table of its moments (a
// touch's tap, a touch that can't do anything's "no", the dice thrown and
// knocking, a card flipped and landing, a piece built, a banner, the roll's
// result, the win's fanfare; a tile turned face up, the home die spinning,
// settling and set back in its place, a ship or the blockade flying, a
// card stolen from you, your turn, a roll's dice warping away, what a planet
// gives as it's turned over), each with its sound (one of the made, the
// knocks one of three takes for how hard the die hit; or the instrument's
// note: no sample of its own; or, where there's no room for its sound, on a
// DS, a figure on that note), its loudness, its pitch and how much that
// varies, its priority when every voice is in use (AudioPadd: Voice.hpp's
// whichGivesWay) and how many may sound at once;
// and the player of them: each moment asked for, played (sent to AudioPadd
// as PlaySound, the fanfare a tune on the instrument) unless the settings
// or its limit say not, and logged (SoundLog: the scripted runs check the
// sounds line up with the shows). And the music: the title's tune and a
// game's, looping on the instrument (GameTunes), at the Music setting's
// level. Each setting a step from Off to kLoudest; the sounds a little
// under the loudest at first, the music quiet.
//
// Touches are answered at once, at the top priority (Schell's "sound maps
// to touch"). The shows' moments come from the shows themselves, each
// marking its own on its own clock (SoundMark, SoundTimeline: GameShows),
// so a sound stays with its picture: at Animations Quick they come at the
// quicker times; B, taking a show to its end, plays only its ending's
// sound; Animations Off plays only the results (the roll's). A long sound
// (a planet's) ends with its show.
//
//   GameSounds sounds;
//   sounds.setSend([&](const PlaySound &play) { sendTo(audio, play); });
//   sounds.play(SoundMoment::Tap, now);
#pragma once

#include <CosmicHex/Handheld/GameTunes.hpp>
#include <CosmicHex/Handheld/ShowLog.hpp>
#include <ScratchPadd/Audio/Messages.hpp>
#include <SeededRandom/Generator.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {

// The moments the game sounds at
enum class SoundMoment : std::uint8_t {
  Tap,        // a touch, or a button, that does something
  No,         // one that can't do anything now (a button's "Trade: after your roll")
  DiceThrow,  // the dice thrown
  DiceKnock,  // a die hitting the glass or the other (the dice's physics: ImpactKnocks)
  CardFlip,   // a card flicked off on its way, or turned over
  RollResult, // the dice settled: the roll
  CardLand,   // a card landing where it flew
  Build,      // a station or colony built, landing on the board
  Banner,     // a banner sweeping in (the turn's, a prompt's)
  Fanfare,    // the win (a tune on the instrument: GameTunes)
  Find,       // a tile turned face up that gives nothing (a moon, a find in deep space:
              // DiscoveryShow)
  DieSpin,    // the home die spinning off to its side (HomePayShow)
  DieSettle,  // ...and settling on it
  Seat,       // the home die dropped back into its place, or a found tile laid down in its
  Flight,     // a ship or the blockade flying across the board (BoardMotion)
  Steal,      // a card stolen from you (RollPayShow)
  YourTurn,   // your turn starting: a figure on the instrument's note, as its banner comes in
  Point,      // a point won, its dash popping in: the note, a step higher for each of the total
  Badge,      // a badge won, popping in: a quick pair on the note, higher (ScorePops)
  DiceWarp,   // a roll's dice warping up into its badge (RollExit)
  // A planet turned over, as what it gives comes off it (Flourish: each sound
  // starts with its picture), and the ring of gold round a 6 or an 8
  PlanetWater,    // drops falling
  PlanetFuel,     // a small flame catching
  PlanetCrystals, // glints of glass
  PlanetFood,     // leaves springing up
  PlanetMinerals, // chips of stone landing
  GoldRing,       // a quick run up
};
inline constexpr std::size_t kSoundMoments = 26;
std::string_view nameOf(SoundMoment moment);

// What a moment is to the settings: a touch's answer (always, at once), a
// show's (not with Animations Off: GameShows), or a result (always)
enum class SoundRole : std::uint8_t { Touch, Show, Result };

// The instrument's note (GameSoundSamples has it on every platform: the
// music's, so no bytes of its own), and a figure on it: each of its notes,
// how long after the first and how many semitones from the note, all at one
// loudness (times the settings' level, as a cue's)
inline constexpr std::string_view kInstrumentsNote = "note";
struct FigureNote {
  double at = 0;
  int steps = 0;
};
struct SoundFigure {
  std::span<const FigureNote> notes = {};
  float volume = 0;
  std::uint8_t priority = 0;
};
// The music's notes: below every sound, so on a DS a note gives way to any
// sound wanting its channel. A figure's are below even those: with the
// planet's, the ring's and the music's all ringing on its 16 channels, it's
// a figure's note, nearly rung out, that goes, not one of the tune's
inline constexpr std::uint8_t kMusicPriority = 40;

// A moment's entry in the table
struct SoundCue {
  std::string_view sound; // (GameSoundSamples' name; the fanfare's: its tune's)
  // Takes of its sound for how hard a thing hit, from a soft touch to a
  // hard hit, played in its place (the dice's knocks: a harder hit
  // brighter, not only louder); a play's loudness, 0 to 1, picks one, and
  // near the line between two, either at random, so a run of knocks isn't
  // one sample again and again (Gregory 15.5.7.2: a cue's "random
  // selection ... for the sake of variety"). None: the sound alone.
  std::span<const std::string_view> takes = {};
  float volume;
  float pitch = 1;   // (its sound made higher or lower: a sound used again, its own)
  float pitchSpread; // (each play a little higher or lower: up to this either way)
  std::uint8_t priority;
  int mostAtOnce; // (more than this sounding: the next isn't played)
  SoundRole role;
  // What a DS plays for it, having no room for its sound: a few notes on
  // the instrument (none: it carries the sound, as every platform does)
  SoundFigure figure = {};
  // Stopped, softly, if its show ends first (the long sounds: at the
  // quickest pace a planet's outlasts its discovery)
  bool endsWithShow = false;
};
const SoundCue &cueOf(SoundMoment moment);
// The figure a moment plays as here: its cue's, where neither its sound nor
// a person's file for it is carried (none: it's one sound)
std::span<const FigureNote> figureOf(SoundMoment moment);

// The Sounds or the Music setting: Off, or a step from 1 (the softest) to
// kLoudest, each kStepDecibels louder than the one below, the loudest at
// full volume (saved on the card as its word: "Off", "1" to "5")
struct SoundLevel {
  static constexpr int kLoudest = 5;
  int step = 0; // (0: Off)
  bool off() const { return step == 0; }
  // The next step up, the loudest round to Off (a press of its button)
  SoundLevel louder() const { return {step >= kLoudest ? 0 : step + 1}; }
  bool operator==(const SoundLevel &) const = default;
};
inline constexpr float kStepDecibels = 4;
inline constexpr SoundLevel kSoundsAtFirst{4}, kMusicAtFirst{2};
std::string_view wordOf(SoundLevel level);
// (nothing for a word that isn't one: the first settings' Quiet and On too)
std::optional<SoundLevel> soundLevelFrom(std::string_view word);
float volumeOf(SoundLevel level);

// How much softer a bot's shows sound with quieter bots
inline constexpr float kQuieterBots = 0.45f;

// The pitches some shows mark their moments at, beside their cue's: a find
// in deep space (rarer than a planet) a little higher, the blockade's
// flight lower than a ship's; and your turn's figure, up a fourth to the
// instrument's note (semitones from it: G4, then C5), a beat apart
inline constexpr float kRarerFindPitch = 1.12f, kBlockadePitch = 0.8f;
inline constexpr std::array<int, 2> kYourTurnSteps{-5, 0};
inline constexpr double kYourTurnBeat = 0.16;
float pitchOfSteps(int semitones);
// A point's note, so the climb to the target is heard: the first point an
// octave under the instrument's note, each one after a step up the major
// scale (the 8th the note itself), up to kHighestPointStep; and a badge's
// pair, above the note, quicker than your turn's
int pointSteps(int points);
inline constexpr int kHighestPointStep = 7;
inline constexpr std::array<int, 2> kBadgeSteps{4, 7};
inline constexpr double kBadgeBeat = 0.07;

// The sound settings: the sounds' level, the music's (quiet at first: the
// user's), and the bots' shows as loud as yours or quieter (the user's: as
// loud, at first)
struct SoundSettings {
  SoundLevel sounds = kSoundsAtFirst, music = kMusicAtFirst;
  bool quieterBots = false;
  bool operator==(const SoundSettings &) const = default;
};

// One play of a moment: how loud (times its cue's volume), where, how high
// (times its own varied pitch), the show it's part of (nothing: a touch),
// and whether it's a bot's (its turn's)
struct SoundAsked {
  float loudness = 1, pan = 0, pitch = 1;
  std::optional<ShowKind> show;
  bool bot = false;
};

// Every sound a run played, and those its limit held back (a run on the
// Mac keeps each; scripted_play reads them)
class SoundLog {
public:
  struct Entry {
    double at = 0; // (real seconds: the run's clock, as ShowLog's)
    SoundMoment moment{};
    std::optional<ShowKind> show;
    float volume = 0, pitch = 1;
  };
  void played(const Entry &entry) { entries_.push_back(entry); }
  void noteHeldBack(SoundMoment moment) { ++heldBack_[static_cast<std::size_t>(moment)]; }
  const std::vector<Entry> &entries() const { return entries_; }
  std::size_t count(SoundMoment moment) const;
  std::size_t heldBack(SoundMoment moment) const {
    return heldBack_[static_cast<std::size_t>(moment)];
  }

private:
  std::vector<Entry> entries_;
  std::array<std::size_t, kSoundMoments> heldBack_{};
};

class GameSounds {
public:
  using Send = std::function<void(const ScratchPadd::Audio::PlaySound &play)>;
  // A tune to play on the instrument, in place of any playing; nothing: the
  // music stopped
  using SendTune =
      std::function<void(const std::optional<ScratchPadd::Audio::PlayMidiSequence> &play)>;
  // The sounds of a show to stop (each was sent with its tag)
  using SendStop = std::function<void(const ScratchPadd::Audio::StopTagged &stop)>;
  // `seed`: the pitches' variation (the same each run of a seed)
  explicit GameSounds(std::uint64_t seed = 1);

  // Where each play goes (AudioPadd), and where it's logged (nothing: not)
  void setSend(Send send) { send_ = std::move(send); }
  // (the tune playing, if it's music, sent to it at once)
  void setSendTune(SendTune send);
  void setSendStop(SendStop send) { sendStop_ = std::move(send); }
  // All three to AudioPadd, as the app has them: `send` given each message as
  // it takes it, StopMusic for no tune. (One call, which a test can make too,
  // so the app's window code hasn't one of the three to leave out)
  template <typename SendMessage> void setSendAll(const SendMessage &send) {
    setSend(send);
    setSendStop(send);
    setSendTune([send](const std::optional<ScratchPadd::Audio::PlayMidiSequence> &play) {
      if (play)
        send(*play);
      else
        send(ScratchPadd::Audio::StopMusic{});
    });
  }
  void setLog(SoundLog *log) { log_ = log; }
  // The Sounds setting
  void setLevel(SoundLevel level) { level_ = level; }
  SoundLevel level() const { return level_; }
  // All three settings: the sounds' level, the music's (the tune playing
  // at its new level, or stopped), and quieter bots (a bot's shows
  // kQuieterBots as loud)
  void setSettings(const SoundSettings &settings);
  SoundSettings settings() const { return {level_, musicLevel_, quieterBots_}; }

  // A moment, at `now` (real seconds): played, unless the settings or its
  // limit say not (true if it was). At its limit, a play louder than the
  // quietest still sounding takes its place (a hard knock over a soft one:
  // Gregory 15.5.8.4's instance limiting, the ones that matter most heard,
  // as the nearest guns are); any other is held back.
  bool play(SoundMoment moment, double now, const SoundAsked &asked = {});
  // A show is over, or taken to its end: those of its sounds that end with
  // it (SoundCue::endsWithShow) and are still sounding, stopped
  void endShow(ShowKind show, double now);

  // The music: the title's tune or a game's, looping (nothing: none); a
  // tune already playing plays on
  void playMusic(std::optional<Tune> tune);
  std::optional<Tune> tunePlaying() const { return tune_; }

private:
  void sendTune();

  Send send_;
  SendTune sendTune_;
  SendStop sendStop_;
  SoundLog *log_ = nullptr;
  SoundLevel level_ = kSoundsAtFirst, musicLevel_ = kMusicAtFirst;
  bool quieterBots_ = false;
  std::optional<Tune> tune_; // (the music's, or the fanfare's, sent last)
  SeededRandom::Generator random_;
  // Each moment's sounds still sounding: when each ends (real seconds),
  // how loud, and the tag it was sent with (0: none)
  struct Sounding {
    double ends;
    float volume;
    std::uint32_t tag = 0;
  };
  std::array<std::vector<Sounding>, kSoundMoments> sounding_;
  std::string_view takeFor(const SoundCue &cue, float loudness);
};

// A moment on a show's own clock (the shows' time: GameShows::showsNow),
// `ending` if it's the show's last word (played when B takes the show to
// its end)
struct SoundMark {
  double at = 0;
  SoundMoment moment{};
  float loudness = 1, pitch = 1;
  bool ending = false;
};

// A mark added to a show's (one call each, out of line: on the DS each
// push_back made in place cost a few hundred bytes of the program)
void addMark(std::vector<SoundMark> &marks, const SoundMark &mark);
// ...or, for a moment that plays as a figure here (figureOf), one for each
// of its notes from the mark's time
void addMarks(std::vector<SoundMark> &marks, const SoundMark &mark);

// A show's marks (its soundMarks(marks, ...), which adds them to a vector
// the caller keeps) in a vector of their own, to read them (the tests)
template <typename Show, typename... Args>
std::vector<SoundMark> marksOf(const Show &show, const Args &...args) {
  std::vector<SoundMark> marks;
  show.soundMarks(marks, args...);
  return marks;
}

// A show's marks played as its clock passes them, once each: GameShows
// keeps one for each show that marks moments, and tells it each frame (none:
// what marks them isn't a show in the log, the HUD's pops)
class SoundTimeline {
public:
  explicit SoundTimeline(std::optional<ShowKind> show) : show_(show) {}
  // Each frame: which show it is now (`key`; nothing: none showing), its
  // marks, and its clock's time: the marks passed since the last frame,
  // played at `now` (real seconds); after skipped(), only an ending's
  // (`bot`: a bot's show). The show before over, or this one skipped: its
  // long sounds end (GameSounds::endShow)
  void follow(std::optional<double> key, std::span<const SoundMark> marks, double showNow,
              GameSounds &sounds, double now, bool bot = false);
  // B, or Animations Off, took the show to its end
  void skipped() { skipped_ = true; }

private:
  std::optional<ShowKind> show_;
  std::optional<double> key_;
  double playedTo_ = 0;
  bool skipped_ = false;
};

// The sounds out of line with the shows a run saw, each in a line (none in
// a good run): a show's sound outside every show of its kind (give or take
// `slack` seconds); a dice show seen whole without its throw at its start
// and its result within it; a card's show seen whole without a flip; a tile
// seen turned over without its planet's sound or the ping; the winner's
// celebration seen whole without its fanfare
std::vector<std::string> soundsOutOfLine(const ShowLog &shows, const SoundLog &sounds,
                                         double slack);

} // namespace CosmicHex::Handheld
