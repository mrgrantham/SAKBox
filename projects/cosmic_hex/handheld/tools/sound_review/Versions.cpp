#include "Versions.hpp"

#include "BeforeSounds.hpp"
#include "DiceVariants.hpp"

#include <ScratchPadd/Audio/MadeSounds.hpp>

#include <array>

namespace CosmicHex::SoundReview {

namespace {

using Handheld::SoundMoment;

// The game's sounds now (GameSoundSamples': the last six, a planet's and the
// gold ring's, not on a DS)
constexpr std::string_view kGameSounds[] = {
    "tap",   "refusal", "rattle", "softClack", "clack", "hardClack", "flick",  "ping", "land",
    "place", "sweep",   "drips",  "flame",     "glass", "plucks",    "stones", "runUp"};

// The table before the gentler pass: each moment's sound, volume and pitch
struct BeforeCue {
  std::string_view sound = {}; // (none: silent)
  float volume = 0, pitch = 1;
};
constexpr auto kBefore = std::to_array<BeforeCue>({
    {"tap", 0.6f, 1},         // tap
    {"refusal", 0.55f, 1},    // no
    {"rattle", 0.65f, 1},     // dice throw
    {"clack", 0.9f, 1},       // dice knock
    {"flick", 0.55f, 1},      // card flip
    {"ping", 0.6f, 1},        // roll result
    {"land", 0.5f, 1},        // card land
    {"place", 0.7f, 1},       // build
    {"sweep", 0.35f, 1},      // banner
    {"fanfare", 1, 1},        // fanfare (the tune: as it is)
    {"ping", 0.45f, 1.19f},   // find
    {"rattle", 0.4f, 0.8f},   // die spin
    {"clack", 0.55f, 0.85f},  // die settle
    {"place", 0.5f, 0.9f},    // seat
    {"sweep", 0.22f, 0.75f},  // flight
    {"refusal", 0.45f, 0.8f}, // steal
    {"note", 0.4f, 1},        // your turn
    {},                       // point (silent before)
    {},                       // badge (silent before)
    {},                       // dice warp (silent before)
    {"ping", 0.45f, 1.19f},   // a planet: water (a find like any other)
    {"ping", 0.45f, 1.19f},   // fuel
    {"ping", 0.45f, 1.19f},   // crystals
    {"ping", 0.45f, 1.19f},   // food
    {"ping", 0.45f, 1.19f},   // minerals
    {},                       // gold ring (silent before)
});
// (by its place: one left out would give every moment after it another's)
static_assert(kBefore.size() == Handheld::kSoundMoments, "a moment has no entry here");

const BeforeCue &beforeOf(SoundMoment moment) { return kBefore[static_cast<std::size_t>(moment)]; }

} // namespace

std::string_view keyOf(Version version) {
  constexpr std::array<std::string_view, 4> kKeys{"before", "after", "after-table-dice",
                                                  "after-wooden-dice"};
  return kKeys[static_cast<std::size_t>(version)];
}

std::string_view diceKeyOf(Version version) {
  constexpr std::array<std::string_view, 4> kKeys{"before", "felt", "table", "wooden"};
  return kKeys[static_cast<std::size_t>(version)];
}

std::span<const std::string_view> soundsOf(Version version) {
  if (version == Version::Before)
    return BeforeSounds::kNames;
  return kGameSounds;
}

std::vector<float> recipe(Version version, std::string_view sound, std::uint32_t rate) {
  namespace Made = ScratchPadd::Audio::MadeSounds;
  switch (version) {
  case Version::Before:
    return BeforeSounds::made(sound, rate);
  case Version::Game:
    break;
  case Version::TableDice:
  case Version::WoodenDice: {
    const Made::DiceTable &table =
        version == Version::TableDice ? Made::kWoodenTable : DiceVariants::woodenBoard();
    if (std::vector<float> dice = DiceVariants::made(table, sound, rate); !dice.empty())
      return dice;
    break;
  }
  }
  return Made::made(sound, rate);
}

float volumeOf(Version version, SoundMoment moment) {
  return version == Version::Before ? beforeOf(moment).volume : Handheld::cueOf(moment).volume;
}

Play playOf(Version version, const Heard &heard) {
  Play play{.at = heard.at, .sound = heard.sound, .settings = heard.settings};
  if (version != Version::Before)
    return play;
  // (the loudness and pitch the game asked, the table's taken out, Before's put in)
  const Handheld::SoundCue &cue = Handheld::cueOf(heard.moment);
  const BeforeCue &before = beforeOf(heard.moment);
  play.sound = std::string(before.sound);
  play.settings.volume *= before.volume / cue.volume;
  play.settings.pitch *= before.pitch / cue.pitch;
  return play;
}

std::vector<Heard> asMade(std::span<const Heard> heard) {
  std::array<std::size_t, Handheld::kSoundMoments> notes{}; // (of each moment's figures, so far)
  std::vector<Heard> out;
  for (const Heard &one : heard) {
    const Handheld::SoundCue &cue = Handheld::cueOf(one.moment);
    if (cue.figure.notes.empty() || one.sound != Handheld::kInstrumentsNote) {
      out.push_back(one);
      continue;
    }
    if (notes[static_cast<std::size_t>(one.moment)]++ % cue.figure.notes.size() != 0)
      continue;
    Heard made = one;
    made.sound = std::string(cue.sound);
    made.settings.volume *= cue.volume / cue.figure.volume;
    made.settings.pitch = cue.pitch;
    out.push_back(std::move(made));
  }
  return out;
}

std::vector<Play> playsOf(Version version, std::span<const Heard> heard) {
  std::vector<Play> plays;
  plays.reserve(heard.size());
  for (const Heard &one : heard)
    plays.push_back(playOf(version, one));
  return plays;
}

} // namespace CosmicHex::SoundReview
