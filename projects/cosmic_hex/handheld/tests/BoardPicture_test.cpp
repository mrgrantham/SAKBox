// The flat board: tiles where the hex grid puts them, each touch finding its
// hex (and a corner, close to one), zooming and panning kept in bounds. The
// picture is also written out (bazel's test outputs) to look at.
#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/PlatformProfile.hpp>
#include <CosmicHex/Handheld/RecipePixels.hpp>
#include <GameBots/Bots.hpp>
#include <ScratchPadd/TextureRecipe/TextureRecipe.hpp>
#include <SeededRandom/Generator.hpp>

#include <ScratchPadd/MemoryStats.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using TestPictures::writeOut;
namespace Scene = ScratchPadd::Scene;

namespace {
State aGame() { return newGame(4, agreedRules(boardR3())); }

} // namespace

TEST(BoardPictureTest, TheWholeBoardFitsAndTouchesFindTheirHex) {
  const State state = aGame();
  BoardPicture picture(320, 240);
  picture.draw(state);
  writeOut(picture, "board_zoom1.ppm");
  for (const Planet &planet : state.planets) {
    const auto at = picture.where(planet.hex);
    ASSERT_GE(at.x, 0);
    ASSERT_LT(at.x, 320);
    ASSERT_GE(at.y, 0);
    ASSERT_LT(at.y, 240);
    const auto spot = picture.at(static_cast<int>(at.x), static_cast<int>(at.y));
    ASSERT_TRUE(spot.has_value());
    if (spot) {
      EXPECT_EQ(spot->hex, planet.hex);
    }
  }
  // A touch anywhere picks the corner nearest it: on a corner,
  // and a little way in from each of a hex's corners towards its middle
  const Hex hex = state.planets[0].hex;
  const HexGrid::Point middle = picture.where(hex);
  for (int i = 0; i < 6; ++i) {
    const Corner corner = HexGrid::corner(hex, i);
    const HexGrid::Point c = picture.where(corner);
    for (const float in : {0.0f, 0.4f}) {
      const auto spot = picture.at(static_cast<int>(std::lround(c.x + (middle.x - c.x) * in)),
                                   static_cast<int>(std::lround(c.y + (middle.y - c.y) * in)));
      ASSERT_TRUE(spot.has_value());
      if (spot) {
        EXPECT_EQ(cornerNumber(spot->corner), cornerNumber(corner)) << "corner " << i << ", " << in;
      }
    }
  }
  // A corner on the board's rim, touched a little way out from it (the
  // hexes there off the board): still that corner
  const Hex rim{4, -2}, out{5, -3}; // (out: the rim hex's neighbour off the board)
  for (int i = 0; i < 6; ++i) {
    const Corner corner = HexGrid::corner(rim, i);
    const auto touching = HexGrid::hexesTouching(corner);
    if (std::find(touching.begin(), touching.end(), out) == touching.end())
      continue;
    const HexGrid::Point c = picture.where(corner), away = picture.where(out);
    const auto spot = picture.at(static_cast<int>(std::lround(c.x + (away.x - c.x) * 0.15f)),
                                 static_cast<int>(std::lround(c.y + (away.y - c.y) * 0.15f)));
    ASSERT_TRUE(spot.has_value()) << "rim corner " << i;
    if (spot) {
      EXPECT_EQ(cornerNumber(spot->corner), cornerNumber(corner)) << "rim corner " << i;
      EXPECT_LE(HexGrid::length(spot->hex), 4);
    }
  }
  // Off the board: nothing
  EXPECT_FALSE(picture.at(2, 2).has_value());
}

