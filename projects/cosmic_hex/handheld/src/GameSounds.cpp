#include <CosmicHex/Handheld/GameSounds.hpp>

#include <CosmicHex/Handheld/GameSoundSamples.hpp>

#include <SeededRandom/Seed.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace CosmicHex::Handheld {

namespace {

using ScratchPadd::Audio::kTopPriority;

// The dice's knocks: a soft, a firm and a hard one (MadeSounds' dieKnock)
constexpr std::array<std::string_view, 3> kKnockTakes{"softClack", "clack", "hardClack"};

// The table: each moment's sound, loudness, pitch's spread, priority (a
// touch's answer above all; the results above the shows' small sounds, the
// knocks lowest: there are many) and most at once. The loudnesses in order
// of what matters (Gregory 15.5.8.1: "each sound's gain is appropriate
// relative to the other sounds"): the roll's result loudest, your turn's
// figure under it (it had been the loudest of all), a touch's answers and
// the shows' moments 3 dB under the first ones, the many small ones (the
// knocks, a card's flick and landing) 6 dB
constexpr std::array<SoundCue, kSoundMoments> kCues{{
    {.sound = "tap",
     .volume = 0.43f,
     .pitchSpread = 0.04f,
     .priority = kTopPriority,
     .mostAtOnce = 2,
     .role = SoundRole::Touch},
    {.sound = "refusal",
     .volume = 0.39f,
     .pitchSpread = 0,
     .priority = kTopPriority,
     .mostAtOnce = 1,
     .role = SoundRole::Touch},
    {.sound = "rattle",
     .volume = 0.8f,
     .pitchSpread = 0.05f,
     .priority = 170,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "clack",
     .takes = kKnockTakes, // (the physics says how hard: ImpactKnocks)
     .volume = 0.6f,
     .pitchSpread = 0, // (the physics varies each knock's: ImpactKnocks)
     .priority = 100,
     .mostAtOnce = 4,
     .role = SoundRole::Show},
    {.sound = "flick",
     .volume = 0.28f,
     .pitchSpread = 0.08f,
     .priority = 130,
     .mostAtOnce = 3,
     .role = SoundRole::Show},
    {.sound = "ping",
     .volume = 0.43f,
     .pitchSpread = 0,
     .priority = 200,
     .mostAtOnce = 1,
     .role = SoundRole::Result},
    {.sound = "land",
     .volume = 0.25f,
     .pitchSpread = 0.06f,
     .priority = 120,
     .mostAtOnce = 3,
     .role = SoundRole::Show},
    {.sound = "place",
     .volume = 0.5f,
     .pitchSpread = 0.03f,
     .priority = 160,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    {.sound = "sweep",
     .volume = 0.25f,
     .pitchSpread = 0,
     .priority = 140,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "fanfare", // (GameTunes': on the instrument)
     .volume = 1,
     .pitchSpread = 0,
     .priority = 210,
     .mostAtOnce = 1,
     .role = SoundRole::Result},
    // The shows that were silent, each a made sound used again, softer and
    // most lower (the dice's rattle and clack for the home die, the build's
    // place for setting it or a tile back down, the banner's sweep for a
    // flight, and higher for the dice's warp), or the instrument's note
    // (your turn): no new sample
    {.sound = "ping", // (a tile turned face up: a little brighter than the roll's)
     .volume = 0.32f,
     .pitch = 1.19f,
     .pitchSpread = 0,
     .priority = 180,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "rattle", // (the die spun off: the dice's shake, lower)
     .volume = 0.42f,
     .pitch = 0.8f,
     .pitchSpread = 0.04f,
     .priority = 150,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "softClack", // (...and settling: a soft knock, lower)
     .volume = 0.42f,
     .pitch = 0.9f,
     .pitchSpread = 0.03f,
     .priority = 150,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "place",
     .volume = 0.36f,
     .pitch = 0.9f,
     .pitchSpread = 0.03f,
     .priority = 150,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    {.sound = "sweep", // (under the banner's: a ship's flight is small)
     .volume = 0.16f,
     .pitch = 0.75f,
     .pitchSpread = 0.04f,
     .priority = 110,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    {.sound = "refusal", // (a low "no": yours taken)
     .volume = 0.32f,
     .pitch = 0.8f,
     .pitchSpread = 0,
     .priority = 190,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
    {.sound = "note", // (the instrument's, as the music plays it)
     .volume = 0.16f,
     .pitchSpread = 0,
     .priority = 195,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    // A point and a badge won: the instrument's note again (no sample of
    // their own), as soft as your turn's figure; several points won at
    // once each heard
    {.sound = "note",
     .volume = 0.16f,
     .pitchSpread = 0,
     .priority = 185,
     .mostAtOnce = 4,
     .role = SoundRole::Show},
    {.sound = "note",
     .volume = 0.14f,
     .pitchSpread = 0,
     .priority = 185,
     .mostAtOnce = 2,
     .role = SoundRole::Show},
    {.sound = "sweep", // (the ship's flight again, higher, so quicker: 0.17 s)
     .volume = 0.2f,
     .pitch = 1.3f,
     .pitchSpread = 0.04f,
     .priority = 110,
     .mostAtOnce = 1,
     .role = SoundRole::Show},
}};

// The music's notes: below every sound, so on the DS a note gives way to
// any sound wanting its channel
constexpr std::uint8_t kMusicPriority = 40;

constexpr std::array<std::string_view, kSoundMoments> kMomentNames{
    "tap",    "no",     "dice throw", "dice knock", "card flip", "roll result", "card land",
    "build",  "banner", "fanfare",    "find",       "die spin",  "die settle",  "seat",
    "flight", "steal",  "your turn",  "point",      "badge",     "dice warp"};
constexpr std::array<std::string_view, SoundLevel::kLoudest + 1> kLevelWords{"Off", "1", "2",
                                                                             "3",   "4", "5"};

} // namespace

std::string_view nameOf(SoundMoment moment) {
  return kMomentNames[static_cast<std::size_t>(moment)];
}

const SoundCue &cueOf(SoundMoment moment) { return kCues[static_cast<std::size_t>(moment)]; }

float pitchOfSteps(int semitones) { return std::pow(2.0f, static_cast<float>(semitones) / 12); }

int pointSteps(int points) {
  constexpr std::array<int, 7> kMajorScale{0, 2, 4, 5, 7, 9, 11};
  const int degree = std::max(0, points - 1);
  const int steps = 12 * (degree / 7) + kMajorScale[static_cast<std::size_t>(degree % 7)] - 12;
  return std::min(steps, kHighestPointStep);
}

std::string_view wordOf(SoundLevel level) {
  return kLevelWords[static_cast<std::size_t>(std::clamp(level.step, 0, SoundLevel::kLoudest))];
}

std::optional<SoundLevel> soundLevelFrom(std::string_view word) {
  for (std::size_t i = 0; i < kLevelWords.size(); ++i)
    if (word == kLevelWords[i])
      return SoundLevel{static_cast<int>(i)};
  return std::nullopt;
}

float volumeOf(SoundLevel level) {
  if (level.off())
    return 0;
  const int below = SoundLevel::kLoudest - std::clamp(level.step, 1, SoundLevel::kLoudest);
  return std::pow(10.0f, -kStepDecibels * static_cast<float>(below) / 20);
}

std::size_t SoundLog::count(SoundMoment moment) const {
  return static_cast<std::size_t>(
      std::count_if(entries_.begin(), entries_.end(),
                    [&](const Entry &entry) { return entry.moment == moment; }));
}

GameSounds::GameSounds(std::uint64_t seed)
    : random_(SeededRandom::Seed::mixedFrom(seed).stream("sounds")) {}

bool GameSounds::play(SoundMoment moment, double now, const SoundAsked &asked) {
  const SoundCue &cue = cueOf(moment);
  if (level_.off())
    return false;
  const float volume = cue.volume * asked.loudness * volumeOf(level_) *
                       (asked.bot && quieterBots_ ? kQuieterBots : 1);
  // (its limit: those still sounding counted; at it, a louder play takes
  // the quietest one's place)
  std::vector<Sounding> &sounding = sounding_[static_cast<std::size_t>(moment)];
  std::erase_if(sounding, [now](const Sounding &one) { return one.ends <= now; });
  if (static_cast<int>(sounding.size()) >= cue.mostAtOnce) {
    const auto quietest = std::ranges::min_element(sounding, {}, &Sounding::volume);
    if (quietest == sounding.end() || quietest->volume >= volume) {
      if (log_)
        log_->noteHeldBack(moment);
      return false;
    }
    sounding.erase(quietest);
  }
  const std::string_view sound = takeFor(cue, asked.loudness);
  // (a little higher or lower each time: -spread to +spread)
  constexpr std::uint64_t kSteps = 1000;
  const float varied =
      (static_cast<float>(random_.below(2 * kSteps + 1)) / kSteps - 1) * cue.pitchSpread;
  const float pitch = cue.pitch * asked.pitch * (1 + varied);
  if (moment == SoundMoment::Fanfare) {
    // (a tune, in place of the music: the game's is over)
    sounding.push_back({now + secondsOf(Tune::Fanfare), volume});
    tune_ = Tune::Fanfare;
    if (sendTune_)
      sendTune_(ScratchPadd::Audio::PlayMidiSequence{
          .name = std::string(nameOf(Tune::Fanfare)),
          .sequence = sequenceOf(Tune::Fanfare),
          .rate = kTuneTicksPerSecond,
          .settings = {.volume = volume * volumeOf(Tune::Fanfare), .priority = cue.priority}});
  } else {
    const GameSoundSamples::Rendered *rendered = GameSoundSamples::find(sound);
    sounding.push_back(
        {now + (rendered ? GameSoundSamples::seconds(*rendered) : 0) / pitch, volume});
    if (send_)
      send_({.name = std::string(sound),
             .settings = {.volume = volume,
                          .pan = asked.pan,
                          .pitch = pitch,
                          .loop = false,
                          .priority = cue.priority}});
  }
  if (log_)
    log_->played(
        {.at = now, .moment = moment, .show = asked.show, .volume = volume, .pitch = pitch});
  return true;
}

// (the take for a loudness: thirds of 0 to 1 for three takes, the softest
// first, and within a quarter of a third of the line between two, either
// one at random)
std::string_view GameSounds::takeFor(const SoundCue &cue, float loudness) {
  if (cue.takes.empty())
    return cue.sound;
  const auto takes = static_cast<float>(cue.takes.size());
  constexpr std::uint64_t kSteps = 1000;
  const float nearLine =
      0.5f * (static_cast<float>(random_.below(kSteps + 1)) / kSteps - 0.5f); // (-0.25 to 0.25)
  const auto take = static_cast<std::size_t>(
      std::clamp(std::floor(loudness * takes + nearLine), 0.0f, takes - 1));
  return cue.takes[take];
}

void GameSounds::setSettings(const SoundSettings &settings) {
  level_ = settings.sounds;
  quieterBots_ = settings.quieterBots;
  if (settings.music == musicLevel_)
    return;
  musicLevel_ = settings.music;
  if (tune_ && *tune_ != Tune::Fanfare)
    sendTune();
}

void GameSounds::setSendTune(SendTune send) {
  sendTune_ = std::move(send);
  if (tune_ && *tune_ != Tune::Fanfare)
    sendTune();
}

void GameSounds::playMusic(std::optional<Tune> tune) {
  if (tune == tune_)
    return;
  tune_ = tune;
  sendTune();
}

// (the music as it stands: its tune at the Music setting's level, or none)
void GameSounds::sendTune() {
  if (!sendTune_)
    return;
  if (!tune_ || musicLevel_.off()) {
    sendTune_(std::nullopt);
    return;
  }
  sendTune_(ScratchPadd::Audio::PlayMidiSequence{
      .name = std::string(nameOf(*tune_)),
      .sequence = sequenceOf(*tune_),
      .rate = kTuneTicksPerSecond,
      .settings = {.volume = volumeOf(*tune_) * volumeOf(musicLevel_),
                   .loop = loops(*tune_),
                   .priority = kMusicPriority}});
}

void addMark(std::vector<SoundMark> &marks, const SoundMark &mark) { marks.push_back(mark); }

void SoundTimeline::follow(std::optional<double> key, std::span<const SoundMark> marks,
                           double showNow, GameSounds &sounds, double now, bool bot) {
  if (key != key_) {
    key_ = key;
    playedTo_ = -std::numeric_limits<double>::infinity();
    skipped_ = false;
  }
  if (!key_)
    return;
  // (skipped: of the marks passed, only the last ending's)
  const SoundMark *ending = nullptr;
  for (const SoundMark &mark : marks) {
    if (mark.at <= playedTo_ || mark.at > showNow)
      continue;
    if (!skipped_)
      sounds.play(mark.moment, now,
                  {.loudness = mark.loudness, .pitch = mark.pitch, .show = show_, .bot = bot});
    else if (mark.ending)
      ending = &mark;
  }
  if (ending)
    sounds.play(ending->moment, now,
                {.loudness = ending->loudness, .pitch = ending->pitch, .show = show_, .bot = bot});
  playedTo_ = std::max(playedTo_, showNow);
  skipped_ = false;
}

namespace {
std::string line(const char *format, double at, std::string_view what) {
  char text[160];
  std::snprintf(text, sizeof text, format, at, std::string(what).c_str());
  return text;
}
} // namespace

std::vector<std::string> soundsOutOfLine(const ShowLog &shows, const SoundLog &sounds,
                                         double slack) {
  std::vector<std::string> out;
  const auto within = [slack](const ShowLog::Entry &show, double at) {
    return at >= show.startedAt - slack && at <= show.endedAt + slack;
  };
  // Each show's sound within a show of its kind
  for (const SoundLog::Entry &sound : sounds.entries()) {
    if (!sound.show)
      continue;
    const bool inOne = std::ranges::any_of(shows.entries(), [&](const ShowLog::Entry &show) {
      return show.kind == *sound.show && within(show, sound.at);
    });
    if (!inOne)
      out.push_back(
          line("%8.2fs %s outside every show of its kind", sound.at, nameOf(sound.moment)));
  }
  // Each show seen whole with its sounds
  const auto has = [&](const ShowLog::Entry &show, SoundMoment moment, bool atStart) {
    return std::ranges::any_of(sounds.entries(), [&](const SoundLog::Entry &sound) {
      return sound.moment == moment && sound.show == show.kind &&
             (atStart ? std::abs(sound.at - show.startedAt) <= slack : within(show, sound.at));
    });
  };
  for (const ShowLog::Entry &show : shows.entries()) {
    if (show.cut() != ShowLog::Cut::None)
      continue;
    if (show.kind == ShowKind::Dice && !has(show, SoundMoment::DiceThrow, true))
      out.push_back(line("%8.2fs %s without its throw", show.startedAt, nameOf(show.kind)));
    if (show.kind == ShowKind::Dice && !has(show, SoundMoment::RollResult, false))
      out.push_back(line("%8.2fs %s without its result", show.startedAt, nameOf(show.kind)));
    const bool cards = show.kind == ShowKind::CardFlights || show.kind == ShowKind::CardPlay ||
                       show.kind == ShowKind::Dealt;
    if (cards && !has(show, SoundMoment::CardFlip, false))
      out.push_back(line("%8.2fs %s without a card flip", show.startedAt, nameOf(show.kind)));
    if (show.kind == ShowKind::Celebration && !has(show, SoundMoment::Fanfare, false))
      out.push_back(line("%8.2fs %s without its fanfare", show.startedAt, nameOf(show.kind)));
  }
  return out;
}

} // namespace CosmicHex::Handheld
