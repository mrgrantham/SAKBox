// Short whole games (ScriptedGame_test's) at the other paces: Quick
// animations, quick bots, a DS's slower frames, four bots watched, three
// and four people passing the console round, and an impatient player
// pressing B while things animate. Every show is seen whole unless
// the player skipped it, and B never skips a show still to come (the
// README's "Scripted play"); every sound in line with its show, and with
// Animations Off only the results and the touches sound (the README's
// Sound)
#include "ScriptedRuns.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

using namespace CosmicHex::Handheld;
using namespace CosmicHex::Handheld::Testing;

namespace {

constexpr int kSeedsAPace = 5;

std::vector<PlayedGame> playedAt(std::uint64_t firstSeed, const ScriptedGameSettings &pace) {
  return playAll(shortGames(firstSeed, kSeedsAPace, pace));
}

void expectSeenWhole(const std::vector<PlayedGame> &runs) {
  for (const PlayedGame &run : runs) {
    EXPECT_EQ(endedByTheWin(*run.game), "") << nameOf(run.settings);
    EXPECT_EQ(unasked(*run.game), "") << nameOf(run.settings);
    EXPECT_EQ(soundsOutOfLine(run.game->log(), run.game->sounds(), 2 * run.settings.frameSeconds),
              std::vector<std::string>{})
        << nameOf(run.settings);
  }
}

} // namespace

// Twice as fast: the shows' own clock at Quick's pace
TEST(ScriptedGamePacesTest, QuickAnimations) {
  expectSeenWhole(playedAt(1, {.animations = Animations::Quick}));
}

// Bots Quick: a bot's turn twice as fast (its shows, its thinking, the
// table's time between its moves), yours as it is; every show still seen
// whole, and the games shorter than the same seeds' at Normal
TEST(ScriptedGamePacesTest, QuickBots) {
  const std::vector<PlayedGame> quick = playedAt(21, {.bots = Bots::Quick});
  expectSeenWhole(quick);
  const std::vector<PlayedGame> normal = playedAt(21, {});
  double quickSeconds = 0, normalSeconds = 0;
  for (std::size_t i = 0; i < quick.size(); ++i) {
    quickSeconds += quick[i].game->seconds();
    normalSeconds += normal[i].game->seconds();
  }
  EXPECT_LT(quickSeconds, normalSeconds * 0.85);
}

// A DS's frames, often 20 a second rather than 60
TEST(ScriptedGamePacesTest, ADSsSlowerFrames) {
  expectSeenWhole(playedAt(6, {.frameSeconds = 1.0 / 20}));
}

// Four bots, watched: no player's moves to wait for
TEST(ScriptedGamePacesTest, Watched) { expectSeenWhole(playedAt(11, {.people = 0})); }

// Pass-and-play: three people passing the console round, a bot in the last
// seat. The console passed before each person's move but never for the
// bot's, no state the screens got showing another's cards, and every show
// seen whole and no stall as in a game of one
TEST(ScriptedGamePacesTest, ThreePeoplePassingTheConsole) {
  const std::vector<PlayedGame> runs = playedAt(36, {.people = 3});
  expectSeenWhole(runs);
  for (const PlayedGame &run : runs) {
    EXPECT_GT(run.game->passes(), 10) << nameOf(run.settings);
    EXPECT_EQ(run.game->secretsShown(), std::vector<std::string>{}) << nameOf(run.settings);
    EXPECT_EQ(run.game->stalls(), 0) << nameOf(run.settings);
  }
}

// Four people and no bots: the scripted player in every seat, building and
// trading well enough that every game ends by the win, as with bots
TEST(ScriptedGamePacesTest, FourPeopleAndNoBots) {
  const std::vector<PlayedGame> runs = playedAt(41, {.people = 4});
  expectSeenWhole(runs);
  for (const PlayedGame &run : runs) {
    EXPECT_EQ(run.game->secretsShown(), std::vector<std::string>{}) << nameOf(run.settings);
    EXPECT_EQ(run.game->stalls(), 0) << nameOf(run.settings);
  }
}

// B jumped the shows' clock past every show's end, so a home's pay
// waiting for the banner B skipped was skipped too, its die never seen.
// Shows still to come now start afresh after a skip
TEST(ScriptedGamePacesTest, SkippingWhatAnimatesLeavesWhatsToCome) {
  const std::vector<PlayedGame> runs = playedAt(16, {.impatience = 10});
  for (const PlayedGame &run : runs)
    EXPECT_EQ(run.game->log().count(ShowLog::Cut::SkippedQueued), 0u) << nameOf(run.settings);
  expectSeenWhole(runs);
}

// Animations Off: every roll's result sounds, and every touch is answered,
// but none of the shows' small sounds (each show is at its end at once)
TEST(ScriptedGamePacesTest, AnimationsOffSoundsOnlyResults) {
  for (const PlayedGame &run : playedAt(26, {.animations = Animations::Off})) {
    const SoundLog &sounds = run.game->sounds();
    EXPECT_GT(sounds.count(SoundMoment::RollResult), 0u) << nameOf(run.settings);
    EXPECT_GE(sounds.count(SoundMoment::Tap) + sounds.count(SoundMoment::No),
              static_cast<std::size_t>(run.game->taps()))
        << nameOf(run.settings);
    for (const SoundLog::Entry &entry : sounds.entries())
      EXPECT_NE(cueOf(entry.moment).role, SoundRole::Show)
          << nameOf(entry.moment) << " at " << entry.at << ", " << nameOf(run.settings);
  }
}

// Quieter bots: a watched game (every turn a bot's) sounds as it does
// without, the same sounds at the same moments, its shows' softer
TEST(ScriptedGamePacesTest, QuieterBotsSoundSofter) {
  const std::vector<PlayedGame> loud = playedAt(31, {.people = 0});
  const std::vector<PlayedGame> quiet = playedAt(31, {.people = 0, .quieterBots = true});
  for (std::size_t g = 0; g < loud.size(); ++g) {
    const auto &a = loud[g].game->sounds().entries(), &b = quiet[g].game->sounds().entries();
    ASSERT_EQ(a.size(), b.size()) << nameOf(quiet[g].settings);
    std::size_t softer = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
      EXPECT_EQ(a[i].moment, b[i].moment);
      EXPECT_LE(b[i].volume, a[i].volume + 1e-6f);
      softer += b[i].volume < a[i].volume * (kQuieterBots + 0.01f) ? 1 : 0;
    }
    EXPECT_GT(softer, a.size() * 9 / 10) << nameOf(quiet[g].settings); // (all but the start's)
  }
}