TEST(BoardPictureTest, ZoomingEnlargesAndPanningStaysInBounds) {
  const State state = aGame();
  BoardPicture picture(320, 240);
  const auto near = picture.where(Hex{1, 0}), centre = picture.where(Hex{0, 0});
  picture.setZoom(2);
  const auto near2 = picture.where(Hex{1, 0}), centre2 = picture.where(Hex{0, 0});
  EXPECT_NEAR(near2.x - centre2.x, 2 * (near.x - centre.x), 1);
  picture.pan(100000, 0); // as far as it goes, and no further
  const float limit = picture.where(Hex{0, 0}).x;
  picture.pan(1, 0);
  EXPECT_FLOAT_EQ(picture.where(Hex{0, 0}).x, limit);
  picture.draw(state);
  writeOut(picture, "board_zoom2_panned.ppm");
  picture.setZoom(1); // back to the whole board, centred
  EXPECT_FLOAT_EQ(picture.where(Hex{0, 0}).x, 160);
}

// A turned-over planet shows its number chip over its face's
// lower part (cream at the chip's top); a face-down one doesn't
TEST(BoardPictureTest, TurnedOverPlanetsShowTheirNumberChips) {
  State state = aGame();
  int number = 2;
  for (Planet &planet : state.planets) {
    if (planet.homeOf >= 0) // (the homes: no number)
      continue;
    planet.flipped = true;
    planet.kind = PlanetKind::AsteroidBelt;
    planet.number = number;
    number = number == 6 ? 8 : number == 12 ? 2 : number + 1;
  }
  BoardPicture picture(320, 240);
  picture.setZoom(3);
  picture.draw(state);
  writeOut(picture, "board_chips_zoom3.ppm");
  BoardPicture whole(320, 240);
  whole.draw(state);
  writeOut(whole, "board_chips_zoom1.ppm");
  // A hex's size (centre to corner) from two neighbours' centres
  const auto a = whole.where(Hex{0, 0}), b = whole.where(Hex{1, 0});
  const float size = std::hypot(b.x - a.x, b.y - a.y) / std::sqrt(3.0f);
  // Every turned-over planet: its chip's left side, halfway down (clear of
  // its digits and dots), cream
  int checked = 0;
  for (const Planet &planet : state.planets) {
    if (chipOf(planet) == 0)
      continue;
    const auto at = whole.where(planet.hex);
    const int x = static_cast<int>(std::lround(at.x - (0.6f * kChipRadius * size)));
    const int y = static_cast<int>(std::lround(at.y + (kChipDown * size)));
    const auto colour =
        whole.pixels()[(static_cast<std::size_t>(y) * 320) + static_cast<std::size_t>(x)];
    EXPECT_GT(colour.r, 200) << "planet at " << planet.hex.q << "," << planet.hex.r;
    ++checked;
  }
  EXPECT_GT(checked, 10);
  // Face down again: no chips
  for (Planet &planet : state.planets)
    planet.flipped = planet.homeOf >= 0;
  for (const Planet &planet : state.planets)
    EXPECT_EQ(chipOf(planet), 0);
}

// Preparing the faces a step at a time (in spare frames, so the
// DS's first map doesn't stall) draws the same picture as drawing at once
TEST(BoardPictureTest, PreparingAheadDrawsTheSamePicture) {
  const State state = aGame();
  BoardPicture atOnce(256, 192), ahead(256, 192);
  int steps = 0;
  while (!ahead.prepare())
    ++steps;
  EXPECT_GT(steps, 10);         // (one face or chip a step)
  EXPECT_TRUE(ahead.prepare()); // (and done)
  atOnce.draw(state);
  ahead.draw(state);
  EXPECT_EQ(atOnce.pixels(), ahead.pixels());
}

