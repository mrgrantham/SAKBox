// Short whole games played through the app's own shows and touch panel,
// player 0 by the scripted player (ScriptedGame), each show logged
// (ShowLog): many seeds a run, each game under the agreed rules but for a
// home exhausted at 4 points and the win at 8 (ScriptedRuns' shortGame).
// Each test keeps a cause of shows cut short or skipped, found by these
// runs, from coming back (the README's "Scripted play"). The other paces
// are ScriptedGamePaces_test's, the full-length games
// ScriptedGameLong_test's (run by hand)
#include "ScriptedRuns.hpp"

#include <CosmicHex/Handheld/Tips.hpp>
#include <CosmicHex/Rules.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace CosmicHex::Handheld;
using namespace CosmicHex::Handheld::Testing;

namespace {

using Cut = ShowLog::Cut;

// The games: player 0 playing, at the Full pace, played once for all the
// tests
class ShortGamesTest : public testing::Test {
protected:
  static constexpr std::uint64_t kFirstSeed = 1;
  static constexpr int kSeeds = 32;

  static void SetUpTestSuite() { runs_ = playAll(shortGames(kFirstSeed, kSeeds)); }
  static void TearDownTestSuite() { runs_.clear(); }

  // No show of `kind` cut short or skipped unasked, in any game
  static void expectNoneUnasked(ShowKind kind) {
    for (const PlayedGame &run : runs_)
      EXPECT_EQ(unasked(*run.game, kind), "") << nameOf(run.settings);
  }

  static std::vector<PlayedGame> runs_;
};

std::vector<PlayedGame> ShortGamesTest::runs_;

} // namespace

// Every game ends as a game does, by the rules' own win at the short
// games' points, through taps and buttons alone
TEST_F(ShortGamesTest, EachGameEndsByTheWin) {
  for (const PlayedGame &run : runs_) {
    EXPECT_EQ(endedByTheWin(*run.game), "") << nameOf(run.settings);
    EXPECT_EQ(run.game->table().state().settings.winPoints, kShortWinPoints);
    EXPECT_GT(run.game->inputs(), 20) << nameOf(run.settings);
  }
}

// The short games' other setting is played: homes are exhausted on the way
TEST_F(ShortGamesTest, HomesAreExhaustedOnTheWay) {
  int exhausted = 0;
  for (const PlayedGame &run : runs_)
    for (const CosmicHex::Planet &planet : run.game->table().state().planets)
      exhausted += planet.formerHomeOf >= 0 ? 1 : 0;
  EXPECT_GT(exhausted, kSeeds);
}

// A home's pay and a discovery came in one state at the start (the ship
// placed turned over an anomaly; the first turn's home die rolled): each
// was timed as it came, the discovery drawn over the die, and the die,
// spinning unseen, appeared half done when the discovery went (the user's
// "the home die just appears"). Shows now take the stage in turn
TEST_F(ShortGamesTest, AHomesPayNeverPlaysUnderADiscovery) {
  expectNoneUnasked(ShowKind::HomePay);
  expectNoneUnasked(ShowKind::Discovery);
}

// Every sound in line with its show (soundsOutOfLine: the dice's throw at
// their start and their roll within them, each card's flip within its
// show), and every touch answered at once, a tap or a "no"
TEST_F(ShortGamesTest, TheSoundsLineUpWithTheShows) {
  for (const PlayedGame &run : runs_) {
    const SoundLog &sounds = run.game->sounds();
    EXPECT_EQ(soundsOutOfLine(run.game->log(), sounds, 2 * run.settings.frameSeconds),
              std::vector<std::string>{})
        << nameOf(run.settings);
    EXPECT_GE(sounds.count(SoundMoment::Tap) + sounds.count(SoundMoment::No),
              static_cast<std::size_t>(run.game->taps()))
        << nameOf(run.settings);
    EXPECT_GT(sounds.count(SoundMoment::DiceKnock), sounds.count(SoundMoment::DiceThrow))
        << nameOf(run.settings);
  }
}

// The dice were thrown with a discovery still to come (it waited for the
// banners), and it then covered them as they rolled: the dice now wait for
// the shows before them, and a show waits for dice that are out
TEST_F(ShortGamesTest, TheDiceAreNeverThrownUnderAShow) { expectNoneUnasked(ShowKind::Dice); }

