#include "Directions.hpp"

#include "CandidateSounds.hpp"

#include <array>
#include <cmath>

namespace CosmicHex::SoundReview {

namespace {

using Handheld::SoundMoment;

constexpr std::size_t indexOf(SoundMoment moment) { return static_cast<std::size_t>(moment); }

// A: the game's levels, 3 dB down, the many small show sounds (the
// knocks, the cards' flicks and landings) 3 dB more, and your turn's
// figure (the loudest moment of all, louder than the roll's result) 8 dB
float gentleGain(SoundMoment moment) {
  switch (moment) {
  case SoundMoment::DiceKnock:
  case SoundMoment::CardFlip:
  case SoundMoment::CardLand:
    return 0.5f;
  case SoundMoment::YourTurn:
    return 0.4f;
  default:
    return 0.71f;
  }
}

// B's table: each moment's volume (before the settings' level: chosen so
// each is as loud as its role, measured on the Mac at the first level, a
// result about -20 LUFS, your turn -21, a touch -30, the many small show
// sounds -33 to -42 each) and its
// own pitch, in steps of D minor (a fourth down is 0.749: D to A, F to C),
// and whether it's played at one steady pitch (the tonal ones: a touch's
// answer heard the same each time, in tune) or a little higher or lower
// each time as the game varies it (the knocks, ticks and swishes)
struct WarmCue {
  float volume, pitch;
  bool steady;
};
constexpr std::array<WarmCue, Handheld::kSoundMoments> kWarm{{
    {0.42f, 1, true},       // tap
    {0.22f, 1, true},       // no
    {0.45f, 1, false},      // dice throw
    {0.53f, 1, false},      // dice knock
    {0.31f, 1, false},      // card flip
    {0.53f, 1, true},       // roll result
    {0.35f, 1, false},      // card land
    {0.64f, 1, true},       // build
    {0.22f, 1, false},      // banner
    {1, 1, true},           // fanfare (the tune: as it is)
    {0.5f, 1.189f, true},   // find (a minor third up: F5 and C6)
    {0.29f, 0.749f, false}, // die spin
    {0.34f, 0.749f, false}, // die settle
    {0.39f, 0.749f, true},  // seat
    {0.14f, 0.75f, false},  // flight
    {0.17f, 0.749f, true},  // steal
    {0.2f, 1, true},        // your turn (the instrument's note)
}};

// A pitch moved to the nearest semitone (a find's rarer step, your turn's
// figure: kept in tune)
float nearestSemitone(float pitch) {
  return std::pow(2.0f, std::round(12 * std::log2(pitch)) / 12);
}

// C's rules, by what came before: a knock no sooner than kKnockGap after
// the last played, at most kKnocksAThrow a throw; one card's flip or
// landing for a burst of them (kBurstGap); the banner left out when your
// turn's figure plays with it; a bot's shows kBotShows as loud (the
// quieter bots as the default)
constexpr double kKnockGap = 0.08, kBurstGap = 0.12, kBannerWithYourTurn = 0.5;
constexpr int kKnocksAThrow = 6;
constexpr float kBotShows = 0.6f;

} // namespace

std::string_view keyOf(Direction direction) {
  constexpr std::array<std::string_view, 4> kKeys{"current", "a-gentle", "b-warm", "c-fewer"};
  return kKeys[static_cast<std::size_t>(direction)];
}

std::string_view titleOf(Direction direction) {
  constexpr std::array<std::string_view, 4> kTitles{"Current", "A: the same sounds, gentler",
                                                    "B: a warm palette in the music's key",
                                                    "C: B's palette, fewer and clearer"};
  return kTitles[static_cast<std::size_t>(direction)];
}

std::vector<float> recipe(Direction direction, std::string_view sound, std::uint32_t rate) {
  switch (direction) {
  case Direction::Current:
    return CandidateSounds::current(sound, rate);
  case Direction::Gentle:
    return CandidateSounds::gentle(sound, rate);
  case Direction::Warm:
  case Direction::Fewer:
    break;
  }
  return CandidateSounds::warm(sound, rate);
}

float volumeOf(Direction direction, SoundMoment moment) {
  const float current = Handheld::cueOf(moment).volume;
  switch (direction) {
  case Direction::Current:
    return current;
  case Direction::Gentle:
    return current * gentleGain(moment);
  case Direction::Warm:
  case Direction::Fewer:
    break;
  }
  return kWarm[indexOf(moment)].volume;
}

std::optional<Play> playOf(Direction direction, const Heard &heard) {
  const Handheld::SoundCue &cue = Handheld::cueOf(heard.moment);
  Play play{.at = heard.at, .sound = std::string(cue.sound), .settings = heard.settings};
  if (direction == Direction::Current)
    return play;
  // (the loudness the game asked, the table's taken out, the direction's put in)
  play.settings.volume *= volumeOf(direction, heard.moment) / cue.volume;
  if (direction == Direction::Gentle)
    return play;
  const WarmCue &warm = kWarm[indexOf(heard.moment)];
  const float asked = heard.settings.pitch / cue.pitch;
  play.settings.pitch = warm.pitch * (warm.steady ? nearestSemitone(asked) : asked);
  return play;
}

std::vector<Play> playsOf(Direction direction, std::span<const Heard> heard) {
  std::vector<Play> plays;
  double lastKnock = -1, lastCard = -1;
  int knocksThisThrow = 0;
  for (std::size_t i = 0; i < heard.size(); ++i) {
    const Heard &one = heard[i];
    std::optional<Play> play = playOf(direction, one);
    if (!play)
      continue;
    if (direction == Direction::Fewer) {
      switch (one.moment) {
      case SoundMoment::DiceThrow:
        knocksThisThrow = 0;
        break;
      case SoundMoment::DiceKnock:
        if (one.at - lastKnock < kKnockGap || knocksThisThrow >= kKnocksAThrow)
          continue;
        lastKnock = one.at;
        ++knocksThisThrow;
        break;
      case SoundMoment::CardFlip:
      case SoundMoment::CardLand:
        if (one.at - lastCard < kBurstGap)
          continue;
        lastCard = one.at;
        break;
      case SoundMoment::Banner: {
        bool withYourTurn = false;
        for (std::size_t j = i + 1; j < heard.size() && heard[j].at - one.at < kBannerWithYourTurn;
             ++j)
          withYourTurn = withYourTurn || heard[j].moment == SoundMoment::YourTurn;
        if (withYourTurn)
          continue;
        break;
      }
      default:
        break;
      }
      if (one.bot && Handheld::cueOf(one.moment).role == Handheld::SoundRole::Show)
        play->settings.volume *= kBotShows;
    }
    plays.push_back(std::move(*play));
  }
  return plays;
}

} // namespace CosmicHex::SoundReview