// Zooming shows at once: just after setZoom, before any face is
// drawn at the new size, the map shows the whole board's faces scaled up
// (a planet's middle isn't the empty space's colour); it's ready, sharp,
// once prepare() has drawn this zoom's
TEST(BoardPictureTest, ZoomingShowsAtOnceThenSharpens) {
  const State state = aGame();
  BoardPicture picture(320, 240);
  picture.draw(state);
  EXPECT_TRUE(picture.ready());
  picture.setZoom(2);
  EXPECT_FALSE(picture.ready());
  picture.draw(state);
  // The stand-in: nearly the same as the sharp picture drawn after (most
  // pixels within a little of it), only blockier
  const std::vector<ScratchPadd::Scene::Colour> standIn = picture.pixels();
  int frames = 0;
  while (!picture.prepare())
    ++frames;
  EXPECT_TRUE(picture.ready());
  EXPECT_GT(frames, 10); // (a face or chip a frame)
  picture.draw(state);
  int close = 0;
  for (std::size_t p = 0; p < standIn.size(); ++p) {
    const auto &a = standIn[p], &b = picture.pixels()[p];
    close += std::abs(a.r - b.r) < 48 && std::abs(a.g - b.g) < 48 && std::abs(a.b - b.b) < 48;
  }
  EXPECT_GT(close, static_cast<int>(standIn.size() * 9 / 10));
}

// Drawing only what changed gives the same picture as drawing
// it all, pixel for pixel: through two whole games of bots' moves, with
// marks coming and going, the zoom changing (and its faces sharpening),
// panning, and areas drawn over (as the buttons are) asked for again
TEST(BoardPictureTest, DrawingWhatChangedMatchesDrawingItAll) {
  for (const std::uint64_t seed : {3u, 17u}) {
    State state = newGame(4, agreedRules(boardR3(), 4));
    SeededRandom::Generator random(seed);
    BoardPicture kept(256, 192), fresh(256, 192);
    int compared = 0, small = 0;
    for (int step = 0; step < 3000 && state.winner < 0; ++step) {
      const auto legal = Game::legalActions(state);
      Game::apply(state, Game::currentPlayer(state) == GameBots::kDealer
                             ? Game::dealerAction(state, random)
                             : legal[random.below(static_cast<std::uint32_t>(legal.size()))]);
      if (step % 4 != 0)
        continue;
      BoardPicture::Marks marks;
      if (step % 3 == 0 && !state.stations.empty())
        marks.corners.push_back(state.stations.back().at);
      if (step % 5 == 0 && !state.planets.empty())
        marks.hex = state.planets[static_cast<std::size_t>(step / 5) % state.planets.size()].hex;
      if (step % 140 == 0) {
        kept.setZoom(1 + (step / 140) % 3);
        kept.pan(static_cast<float>(step % 30) - 15, 0);
      }
      if (step % 11 == 0)
        for (int i = 0; i < 6; ++i)
          kept.prepare(); // (a zoomed face or two sharpening now and then)
      if (step % 13 == 0) {
        // Something drawn over the picture, then its area asked for again
        auto pixels = kept.pixelsToDrawOver();
        for (int y = 170; y < 190; ++y)
          for (int x = 4; x < 26; ++x)
            pixels[static_cast<std::size_t>(y) * 256 + static_cast<std::size_t>(x)] = {255, 0, 255,
                                                                                       255};
        kept.redrawNext({4, 170, 22, 20});
      }
      kept.draw(state, marks);
      // The same from scratch: a new picture, at the same zoom and pan
      fresh = BoardPicture(256, 192);
      fresh.setZoom(kept.zoom());
      fresh.pan(kept.where(Hex{0, 0}).x - fresh.where(Hex{0, 0}).x,
                kept.where(Hex{0, 0}).y - fresh.where(Hex{0, 0}).y);
      // (compared once the zoom's faces are all sharp: part way, the fresh
      // picture couldn't stand in the same ones)
      if (!kept.ready())
        continue;
      fresh.draw(state, marks); // (what's on screen: the faces to draw sharp)
      while (!fresh.prepare()) {
      }
      fresh.draw(state, marks);
      ++compared;
      int area = 0;
      for (const auto &a : kept.changed())
        area += a.width * a.height;
      small += area < 256 * 192 / 2;
      ASSERT_EQ(kept.pixels(), fresh.pixels()) << "seed " << seed << ", step " << step;
    }
    EXPECT_GT(compared, 50);
    EXPECT_GT(small, compared / 2); // (most draws changed less than half the picture)
  }
}

