// CosmicHexBench.hpp - the -bench build's timings (COSMIC_HEX_BENCH; round
// 92). melonDS showed the DS's bots playing 24 to 27 simulated games a move,
// a DS 5: emulators don't model the caches (the BlocksDS optimisation
// guide: "measure CPU performance on hardware only"). So this times the
// bots' parts on their own, before the app starts (nothing else running),
// and shows a table to read off the screen, the same in melonDS and on a
// console, to compare line by line. Its first lines are what the DS keeps
// for the game's sounds (SoundsMemory: GameSoundsMemory_test's figures).
#pragma once

#include "SoundsMemory.hpp"

#include <CosmicHex/Art.hpp>
#include <CosmicHex/Handheld/RecipePixels.hpp>
#include <CosmicHex/Rules.hpp>
#include <GameBots/Bots.hpp>
#include <SeededRandom/Generator.hpp>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

namespace CosmicHexBench {

using Clock = std::chrono::steady_clock;
using CosmicHex::Game;
using CosmicHex::State;

// Microseconds since `start`, as a whole number (no floating point)
inline long long micros(Clock::time_point start) {
  return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
}

// One random action for whoever's turn it is (the dealer's draw for the
// dealer), applied; and the game started again once it's over
inline void step(State &state, SeededRandom::Generator &random, const State &restart) {
  if (Game::isOver(state)) {
    state = restart;
    return;
  }
  if (Game::currentPlayer(state) == GameBots::kDealer) {
    Game::apply(state, Game::dealerAction(state, random));
    return;
  }
  const std::vector<Game::Action> legal = Game::legalActions(state);
  Game::apply(state, legal[random.below(static_cast<std::uint32_t>(legal.size()))]);
}

// The timings, printed (to the console the caller set up)
inline void run() {
  std::printf("Cosmic Hex bench\n\n");
  // What the game's sounds keep in main memory
  {
    const auto kept = CosmicHex::Handheld::SoundsMemory::count();
    std::printf("sounds keep   %lld bytes\n  (%d sounds, %lld blocks)\n",
                static_cast<long long>(kept.bytes), kept.sounds,
                static_cast<long long>(kept.blocks));
  }
  // A clock read
  {
    const Clock::time_point start = Clock::now();
    long long sink = 0;
    for (int i = 0; i < 1000; ++i)
      sink += Clock::now().time_since_epoch().count() & 1;
    std::printf("clock read    %lld ns  (%lld)\n", micros(start), sink & 1);
  }
  // Copying plain memory, a block at a time (how big a State that copies
  // without allocating can afford to be)
  for (const std::size_t bytes : {std::size_t{4096}, std::size_t{16384}}) {
    std::vector<unsigned char> from(bytes, 1), to(bytes, 0);
    const Clock::time_point start = Clock::now();
    for (int i = 0; i < 100; ++i) {
      std::memcpy(to.data(), from.data(), bytes);
      from[static_cast<std::size_t>(i)] = to[bytes - 1]; // (so it isn't optimised away)
    }
    std::printf("copy %2zu KB    %lld us\n", bytes / 1024, micros(start) / 100);
  }
  // A game partway: the setup and some turns, played at random
  SeededRandom::Generator random(92);
  const State fresh = CosmicHex::newGame(4, CosmicHex::agreedRules(CosmicHex::boardR3()));
  State middle = fresh;
  for (int i = 0; i < 120; ++i)
    step(middle, random, fresh);
  // (then on to a player's real choice: the dealer's turns have no moves to
  // list, and a single move isn't searched; either timed as zero)
  for (int guard = 0; guard < 500 && (Game::currentPlayer(middle) == GameBots::kDealer ||
                                      Game::legalActions(middle).size() < 2);
       ++guard)
    step(middle, random, fresh);
  // A copy of the state (each simulated game starts with one)
  {
    const Clock::time_point start = Clock::now();
    long long sink = 0;
    for (int i = 0; i < 200; ++i) {
      State copy = middle;
      sink += copy.round;
    }
    std::printf("state copy    %lld us  (%lld)\n", micros(start) / 200, sink & 1);
  }
  // Listing the legal moves, on its own
  {
    const Clock::time_point start = Clock::now();
    std::size_t sink = 0;
    for (int i = 0; i < 200; ++i)
      sink += Game::legalActions(middle).size();
    std::printf("list moves    %lld us  (%zu)\n", micros(start) / 200, sink & 1);
  }
  // Rollout actions: list and apply, as a simulated game does
  {
    State state = middle;
    const Clock::time_point start = Clock::now();
    for (int i = 0; i < 1000; ++i)
      step(state, random, middle);
    std::printf("rollout step  %lld us\n", micros(start) / 1000);
  }
  // Drawing a picture from its recipe, as the DS does (Coarse), at the
  // size it's drawn now and twice that: a tile face (a planet) and a card's
  // icon (2:1)
  for (const int side : {32, 64}) {
    const Clock::time_point start = Clock::now();
    const auto face = CosmicHex::Handheld::recipePixels(
        CosmicHex::Art::recipeOf(CosmicHex::Art::Face::PlanetFuel), side, side,
        ScratchPadd::TextureRecipe::Smoothing::Coarse);
    const long long faceUs = micros(start);
    const Clock::time_point cardStart = Clock::now();
    const auto card = CosmicHex::Handheld::recipePixels(
        CosmicHex::Art::cardIconRecipeOf(CosmicHex::Art::Card::InterstellarCartel), side, side / 2,
        ScratchPadd::TextureRecipe::Smoothing::Coarse);
    std::printf("face %d %lld ms card %lld ms (%zu)\n", side, faceUs / 1000,
                micros(cardStart) / 1000, (face.size() + card.size()) & 1);
  }
  // The search: 20 simulated games from the middle, without and with its
  // per-phase timing (the -watch builds time each phase)
  for (const bool timed : {false, true}) {
    if (CosmicHex::Game::currentPlayer(middle) == GameBots::kDealer)
      Game::apply(middle, Game::dealerAction(middle, random));
    GameBots::Ismcts<Game> bot({.rolloutDepth = 60});
    GameBots::SearchTimes times;
    GameBots::Budget budget{.iterations = 20, .frameArenaBytes = 64 * 1024};
    if (timed)
      budget.times = &times;
    const Clock::time_point start = Clock::now();
    (void)bot.choose(middle, random, budget);
    std::printf("game, %s %lld ms\n", timed ? "timed  " : "untimed", micros(start) / 20 / 1000);
  }
  std::printf("\nDone: note these, then\nswitch off.\n");
}

} // namespace CosmicHexBench
