// The planets' own sounds: each planet that gives something is heard as its
// flourish starts (PlanetFlourish), in place of the ping, and the ring of
// gold round a 6 or an 8 as that starts, after it. A moon and deep space's
// finds, with no picture, keep the ping. Where a DS has no room for the
// sounds, a few notes on its instrument: they take no channel from the
// music, and end with their show at any pace.
#include <AudioPadd/HardwareChannelsPlayer.hpp>
#include <AudioPadd/RecordingChannels.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/PlanetFlourish.hpp>
#include <CosmicHex/Handheld/TopShows.hpp>
#include <ScratchPadd/Audio/ImaAdpcm.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
namespace Audio = ScratchPadd::Audio;

namespace {

constexpr std::array kGiving{PlanetKind::IceMoon, PlanetKind::GasGiant, PlanetKind::Nebula,
                             PlanetKind::LushPlanet, PlanetKind::AsteroidBelt};
constexpr std::array kPlanets{SoundMoment::PlanetWater, SoundMoment::PlanetFuel,
                              SoundMoment::PlanetCrystals, SoundMoment::PlanetFood,
                              SoundMoment::PlanetMinerals};

// The sounds a DS carries, or a desktop, while this lasts
class InUse {
public:
  explicit InUse(const GameSoundSamples::Pack &pack) { GameSoundSamples::use(pack); }
  ~InUse() { GameSoundSamples::use(GameSoundSamples::Packs::kDesktop); }
  InUse(const InUse &) = delete;
  InUse &operator=(const InUse &) = delete;
};

// A planet turned over at `now`, by you or by a bot: its show, started
DiscoveryShow turnedOver(PlanetKind kind, int number, bool yours, double now = 0) {
  State before = newGame(4, agreedRules(boardR3()));
  before.turn = 0;
  State after = before;
  const auto planet = std::ranges::find_if(
      after.planets, [](const Planet &one) { return !one.flipped && one.homeOf < 0; });
  planet->flipped = true;
  planet->kind = kind;
  planet->number = number;
  DiscoveryShow show;
  show.arrived(before, after, now, yours ? 0 : 1);
  show.update(now, {});
  return show;
}

std::vector<SoundMark> marksOf(const std::vector<SoundMark> &marks, SoundMoment moment) {
  std::vector<SoundMark> found;
  std::ranges::copy_if(marks, std::back_inserter(found),
                       [&](const SoundMark &mark) { return mark.moment == moment; });
  return found;
}

// Whether a picture that shows from `since` 0 starts at a mark: none a
// moment before it, there a moment after
template <typename Shown> bool startsAt(const SoundMark &mark, const Shown &shown) {
  constexpr double kMoment = 0.02;
  return !shown(mark.at - kMoment) && shown(mark.at + kMoment);
}

} // namespace

TEST(PlanetSoundsTest, EachSoundStartsWithItsPicture) {
  for (const auto *pack : {&GameSoundSamples::Packs::kDesktop, &GameSoundSamples::Packs::kMade}) {
    const InUse inUse(*pack);
    for (const bool yours : {true, false})
      for (std::size_t kind = 0; kind < kGiving.size(); ++kind)
        for (const int number : {2, 3, 4, 5, 6, 8, 9, 10, 11, 12}) {
          const DiscoveryShow show = turnedOver(kGiving[kind], number, yours);
          const std::vector<SoundMark> marks = Handheld::marksOf(show);
          const Art::Face face = show.current()->face;
          const auto at = [&](double t) {
            return Discovery::at(static_cast<float>(t), show.beats());
          };
          const std::vector<SoundMark> own = marksOf(marks, kPlanets[kind]);
          ASSERT_FALSE(own.empty()) << static_cast<int>(face);
          EXPECT_TRUE(startsAt(own.front(), [&](double t) {
            return Flourish::ofPlanet(face, at(t).sinceFaceUp).count > 0;
          })) << static_cast<int>(face);
          // ...no other planet's, nor the ping
          std::size_t others = marksOf(marks, SoundMoment::Find).size();
          for (const SoundMoment planet : kPlanets)
            others += marksOf(marks, planet).size();
          EXPECT_EQ(others, own.size());
          // The ring where there is one, once the planet's has begun
          const std::vector<SoundMark> ring = marksOf(marks, SoundMoment::GoldRing);
          EXPECT_EQ(ring.empty(), Flourish::ofNumber(number, 0.2f).count == 0) << number;
          if (!ring.empty()) {
            EXPECT_TRUE(startsAt(ring.front(), [&](double t) {
              return Flourish::ofNumber(number, at(t).sinceNumber).count > 0;
            })) << number;
            EXPECT_GT(ring.front().at, own.back().at);
          }
        }
    // (a moon: the ping alone, once it faces you)
    const std::vector<SoundMark> moon = Handheld::marksOf(turnedOver(PlanetKind::Moon, 0, true));
    ASSERT_EQ(marksOf(moon, SoundMoment::Find).size(), 1u);
    for (const SoundMoment planet : kPlanets)
      EXPECT_TRUE(marksOf(moon, planet).empty());
    EXPECT_TRUE(marksOf(moon, SoundMoment::GoldRing).empty());
  }
}