// A station and a colony on the map as the board's pieces from the side
// (BoardPicture::standing, as the Mac's dock has them): a colony taller than
// a station, its roof narrower than its body, a station as wide at its top as
// at its foot; at a DS's whole board (zoom 1, its smallest) and closer.
// They were a square and a bigger square, alike at a glance
TEST(BoardPictureTest, AColonyStandsTallerThanAStation) {
  for (int zoom = 1; zoom <= BoardPicture::kMostZoom; ++zoom) {
    State state = aGame();
    const Corner stationAt = HexGrid::corner(Hex{0, 0}, 0),
                 colonyAt = HexGrid::corner(Hex{0, 0}, 3);
    state.stations = {Station{.at = stationAt, .owner = 0, .colony = false},
                      Station{.at = colonyAt, .owner = 0, .colony = true}};
    state.ships.clear();
    BoardPicture picture(256, 192);
    picture.setZoom(zoom);
    picture.draw(state);
    const Scene::Colour colour = BoardColours::ofPlayer(0);
    const BoardPicture::Pixel yours = ScratchPadd::pixelOf<BoardPicture::Pixel>(colour);
    struct Extent {
      int top = -1, foot = -1, topWide = 0, footWide = 0;
    };
    const auto extentAt = [&](Corner corner) {
      const HexGrid::Point c = picture.where(corner);
      const int reach = 6 + 4 * zoom;
      Extent e;
      for (int y = static_cast<int>(c.y) - 2 * reach; y < static_cast<int>(c.y) + reach; ++y) {
        int wide = 0;
        for (int x = static_cast<int>(c.x) - reach; x < static_cast<int>(c.x) + reach; ++x)
          if (x >= 0 && y >= 0 && x < 256 && y < 192)
            wide +=
                picture.pixels()[static_cast<std::size_t>(y) * 256 + static_cast<std::size_t>(x)] ==
                        yours
                    ? 1
                    : 0;
        if (wide == 0)
          continue;
        if (e.top < 0)
          e.top = y, e.topWide = wide;
        e.foot = y, e.footWide = wide;
      }
      return e;
    };
    const Extent station = extentAt(stationAt), colony = extentAt(colonyAt);
    ASSERT_GE(station.top, 0) << "zoom " << zoom;
    ASSERT_GE(colony.top, 0) << "zoom " << zoom;
    EXPECT_EQ(station.topWide, station.footWide) << "zoom " << zoom;
    EXPECT_LT(colony.topWide, colony.footWide) << "zoom " << zoom;
    EXPECT_GE(colony.foot - colony.top, station.foot - station.top + 2) << "zoom " << zoom;
    if (zoom == 1)
      writeOut(picture, "map_colony_station_ds.ppm");
  }
}

// Every mark at every corner (a placement's preview, a colony's or a ship's,
// the corner dots, the outlined hex), at every zoom and panned to each
// edge: all drawn inside the picture (on a DS, a preview drawn zoomed in
// wrote past it and the game stopped)
TEST(BoardPictureTest, MarksAnywhereStayInsideThePicture) {
  const State state = aGame();
  BoardPicture picture(256, 192);
  for (int zoom = 1; zoom <= BoardPicture::kMostZoom; ++zoom)
    for (const auto &pan : {std::pair{-1000.0f, -1000.0f},
                            {1000.0f, 1000.0f},
                            {0.0f, 0.0f},
                            {-1000.0f, 1000.0f},
                            {1000.0f, -1000.0f}}) {
      picture.setZoom(zoom);
      picture.pan(pan.first, pan.second);
      for (const Corner corner : boardCorners()) {
        BoardPicture::Marks marks;
        marks.preview = BoardPicture::Marks::Preview{corner, 1, (corner.index % 2) == 0};
        marks.corners.push_back(corner);
        marks.hex = corner.hex;
        marks.pointer = corner;
        picture.draw(state, marks);
      }
    }
  SUCCEED();
}

