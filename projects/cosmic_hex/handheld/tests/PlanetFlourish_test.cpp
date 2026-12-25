// PlanetFlourish_test.cpp - each planet turning over its own way, and a 6
// or an 8's glints
#include <CosmicHex/Handheld/PlanetFlourish.hpp>

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Discovery.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <set>

using namespace CosmicHex::Handheld;
using CosmicHex::Art::Face;
namespace Scene = ScratchPadd::Scene;

namespace {
constexpr std::array kGiving{Face::PlanetMinerals, Face::PlanetFood, Face::PlanetFuel,
                             Face::PlanetWater, Face::PlanetCrystals};
constexpr float kStep = 0.01f;

bool anySeen(const Flourish::Motes &motes) {
  for (std::size_t i = 0; i < motes.count; ++i)
    if (motes.motes[i].size > 0)
      return true;
  return false;
}

// The corner of `overlay`'s triangles furthest from (x, y)
Scene::Overlay::Vertex furthestFrom(const Scene::Overlay &overlay, float x, float y) {
  return *std::ranges::max_element(overlay.triangles(), {}, [&](const Scene::Overlay::Vertex &v) {
    return std::hypot(v.x - x, v.y - y);
  });
}
} // namespace

// Every planet that gives something has a flourish, each a shape of its own
TEST(PlanetFlourish, EachGivingPlanetHasItsOwn) {
  std::set<Flourish::Shape> shapes;
  for (const Face face : kGiving) {
    const Flourish::Motes motes = Flourish::ofPlanet(face, Flourish::kSecondsPlanet / 3);
    ASSERT_GT(motes.count, 0u);
    EXPECT_TRUE(anySeen(motes));
    shapes.insert(motes.motes[0].shape);
  }
  EXPECT_EQ(shapes.size(), kGiving.size());
}

// A moon gives nothing, and deep space's finds have their own words: none
TEST(PlanetFlourish, OthersStayQuiet) {
  for (const Face face : {Face::PlanetMoon, Face::PlanetFaceDown, Face::Home, Face::FindSalvage,
                          Face::FindNothing, Face::FindPirates})
    EXPECT_EQ(Flourish::ofPlanet(face, 0.3f).count, 0u);
}

// Only the numbers that come up most glint
TEST(PlanetFlourish, OnlyASixOrAnEightGlints) {
  for (int number = 0; number <= 12; ++number)
    EXPECT_EQ(Flourish::ofNumber(number, 0.2f).count > 0, number == 6 || number == 8) << number;
}

// Nothing before it starts or once it's over, and every mote gone by then,
// not cut off
TEST(PlanetFlourish, StartsAndEndsWithNothing) {
  for (const Face face : kGiving) {
    EXPECT_FALSE(anySeen(Flourish::ofPlanet(face, -1)));
    EXPECT_FALSE(anySeen(Flourish::ofPlanet(face, 0)));
    EXPECT_FALSE(anySeen(Flourish::ofPlanet(face, Flourish::kSecondsPlanet - 1e-3f)));
    EXPECT_FALSE(anySeen(Flourish::ofPlanet(face, Flourish::kSecondsPlanet)));
  }
  EXPECT_FALSE(anySeen(Flourish::ofNumber(6, -1)));
  EXPECT_FALSE(anySeen(Flourish::ofNumber(6, Flourish::kSecondsNumber - 1e-3f)));
}

// They stay by the tile: no mote's furthest point is more than 1.65 of its
// radius from its middle, nor a number's 2 of its token's
TEST(PlanetFlourish, StaysByTheTile) {
  const auto furthest = [](const Flourish::Motes &motes) {
    float most = 0;
    for (std::size_t i = 0; i < motes.count; ++i) {
      const Flourish::Mote &mote = motes.motes[i];
      if (mote.size > 0)
        most = std::max(most, std::hypot(mote.x, mote.y) + mote.size);
    }
    return most;
  };
  for (float s = 0; s < Flourish::kSecondsPlanet; s += kStep) {
    for (const Face face : kGiving)
      EXPECT_LE(furthest(Flourish::ofPlanet(face, s)), 1.65f) << static_cast<int>(face) << " " << s;
    EXPECT_LE(furthest(Flourish::ofNumber(8, s)), 2.0f) << s;
  }
}