// Where the sounds are carried each is played once, as it was made; on a DS,
// a few notes on the instrument, all of them sounding at once
TEST(PlanetSoundsTest, ASoundOrAFewNotes) {
  const auto playsOf = [](SoundMoment moment) {
    std::vector<Audio::PlaySound> plays;
    GameSounds sounds;
    sounds.setSend([&](const Audio::PlaySound &play) { plays.push_back(play); });
    std::vector<SoundMark> marks;
    addMarks(marks, {.at = 5, .moment = moment});
    EXPECT_EQ(marks.front().at, 5);
    for (std::size_t n = 0; n < marks.size(); ++n) {
      EXPECT_TRUE(sounds.play(marks[n].moment, 0, {.pitch = marks[n].pitch}));
      // (one after another, each at its time in the figure)
      if (n > 0) {
        EXPECT_GT(marks[n].at, marks[n - 1].at) << nameOf(moment);
        EXPECT_DOUBLE_EQ(marks[n].at, 5 + cueOf(moment).figure.notes[n].at) << nameOf(moment);
      }
    }
    return plays;
  };
  for (std::size_t i = 0; i <= kPlanets.size(); ++i) {
    const SoundMoment moment = i < kPlanets.size() ? kPlanets[i] : SoundMoment::GoldRing;
    // (a show's, so silent with Animations Off)
    EXPECT_EQ(cueOf(moment).role, SoundRole::Show) << nameOf(moment);
    {
      const InUse desktop(GameSoundSamples::Packs::kDesktop);
      const std::vector<Audio::PlaySound> plays = playsOf(moment);
      ASSERT_EQ(plays.size(), 1u) << nameOf(moment);
      EXPECT_EQ(plays[0].name, cueOf(moment).sound);
      EXPECT_FLOAT_EQ(plays[0].settings.pitch, 1);
    }
    const InUse ds(GameSoundSamples::Packs::kMade);
    const std::vector<Audio::PlaySound> plays = playsOf(moment);
    ASSERT_GE(plays.size(), 2u) << nameOf(moment);
    ASSERT_LE(plays.size(), 4u) << nameOf(moment);
    for (std::size_t n = 0; n < plays.size(); ++n) {
      EXPECT_EQ(plays[n].name, kInstrumentsNote);
      EXPECT_LT(plays[n].settings.priority, kMusicPriority); // (it gives way first)
      // (and an old planet's before the ring's, which comes after it)
      if (moment == SoundMoment::GoldRing) {
        EXPECT_GT(plays[n].settings.priority, cueOf(SoundMoment::PlanetWater).figure.priority);
      }
      EXPECT_FLOAT_EQ(plays[n].settings.pitch, pitchOfSteps(cueOf(moment).figure.notes[n].steps));
    }
  }
}

// ...and each is heard on a DS however soft the settings make it: its channel
// at some volume at every step of Sounds, a bot's with the bots softer too
TEST(PlanetSoundsTest, OnADsEachIsHeardAtTheSoftestSettings) {
  const InUse ds(GameSoundSamples::Packs::kMade);
  Audio::RecordingChannels channels;
  Audio::HardwareChannelsPlayer player(channels, {});
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
    player.load(Audio::LoadSoundImaAdpcm{
        .name = std::string(sound.name), .bytes = sound.bytes, .rate = sound.rate});
  for (std::size_t i = 0; i < kSoundMoments; ++i) {
    const auto moment = static_cast<SoundMoment>(i);
    if (moment == SoundMoment::Fanfare)
      continue; // (a tune)
    for (int step = 1; step <= SoundLevel::kLoudest; ++step)
      for (const bool quieterBots : {false, true}) {
        GameSounds sounds;
        sounds.setSettings({.sounds = {step}, .quieterBots = quieterBots});
        sounds.setSend([&](const Audio::PlaySound &play) { player.play(play, {}, {}); });
        std::vector<SoundMark> marks;
        addMarks(marks, {.moment = moment});
        for (const SoundMark &mark : marks) {
          ASSERT_TRUE(sounds.play(moment, 0, {.pitch = mark.pitch, .bot = true}));
          EXPECT_GT(channels.played().back().sample.volume, 0)
              << nameOf(moment) << " at " << step << (quieterBots ? ", bots softer" : "");
        }
        player.stopAll();
      }
  }
}