// A ship points the same way on the flat board as on the top screen's 3D
// board: nose first the way it flew in (BoardMotion's heading at rest), its
// dart's back corners behind it. The flat board's darts all pointed up,
// whatever the 3D ships did (the user's); the blockade the same
TEST(BoardPictureTest, ShipsFaceTheWayThe3DBoardHasThem) {
  State before = aGame();
  const Corner from = HexGrid::corner(Hex{0, 0}, 0), to = HexGrid::corner(Hex{0, 0}, 1);
  before.ships = {Ship{1, Hex{}, false, from}};
  State after = before;
  after.ships[0].corner = to;
  const BoardMotion motion(before, after);
  const float heading = motion.restingHeading(0);
  // (the 3D heading points along the flight, near enough: the arc bows)
  const auto way = BoardPieces::at(to) - BoardPieces::at(from);
  const float along =
      (std::cos(heading) * way.x - std::sin(heading) * way.z) / std::hypot(way.x, way.z);
  ASSERT_GT(along, 0.9f);
  BoardPicture picture(320, 240);
  picture.setZoom(BoardPicture::kMostZoom);
  picture.draw(after, {.shipHeadings = {motion.restingHeading(0)}});
  writeOut(picture, "ship_heading.ppm");
  // On the flat board, x is the 3D board's x and y its z: ahead is
  // (cos, -sin). Ahead of the middle and off to its side is outside the
  // dart; behind it and as far to the side is inside, by its back corners
  const HexGrid::Point c = picture.where(to);
  const float r =
      0.3f * (picture.where(Hex{1, 0}).x - picture.where(Hex{0, 0}).x) / std::sqrt(3.0f);
  const HexGrid::Point ahead{std::cos(heading), -std::sin(heading)}, side{-ahead.y, ahead.x};
  const auto colourAt = [&](float forward, float across) {
    const auto x = static_cast<int>(std::floor(c.x + (ahead.x * forward + side.x * across) * r));
    const auto y = static_cast<int>(std::floor(c.y + (ahead.y * forward + side.y * across) * r));
    return picture.pixels()[(static_cast<std::size_t>(y) * 320) + static_cast<std::size_t>(x)];
  };
  const Scene::Colour ship = BoardColours::ofPlayer(1);
  for (const float across : {-0.6f, 0.6f}) {
    EXPECT_EQ(colourAt(-0.6f, across), ship) << across;
    EXPECT_NE(colourAt(0.6f, across), ship) << across;
  }
  EXPECT_EQ(colourAt(0.6f, 0), ship); // (its nose)
}

// The flat pointer: a white chevron drawn just above the corner in focus
TEST(BoardPictureTest, ThePointerIsAFlatChevronAboveItsCorner) {
  const State state = aGame();
  BoardPicture plain(256, 192), pointed(256, 192);
  const Corner corner = boardCorners()[40];
  plain.draw(state);
  pointed.draw(state, {.pointer = corner});
  int white = 0;
  for (int y = 0; y < 192; ++y)
    for (int x = 0; x < 256; ++x) {
      const std::size_t i = (static_cast<std::size_t>(y) * 256) + static_cast<std::size_t>(x);
      const auto &p = pointed.pixels()[i];
      if (p != plain.pixels()[i] && p.r > 230 && p.g > 230 && p.b > 230)
        ++white;
    }
  EXPECT_GT(white, 6);
}

// Zoomed in within a budget, only the faces on screen are drawn sharp, no
// more than fit: panning brings others into view, and the one seen longest
// ago is let go for each
TEST(BoardPictureTest, OnlyTheFacesOnScreenAreSharpWithinTheBudget) {
  const State state = aGame();
  BoardPicture picture(256, 192);
  picture.setZoomBudget(kDsProfile.boardZoomBytes);
  picture.setZoom(2);
  EXPECT_EQ(picture.mostSharpFaces(), 8);
  for (const auto &pan :
       {std::pair{-1000.0f, -1000.0f}, {2000.0f, 0.0f}, {0.0f, 2000.0f}, {-2000.0f, 0.0f}}) {
    picture.pan(pan.first, pan.second);
    picture.draw(state);
    int frames = 0;
    while (!picture.prepare() && frames < 200)
      ++frames;
    EXPECT_LT(frames, 200);
    EXPECT_TRUE(picture.ready());
    picture.draw(state); // (and drawn, the sharp ones and any stand-ins)
  }
}