// A planet's motes keep off its number's token (kChipDown under the tile's
// middle, kChipRadius wide): the number is what's read
TEST(PlanetFlourish, KeepsOffTheNumbersToken) {
  for (const Face face : kGiving)
    for (float s = 0; s < Flourish::kSecondsPlanet; s += kStep) {
      const Flourish::Motes motes = Flourish::ofPlanet(face, s);
      for (std::size_t i = 0; i < motes.count; ++i) {
        const Flourish::Mote &mote = motes.motes[i];
        if (mote.size > 0) {
          EXPECT_GE(std::hypot(mote.x, mote.y - kChipDown) - mote.size, kChipRadius)
              << static_cast<int>(face) << " mote " << i << " at " << s;
        }
      }
    }
}

// A mote's tip points up the screen at turn 0 and to the right a quarter
// turn on, its size from its middle
TEST(PlanetFlourish, DrawsAMoteTurnedClockwise) {
  Flourish::Motes motes;
  motes.count = 1;
  motes.motes[0] = {.shape = Flourish::Shape::Drop, .x = 0.5f, .y = -0.5f, .size = 0.2f};
  constexpr float kRadius = 50, kMiddleX = 100 + 0.5f * kRadius, kMiddleY = 80 - 0.5f * kRadius;
  const auto tip = [&](float turn) {
    motes.motes[0].turn = turn;
    Scene::Overlay overlay;
    Flourish::draw(overlay, motes, 100, 80, kRadius);
    return furthestFrom(overlay, kMiddleX, kMiddleY); // (a drop's tip is its furthest)
  };
  const Scene::Overlay::Vertex up = tip(0), right = tip(kPi / 2);
  EXPECT_NEAR(up.x, kMiddleX, 1e-3f);
  EXPECT_NEAR(up.y, kMiddleY - 0.2f * kRadius, 1e-3f);
  EXPECT_NEAR(right.x, kMiddleX + 0.2f * kRadius, 1e-3f);
  EXPECT_NEAR(right.y, kMiddleY, 1e-3f);
}

// Both are over before the tile starts back down, a bot's quicker discovery
// too: they add no time to it
TEST(PlanetFlourish, FitsInADiscovery) {
  for (const Discovery::Beats &beats : {Discovery::kYours, Discovery::kBots}) {
    const Discovery::Moment atDown = Discovery::at(beats.toDown(), beats);
    EXPECT_GE(atDown.sinceFaceUp, Flourish::kSecondsPlanet);
    EXPECT_GE(atDown.sinceNumber, Flourish::kSecondsNumber);
    // (none before the face shows, nor before the token's down)
    EXPECT_LT(Discovery::at(beats.up, beats).sinceFaceUp, 0);
    EXPECT_LT(Discovery::at(beats.up + beats.turn, beats).sinceNumber, 0);
    // (the face shows from halfway through its turn)
    EXPECT_NEAR(Discovery::at(beats.up + beats.turn / 2, beats).sinceFaceUp, 0, 1e-5f);
  }
}

// Flat triangles, few enough for a DS (2,048 polygons a frame): 24 at most
// for each flourish (a planet's and its number's can overlap, so at most
// twice that in a frame)
TEST(PlanetFlourish, IsCheapToDraw) {
  std::size_t most = 0;
  for (float s = 0; s < Flourish::kSecondsPlanet; s += kStep) {
    for (const Face face : kGiving) {
      ScratchPadd::Scene::Overlay overlay;
      Flourish::draw(overlay, Flourish::ofPlanet(face, s), 100, 100, 50);
      most = std::max(most, overlay.triangles().size() / 3);
    }
    ScratchPadd::Scene::Overlay overlay;
    Flourish::draw(overlay, Flourish::ofNumber(6, s), 100, 100, 20);
    most = std::max(most, overlay.triangles().size() / 3);
  }
  EXPECT_GT(most, 0u);
  EXPECT_LE(most, 24u);
}
