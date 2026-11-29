// GameSounds.hpp - what the game sounds like: one table of its moments (a
// touch's tap, a touch that can't do anything's "no", the dice thrown and
// knocking, a card flipped, the roll's result), each with its sound, its
// loudness and how much its pitch varies, its priority when every voice is
// in use (AudioPadd: Voice.hpp's whichGivesWay) and how many may sound at
// once; and the player of them: each moment asked for, played (sent to
// AudioPadd as PlaySound) unless the settings or its limit say not, and
// logged (SoundLog: the scripted runs check the sounds line up with the
// shows).
//
// Touches are answered at once, at the top priority (Schell's "sound maps
// to touch"). The shows' moments come from the shows themselves, each
// marking its own on its own clock (SoundMark, SoundTimeline: GameShows),
// so a sound stays with its picture: at Animations Quick they come at the
// quicker times; B, taking a show to its end, plays only its ending's
// sound; Animations Off plays only the results (the roll's).
//
//   GameSounds sounds;
//   sounds.setSend([&](const PlaySound &play) { sendTo(audio, play); });
//   sounds.play(SoundMoment::Tap, now);
#pragma once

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
};
inline constexpr std::size_t kSoundMoments = 6;
std::string_view nameOf(SoundMoment moment);

// What a moment is to the settings: a touch's answer (always, at once), a
// show's (not with Animations Off: GameShows), or a result (always)
enum class SoundRole : std::uint8_t { Touch, Show, Result };

// A moment's entry in the table
struct SoundCue {
  std::string_view sound; // (GameSoundSamples' name)
  float volume;
  float pitchSpread; // (each play a little higher or lower: up to this either way)
  std::uint8_t priority;
  int mostAtOnce; // (more than this sounding: the next isn't played)
  SoundRole role;
};
const SoundCue &cueOf(SoundMoment moment);

// The Sounds setting: off, quiet, or on (saved on the card as its word)
enum class SoundLevel : std::uint8_t { Off, Quiet, On };
std::string_view wordOf(SoundLevel level);
std::optional<SoundLevel> soundLevelFrom(std::string_view word);
float volumeOf(SoundLevel level);

// One play of a moment: how loud (times its cue's volume), where, how high
// (times its own varied pitch), and the show it's part of (nothing: a touch)
struct SoundAsked {
  float loudness = 1, pan = 0, pitch = 1;
  std::optional<ShowKind> show;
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
  // `seed`: the pitches' variation (the same each run of a seed)
  explicit GameSounds(std::uint64_t seed = 1);

  // Where each play goes (AudioPadd), and where it's logged (nothing: not)
  void setSend(Send send) { send_ = std::move(send); }
  void setLog(SoundLog *log) { log_ = log; }
  // The Sounds setting
  void setLevel(SoundLevel level) { level_ = level; }
  SoundLevel level() const { return level_; }

  // A moment, at `now` (real seconds): played, unless the settings or its
  // limit say not (true if it was)
  bool play(SoundMoment moment, double now, const SoundAsked &asked = {});

private:
  Send send_;
  SoundLog *log_ = nullptr;
  SoundLevel level_ = SoundLevel::On;
  SeededRandom::Generator random_;
  // Each moment's sounds still sounding: when each ends (real seconds)
  std::array<std::vector<double>, kSoundMoments> sounding_;
};

// A moment on a show's own clock (the shows' time: GameShows::showsNow),
// `ending` if it's the show's last word (played when B takes the show to
// its end)
struct SoundMark {
  double at = 0;
  SoundMoment moment{};
  float loudness = 1;
  bool ending = false;
};

// A show's marks played as its clock passes them, once each: GameShows
// keeps one for each show that marks moments, and tells it each frame
class SoundTimeline {
public:
  explicit SoundTimeline(ShowKind show) : show_(show) {}
  // Each frame: which show it is now (`key`; nothing: none showing), its
  // marks, and its clock's time: the marks passed since the last frame,
  // played at `now` (real seconds); after skipped(), only an ending's
  void follow(std::optional<double> key, std::span<const SoundMark> marks, double showNow,
              GameSounds &sounds, double now);
  // B, or Animations Off, took the show to its end
  void skipped() { skipped_ = true; }

private:
  ShowKind show_;
  std::optional<double> key_;
  double playedTo_ = 0;
  bool skipped_ = false;
};

// The sounds out of line with the shows a run saw, each in a line (none in
// a good run): a show's sound outside every show of its kind (give or take
// `slack` seconds); a dice show seen whole without its throw at its start
// and its result within it; a card's show seen whole without a flip
std::vector<std::string> soundsOutOfLine(const ShowLog &shows, const SoundLog &sounds,
                                         double slack);

} // namespace CosmicHex::Handheld