// Zooming stops at the closest zoom whose sharp tiles fit the budget: a
// DS's bottom screen has zoom 2 (about 240 KB) and not 3 (about 530 KB)
TEST(BoardPictureTest, ZoomingStopsWithinTheBudget) {
  BoardPicture picture(256, 192);
  EXPECT_EQ(picture.mostZoom(), BoardPicture::kMostZoom);
  picture.setZoomBudget(kDsProfile.boardZoomBytes);
  EXPECT_EQ(picture.mostZoom(), 2);
  picture.setZoom(3);
  EXPECT_EQ(picture.zoom(), 2);
  picture.setZoomBudget(kThreeDsProfile.boardZoomBytes);
  BoardPicture threeDs(320, 240);
  threeDs.setZoomBudget(kThreeDsProfile.boardZoomBytes);
  EXPECT_EQ(threeDs.mostZoom(), BoardPicture::kMostZoom);
}

// Where memory runs short (the DS), a zoom's sharp faces are drawn only
// while they leave the reserve, and let go if what's left falls below half
// of it: the stand-in shown and the zoom kept, rather than running out
TEST(BoardPictureTest, ZoomedFacesLeaveTheReserve) {
  const State state = aGame();
  BoardPicture picture(256, 192);
  picture.draw(state);
  picture.setZoom(2);
  picture.draw(state); // (the faces on screen, wanted sharp)
  constexpr std::size_t kReserve = 128 * 1024;
  picture.setMemoryRoom(kReserve + 1000, kReserve); // (not enough for a face)
  for (int i = 0; i < 100; ++i)
    picture.prepare();
  EXPECT_FALSE(picture.ready());
  EXPECT_EQ(picture.zoom(), 2);
  picture.setMemoryRoom(kReserve * 4, kReserve); // (enough)
  int frames = 0;
  while (!picture.prepare() && frames < 1000)
    ++frames;
  EXPECT_TRUE(picture.ready());
  picture.setMemoryRoom(kReserve / 3, kReserve); // (short: let go)
  EXPECT_FALSE(picture.ready());
  EXPECT_EQ(picture.zoom(), 2);
  picture.draw(state); // (the stand-in still draws)
}

// A tile turned over while the top screen shows it (Discovery): face down
// until then, the same picture as before it turned; half way, between; at
// the end, the same as it is
TEST(BoardPictureTest, ATileTurnedOverFadesIn) {
  const State before = aGame();
  State after = before;
  std::size_t i = 0;
  while (after.planets[i].flipped || after.planets[i].homeOf >= 0)
    ++i;
  after.planets[i].flipped = true;
  after.planets[i].kind = PlanetKind::GasGiant;
  after.planets[i].number = 6;
  const Hex hex = after.planets[i].hex;
  const auto drawn = [](const State &state, std::optional<float> shown) {
    BoardPicture picture(256, 192);
    BoardPicture::Marks marks;
    if (shown)
      marks.revealing = BoardPicture::Marks::Revealing{.hex = Hex{0, 0}, .shown = *shown};
    picture.draw(state, marks);
    return picture.pixels();
  };
  const auto drawnRevealing = [&](float shown) {
    BoardPicture picture(256, 192);
    picture.draw(after, {.revealing = BoardPicture::Marks::Revealing{.hex = hex, .shown = shown}});
    return picture.pixels();
  };
  EXPECT_EQ(drawnRevealing(0), drawn(before, std::nullopt));
  EXPECT_EQ(drawnRevealing(1), drawn(after, std::nullopt));
  const auto half = drawnRevealing(0.5f);
  EXPECT_NE(half, drawn(before, std::nullopt));
  EXPECT_NE(half, drawn(after, std::nullopt));
}

