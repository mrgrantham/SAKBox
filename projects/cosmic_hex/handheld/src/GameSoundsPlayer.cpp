// The game's sounds played: each moment by the table (GameSounds.cpp) and the
// settings, the music, the shows' marks as their clocks pass them, and the
// check that the sounds line up with the shows
#include <CosmicHex/Handheld/GameSounds.hpp>

#include <CosmicHex/Handheld/GameSoundSamples.hpp>

#include <SeededRandom/Seed.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace CosmicHex::Handheld {

namespace {
// The music's notes: below every sound, so on the DS a note gives way to
// any sound wanting its channel
constexpr std::uint8_t kMusicPriority = 40;
} // namespace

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
  // (a person's file for the moment in place of its made sound, and as they
  // made it: the cue's pitch is there to tell one made sound used twice apart)
  const GameSoundSamples::Rendered *file = GameSoundSamples::fileFor(moment);
  const std::string_view sound = file ? file->name : takeFor(cue, asked.loudness);
  // (a little higher or lower each time: -spread to +spread)
  constexpr std::uint64_t kSteps = 1000;
  const float varied =
      (static_cast<float>(random_.below(2 * kSteps + 1)) / kSteps - 1) * cue.pitchSpread;
  const float pitch = (file ? 1 : cue.pitch) * asked.pitch * (1 + varied);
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
    const GameSoundSamples::Rendered *rendered = file ? file : GameSoundSamples::find(sound);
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