namespace {

// A note as a DS's channel played it: from when until when (till it's cut
// short, or rings out), and what tells it from another
struct Note {
  double from = 0, until = 0;
  std::uint16_t rate = 0;
  bool operator==(const Note &) const = default;
};
std::vector<Note> notesOf(const std::vector<Audio::RecordingChannels::Call> &calls) {
  using Kind = Audio::RecordingChannels::Call::Kind;
  std::vector<Note> notes;
  std::array<std::optional<std::size_t>, Audio::SoundChannels::kChannels> on;
  for (const Audio::RecordingChannels::Call &call : calls) {
    if (call.channel < 0 || (call.kind != Kind::Play && call.kind != Kind::Kill))
      continue;
    std::optional<std::size_t> &channel = on[static_cast<std::size_t>(call.channel)];
    if (channel)
      notes[*channel].until = std::min(notes[*channel].until, call.at);
    channel.reset();
    if (call.kind == Kind::Play) {
      channel = notes.size();
      const double seconds =
          static_cast<double>(Audio::ImaAdpcm::dsFrames(call.sample.bytes)) / call.sample.rate;
      notes.push_back({.from = call.at, .until = call.at + seconds, .rate = call.sample.rate});
    }
  }
  return notes;
}

// A DS playing `tune` for half a minute, planets turned over one after
// another all the while if `planets` (each with its ring of gold, a finger
// tapping), the shows at `rate`; and when each show ended
struct Played {
  std::vector<Note> notes;
  std::vector<double> ends;
};
Played playedOnADs(Tune tune, bool planets, bool yours, double rate) {
  constexpr double kSeconds = 30, kFrame = 1.0 / 60;
  using Clock = Audio::HardwareChannelsPlayer::Clock;
  double now = 0;
  const auto clock = [&] {
    return Clock::time_point{} +
           std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(now));
  };
  Audio::RecordingChannels channels;
  channels.setClock([&] { return now; });
  Audio::HardwareChannelsPlayer player(channels, {});
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
    player.load(Audio::LoadSoundImaAdpcm{
        .name = std::string(sound.name), .bytes = sound.bytes, .rate = sound.rate});
  GameSounds sounds;
  sounds.setSend([&](const Audio::PlaySound &play) { player.play(play, {}, clock()); });
  sounds.setSendTune([&](const std::optional<Audio::PlayMidiSequence> &play) {
    if (play)
      player.play(*play, {}, clock());
  });
  sounds.setSendStop([&](const Audio::StopTagged &stop) { player.stopTagged(stop.tag, clock()); });
  sounds.playMusic(tune);
  Played played;
  SoundTimeline timeline(ShowKind::Discovery);
  std::size_t shown = 0;
  std::optional<DiscoveryShow> show;
  for (int frame = 0; now < kSeconds; now = ++frame * kFrame) {
    const double t = now * rate;
    if (show && !show->moving(t))
      played.ends.push_back(now);
    if (planets && (!show || !show->moving(t)))
      show = turnedOver(kGiving[shown++ % kGiving.size()], 6, yours, t);
    if (show) {
      show->update(t, {});
      timeline.follow(show->startsAt(), Handheld::marksOf(*show), t, sounds, now);
      if (frame % 30 == 0)
        sounds.play(SoundMoment::Tap, now);
    }
    player.update(clock());
  }
  played.notes = notesOf(channels.calls());
  return played;
}

} // namespace

// The music plays every note it would without them, each ringing as long;
// and no note of a planet's rings into the next show, however quick
TEST(PlanetSoundsTest, OnADsTheMusicKeepsItsNotesAndNothingRingsOn) {
  const InUse ds(GameSoundSamples::Packs::kMade);
  const GameSoundSamples::Rendered *note = GameSoundSamples::find(kInstrumentsNote);
  ASSERT_NE(note, nullptr);
  for (const Tune tune : {Tune::Game, Tune::FinalRound}) {
    const std::vector<Note> alone = playedOnADs(tune, false, true, 1).notes;
    ASSERT_GT(alone.size(), 10u);
    for (const bool yours : {true, false})
      for (const double rate : {1.0, 2.0, 4.0}) { // (Quick, and bots at Quick with it)
        SCOPED_TRACE(testing::Message() << nameOf(tune) << ", " << (yours ? "yours" : "a bot's")
                                        << " at " << rate << "x");
        Played with = playedOnADs(tune, true, yours, rate);
        ASSERT_GT(with.ends.size(), 5u);
        for (const Note &one : alone) {
          const auto same = std::ranges::find(with.notes, one);
          ASSERT_NE(same, with.notes.end()) << "the music's at " << one.from << " s";
          with.notes.erase(same);
        }
        // (what's left: the shows' own. Each over within its fade of the end)
        for (const double end : with.ends)
          for (const Note &one : with.notes)
            if (one.from < end - 0.001 && one.rate > note->rate / 2 &&
                one.until - one.from > 0.4) { // (a note, not a tile's flick or knock)
              EXPECT_LE(one.until, end + Audio::HardwareChannelsPlayer::kFadeSeconds + 0.05)
                  << "from " << one.from << " s";
            }
      }
  }
}