// Zoomed in on a DS's screen, panned over the whole board, the map stays
// within its budget (PlatformProfile::boardZoomBytes) with room to spare
// for its pieces: held to it by a heap budget, allocating past it fails as
// on a DS out of memory (drawing every face sharp, as it did, ran a DS out
// of memory zoomed in)
TEST(BoardPictureTest, ZoomedInItStaysWithinItsMemory) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  const State state = aGame();
  const auto panAround = [&](BoardPicture &picture) {
    picture.setZoom(2);
    for (const auto &pan : {std::pair{-1000.0f, -1000.0f},
                            {2000.0f, 0.0f},
                            {0.0f, 2000.0f},
                            {-2000.0f, 0.0f},
                            {1000.0f, -1000.0f}}) {
      picture.pan(pan.first, pan.second);
      picture.draw(state);
      for (int frame = 0; frame < 200 && !picture.ready(); ++frame)
        picture.prepare();
      picture.draw(state);
    }
  };
  // (its pieces' lists, and drawing a face from its recipe for a moment:
  // 48 KB measured on a desktop, most of it the recipe's outlines, before
  // they were made small; 1 KB since)
  constexpr std::size_t kForItsPieces = 16 * 1024;
  BoardPicture ds(256, 192, kDsProfile.recipeSmoothing);
  ds.setZoomBudget(kDsProfile.boardZoomBytes);
  ds.draw(state); // (the whole board's faces, kept: before the budget)
  {
    ScratchPadd::MemoryStats::HeapBudget budget(kDsProfile.boardZoomBytes + kForItsPieces);
    EXPECT_NO_THROW(panAround(ds));
  }
  // (and the heap budget catches it: with a quarter of the memory it runs out)
  BoardPicture again(256, 192, kDsProfile.recipeSmoothing);
  again.setZoomBudget(kDsProfile.boardZoomBytes);
  again.draw(state);
  {
    ScratchPadd::MemoryStats::HeapBudget budget((kDsProfile.boardZoomBytes + kForItsPieces) / 4);
    EXPECT_THROW(panAround(again), std::bad_alloc);
  }
}

// Close-ups drawn a band at a time, as the DS draws them (PictureSlot), each
// band within a small share of the heap: a card's band, its outlines all
// kept as it was drawn, asked the DS for 147 KB in one piece while zoomed
// in, and the DS stopped; and the cards' icons, drawn whole
TEST(BoardPictureTest, CloseUpBandsStayWithinTheirMemory) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  constexpr std::size_t kBandBudget = 40 * 1024;
  const int size = kDsProfile.closeUpSize, rows = kDsProfile.closeUpBandRows;
  const auto bandsFit = [&](std::string_view text, int width, int height) {
    const auto recipe = ScratchPadd::TextureRecipe::read(text);
    if (!recipe)
      return false;
    for (int first = 0; first < height; first += rows) {
      try {
        ScratchPadd::MemoryStats::HeapBudget budget(kBandBudget);
        if (recipePixels(*recipe, width, height, kDsProfile.recipeSmoothing, {first, rows}).empty())
          return false;
      } catch (const std::bad_alloc &) {
        return false;
      }
    }
    return true;
  };
  for (int f = 0; f < CosmicHex::Art::kFaces; ++f) {
    EXPECT_TRUE(
        bandsFit(CosmicHex::Art::recipeOf(static_cast<CosmicHex::Art::Face>(f)), size, size))
        << "face " << f;
  }
  // (the cards' icons, drawn whole at the start: the only pictures on a
  // card, so no card has a close-up of its own)
  const int iconWidth = kDsProfile.cardIconWidth;
  for (int c = 0; c < CosmicHex::Art::kCards; ++c) {
    EXPECT_TRUE(bandsFit(CosmicHex::Art::cardIconRecipeOf(static_cast<CosmicHex::Art::Card>(c)),
                         iconWidth, iconWidth / 2))
        << "card " << c;
  }
}