// A card played came while a discovery showed: it played under it, unseen
TEST_F(ShortGamesTest, ACardPlayedWaitsForTheStage) { expectNoneUnasked(ShowKind::CardPlay); }

// The game's clock paused whenever a show held the table, so a banner
// froze half across and sat hidden under the show; and the table, held
// only once a show started, made its next move meanwhile, whose banner
// went under the show or cut the last one short. The table is now held
// from the moment a move brings something to show, banners follow each
// other on one band, and a banner waits for a show that has the stage
TEST_F(ShortGamesTest, BannersAreSeenWhole) { expectNoneUnasked(ShowKind::Banner); }

// The table moved every 0.6 s while the pieces took 0.85 s to land; and
// the dealer's draws after your move (a planet a ship reached turned over)
// came as a state of their own: either cut the last move's flight or
// landing short. The table now waits for the board to settle, your move
// waits for the pieces to land, and the draws come with the move
TEST_F(ShortGamesTest, ThePiecesLandBeforeTheNextMove) { expectNoneUnasked(ShowKind::Pieces); }

// Your cards gained showed once a game: the hand's show never let itself
// start again
TEST_F(ShortGamesTest, YourCardsGainedShowEveryTime) {
  for (const PlayedGame &run : runs_) {
    std::size_t hands = 0;
    for (const ShowLog::Entry &entry : run.game->log().entries())
      hands += entry.kind == ShowKind::Hand && entry.seenSeconds > 0 ? 1 : 0;
    EXPECT_GT(hands, 3u) << nameOf(run.settings);
  }
  expectNoneUnasked(ShowKind::Hand);
}

// Every show seen whole unless the player skipped it
TEST_F(ShortGamesTest, NoShowIsCutShortUnasked) {
  for (const PlayedGame &run : runs_)
    EXPECT_EQ(unasked(*run.game), "") << nameOf(run.settings);
}

// Seeds whose shows were cut short unasked (found by scripted_play's
// sweeps of short games: README, "Scripted play"), the player's own choices
// meeting a show still to come. A show paused for a move gave the stage
// away (GameShows::onStage counted only what moved); each show on the stage
// now keeps it until it's done, pauses and all, and what's still to come
// behind one paused for a move doesn't hold the table
//   - the star's choice: a tile turned over earlier took the stage over the
//     home's die waiting for it (seeds 34 and 50; the full-length game's
//     seed 50 too), and the choice's banner then started under that tile
//   - the roll's prompt: it started over a tile turned over (seed 101)
//   - salvage's last pick: the next placer's banner started in the pause
//     between its cards, which then flew over it (seeds 104, 112)
//   - at the Quick pace, the star's choice (seeds 65, 67, 155), and a
//     turn's banner under a tile turned over (seed 149)
TEST(ShortGamesKnownTest, ShowsOnceCutShortArePlayedWhole) {
  std::vector<ScriptedGameSettings> games = shortGames(34, 1);
  for (const std::uint64_t seed : {50, 101, 104, 112})
    games.push_back(shortGames(seed, 1).front());
  for (const std::uint64_t seed : {65, 67, 149, 155})
    games.push_back(shortGames(seed, 1, {.animations = Animations::Quick}).front());
  for (const PlayedGame &run : playAll(games))
    EXPECT_EQ(unasked(*run.game), "") << nameOf(run.settings);
}

// An offer to you arriving as a person answers it: once its banner has
// been read and its trade screen has come down (seed 2's offers). The
// scripted player answered the moment the trade room opened, before the
// screen came down: its B (declining) ended the banner in the frame it came
// in, a flash of 40 ms ("CYGNUS OFFERS A TRADE"), and its A did too
TEST(ShortGamesKnownTest, AnOffersBannerIsReadBeforeItsAnswered) {
  ScriptedGame game(shortGame({.seed = 2}));
  int offers = 0;
  bool answering = false;
  game.onFrame([&](ScriptedGame &g) {
    const bool now =
        g.screen().mode() == BottomScreen::Mode::Trade && g.screen().trade().answering();
    offers += now && !answering ? 1 : 0;
    answering = now;
  });
  game.run();
  EXPECT_GT(offers, 0);
  // (never B: the player isn't impatient, and answers once the banner's gone)
  for (const ShowLog::Entry &entry : game.log().entries())
    if (entry.kind == ShowKind::Banner) {
      EXPECT_FALSE(entry.skipPressed) << entry.startedAt << " s: " << entry.note;
      EXPECT_GE(entry.seenSeconds, entry.movingSeconds - 0.05) << entry.startedAt << " s";
    }
}

// A touch or a button (but B) on the touch panel as an offer's trade
// screen comes down only puts it in place, as the app's touch panel has it:
// the offer's banner sweeps on, its words still to read. It ended every
// show as B does, the banner too, in the frame it came in
TEST(ShortGamesKnownTest, ATouchAsAnOfferArrivesLeavesItsBannerSweeping) {
  ScriptedGame game(shortGame({.seed = 2}));
  std::optional<double> touched;
  bool sweptOn = false;
  game.onFrame([&](ScriptedGame &g) {
    const double now = g.shows().gameNow();
    if (!touched && g.shows().tradeArrival().moving(now) &&
        g.screen().mode() == BottomScreen::Mode::Trade) {
      touched = now;
      g.apply({.kind = ScriptedInput::Kind::Press, .key = BottomScreen::Key::Confirm});
      EXPECT_FALSE(g.shows().tradeArrival().moving(now)); // (in place)
      EXPECT_TRUE(g.shows().banner().showing(now));
    }
    if (touched && !sweptOn && now >= *touched + 1)
      sweptOn = g.shows().banner().showing(now);
  });
  while (!touched && game.frame()) {
  }
  ASSERT_TRUE(touched.has_value());
  for (int frame = 0; frame < 90 && game.frame(); ++frame) {
  }
  EXPECT_TRUE(sweptOn);
  EXPECT_EQ(game.tradeScreensPutInPlace(), 1);
}

// A choice the rules ask of the player (the star's resource, salvage's,
// the cards to keep) opens on the touch panel only once the shows it
// follows have played (the user's: the star's choice came up while the
// home's die still spun to it), and the choices did open
TEST_F(ShortGamesTest, NoChoiceOpensBeforeItsShow) {
  int opened = 0;
  for (const PlayedGame &run : runs_) {
    opened += run.game->choicesOpened();
    EXPECT_EQ(run.game->choicesBeforeTheirShows(), std::vector<std::string>{})
        << nameOf(run.settings);
  }
  EXPECT_GT(opened, kSeeds);
}

// A seed plays the same game every time (a failing seed reproduces): the
// table's moves, the player's inputs and every show's timing
TEST_F(ShortGamesTest, ASeedPlaysTheSameGameAgain) {
  const PlayedGame &first = runs_.front();
  const auto again = played(first.settings);
  EXPECT_EQ(again->table().history(), first.game->table().history());
  EXPECT_EQ(again->inputs(), first.game->inputs());
  EXPECT_EQ(again->seconds(), first.game->seconds());
  ASSERT_EQ(again->log().entries().size(), first.game->log().entries().size());
  for (std::size_t i = 0; i < again->log().entries().size(); ++i) {
    const ShowLog::Entry &a = again->log().entries()[i], &b = first.game->log().entries()[i];
    EXPECT_EQ(a.kind, b.kind) << "show " << i;
    EXPECT_EQ(a.startedAt, b.startedAt) << "show " << i;
    EXPECT_EQ(a.seenSeconds, b.seenSeconds) << "show " << i;
    EXPECT_EQ(a.cut(), b.cut()) << "show " << i;
  }
}

// The first-time tips show as a new player meets them (your roll, a build,
// a find, a card played) and the player closes each, the game going on to
// its win: they never stall it
TEST_F(ShortGamesTest, TheTipsShowAndNeverStallTheGame) {
  int finds = 0, cards = 0;
  for (const PlayedGame &run : runs_) {
    const Tips &tips = run.game->shows().tips();
    EXPECT_TRUE(tips.seen(Tip::Roll)) << nameOf(run.settings);
    EXPECT_TRUE(tips.seen(Tip::Build)) << nameOf(run.settings);
    finds += tips.seen(Tip::Find) ? 1 : 0;
    cards += tips.seen(Tip::Card) ? 1 : 0;
    EXPECT_EQ(endedByTheWin(*run.game), "") << nameOf(run.settings);
  }
  EXPECT_GT(finds, 0);
  EXPECT_GT(cards, 0);
}
