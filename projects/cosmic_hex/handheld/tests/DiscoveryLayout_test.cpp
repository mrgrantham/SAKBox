// The top screen's words, laid out on each handheld's screen in its own
// font: the discovery's words and tile (no two may overlap, and all stay
// on the screen), and the resource cards' names
#include <CosmicHex/Art.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/CameraRig.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Discovery.hpp>
#include <CosmicHex/Handheld/GameWords.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/PlanetFlourish.hpp>
#include <CosmicHex/Handheld/TopViews.hpp>
#include <CosmicHex/Rules.hpp>

#include <ScratchPadd/Scene/Font.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

using namespace CosmicHex::Handheld;
using CosmicHex::Art::Face;
namespace Scene = ScratchPadd::Scene;

namespace {

// A screen and the font its overlay draws in
struct Screen {
  std::string_view name;
  float width, height;
  const Scene::Font &font;
  Scene::LineHeight lineHeight;
};

float silkscreenLine(float scale) { return Scene::Font::silkscreen().lineHeight(scale); }
float orbitronLine(float scale) { return Scene::Font::orbitron().lineHeight(scale); }
float desktopLine(float scale) { return Scene::Font::orbitronDesktop().lineHeight(scale); }

const Screen kDs{"DS", 256, 192, Scene::Font::silkscreen(), silkscreenLine};
const Screen k3ds{"3DS", 400, 240, Scene::Font::orbitron(), orbitronLine};

// Where text's letters' own pixels are when Overlay::textCentred puts their
// middle on `box`'s middle
Scene::LineBox inkIn(const Screen &screen, const Scene::LineBox &box, std::string_view text,
                     float scale) {
  const float height = screen.font.ink(text, scale).height;
  return {box.middle() - height / 2, box.middle() + height / 2};
}

// Words with letters above and below the line ('g', 'y', capitals), as
// long as the game's
constexpr std::string_view kHeading = "Rigel discovers", kTitle = "Ancient ruins",
                           kGives = "Empty: an explorer badge";

class DiscoveryLayoutTest : public testing::TestWithParam<Screen> {};

TEST_P(DiscoveryLayoutTest, ItsWordsAndTileOverlapNothing) {
  const Screen &screen = GetParam();
  const DiscoveryLayout layout =
      discoveryLayout(StageLayout::Console, screen.width, screen.height, screen.lineHeight);
  const Scene::LineBox heading = inkIn(screen, layout.heading, kHeading, layout.headingScale);
  const Scene::LineBox title = inkIn(screen, layout.title, kTitle, layout.titleScale);
  const Scene::LineBox gives = inkIn(screen, layout.gives, kGives, layout.givesScale);
  const Scene::LineBox tile{screen.height / 2 - layout.tileHeight / 2,
                            screen.height / 2 + layout.tileHeight / 2};
  EXPECT_GE(heading.top, 0);
  EXPECT_LE(heading.bottom, title.top);
  EXPECT_LE(title.bottom, tile.top);
  EXPECT_LE(tile.bottom, gives.top);
  EXPECT_LE(gives.bottom, screen.height);
}

TEST_P(DiscoveryLayoutTest, ItsLinesFitAcross) {
  const Screen &screen = GetParam();
  const DiscoveryLayout layout =
      discoveryLayout(StageLayout::Console, screen.width, screen.height, screen.lineHeight);
  EXPECT_LE(screen.font.width(kHeading, layout.headingScale), screen.width);
  EXPECT_LE(screen.font.width(kTitle, layout.titleScale), screen.width);
  EXPECT_LE(screen.font.width(kGives, layout.givesScale), screen.width);
}

// The tile still the picture's main part: at least two fifths of the
// screen's height, at most the 55% it was given
TEST_P(DiscoveryLayoutTest, TheTileTakesMostOfWhatsLeft) {
  const Screen &screen = GetParam();
  const DiscoveryLayout layout =
      discoveryLayout(StageLayout::Console, screen.width, screen.height, screen.lineHeight);
  EXPECT_GE(layout.tileHeight, 0.4f * screen.height);
  EXPECT_LE(layout.tileHeight, 0.55f * screen.height + 0.01f);
}

// The dim backdrop behind the tile, on every screen, even as it turns over:
// it once sat at a fixed distance, cutting through the DS's tile as it
// turned and in front of the 3DS's (smaller, under its font's taller lines),
// dimming it (the user's: the tile darkened as its name came in); and in
// front of the board, which it dims, past the camera's near plane
TEST_P(DiscoveryLayoutTest, TheBackdropIsBehindTheTileAndInFrontOfTheBoard) {
  const Screen &screen = GetParam();
  const DiscoveryLayout layout =
      discoveryLayout(StageLayout::Console, screen.width, screen.height, screen.lineHeight);
  const Scene::Camera camera = gameCamera(0);
  const FacingDepths depths =
      discoveryDepths(layout.tileHeight / screen.height, camera.fieldOfView);
  EXPECT_GT(depths.piece, camera.nearPlane);
  // (the tile's corners swing a radius (1) back as it turns over)
  EXPECT_GT(depths.backdrop, depths.piece + 1);
  constexpr float kBoardNearest = 9; // (BoardView.hpp: the board is nearer nowhere)
  EXPECT_LT(depths.backdrop, kBoardNearest);
}

// A resource card's name on the top screen (asked for at 1.5, scaled) as
// large as its card was laid out for, and inside the card: on the DS half
// again Silkscreen's size, as before Silkscreen (drawn at 1, it was much
// smaller: the user's)
TEST_P(DiscoveryLayoutTest, ResourceCardNamesAreAsLargeAsTheirCards) {
  const Screen &screen = GetParam();
  const float k = screen.width / 256;
  constexpr float kHomePayCard = 70; // (the smaller of the two big cards; choosing one is 84)
  for (int r = 0; r < CosmicHex::kResources; ++r) {
    const std::string_view name = GameWords::of(static_cast<CosmicHex::Resource>(r));
    EXPECT_LE(screen.font.ink(name, 1.5f * k).width, kHomePayCard * k) << name;
    EXPECT_GE(screen.font.ink(name, 1.5f * k).height, 1.4f * screen.font.ink(name, k).height)
        << name;
  }
}

// Salvage's two cards over the find's tile: side by side, apart, centred,
// on the screen, and between the find's name and what it gives (whose ink
// they must not cover)
TEST_P(DiscoveryLayoutTest, SalvagesTwoCardsSitSideBySideOverTheTile) {
  const Screen &screen = GetParam();
  const DiscoveryLayout layout =
      discoveryLayout(StageLayout::Console, screen.width, screen.height, screen.lineHeight);
  const auto middles =
      salvageCardMiddles(StageLayout::Console, screen.width, screen.height, 2, screen.lineHeight);
  ASSERT_EQ(middles.size(), 2u);
  const float w =
      salvageCardWidth(StageLayout::Console, screen.width, screen.height, screen.lineHeight);
  const float h = CardFace::heightOf(w);
  EXPECT_FLOAT_EQ(middles[0].y, middles[1].y);
  EXPECT_GT(middles[1].x - middles[0].x, w); // (apart)
  EXPECT_NEAR(middles[0].x + middles[1].x, screen.width, 0.01f);
  EXPECT_GE(middles[0].x - w / 2, 0);
  EXPECT_LE(middles[1].x + w / 2, screen.width);
  const Scene::LineBox title = inkIn(screen, layout.title, kTitle, layout.titleScale);
  const Scene::LineBox gives = inkIn(screen, layout.gives, kGives, layout.givesScale);
  EXPECT_GT(middles[0].y - h / 2, title.bottom) << screen.name;
  EXPECT_LT(middles[0].y + h / 2, gives.top) << screen.name;
  // (one alone: in the middle)
  EXPECT_FLOAT_EQ(
      salvageCardMiddles(StageLayout::Console, screen.width, screen.height, 1, screen.lineHeight)[0]
          .x,
      screen.width / 2);
}

INSTANTIATE_TEST_SUITE_P(OnEachHandheld, DiscoveryLayoutTest, testing::Values(kDs, k3ds),
                         [](const testing::TestParamInfo<Screen> &info) {
                           return std::string(info.param.name == "DS" ? "Ds" : "N3ds");
                         });

} // namespace

// On a desktop's board the tile faces you at a 3DS's size in its (grown)
// show area, drawn smaller no nearer than on a console (its radius shrunk by the
// show area's height over the board's): the backdrop behind it stays in
// front of the board. Placed by its size alone it went beyond the board's
// nearest tiles, the backdrop cutting through the board
TEST(DiscoveryLayoutTest, OnADesktopTheBackdropStaysInFrontOfTheBoard) {
  const Scene::Camera camera = gameCamera(0);
  for (const auto &[width, height] :
       {std::pair{1104.0f, 900.0f}, std::pair{2224.0f, 1440.0f}, std::pair{952.0f, 720.0f}}) {
    const DiscoveryLayout layout = discoveryLayout(StageLayout::Desktop, width, height);
    const float shrink = grownShowArea(StageLayout::Desktop, width, height).height / height;
    const FacingDepths depths =
        discoveryDepths(layout.tileHeight / height, camera.fieldOfView, shrink);
    const FacingDepths onA3ds = discoveryDepths(
        discoveryLayout(StageLayout::Console, 400, 240).tileHeight / 240, camera.fieldOfView);
    EXPECT_GE(depths.piece, onA3ds.piece - 1e-3f) << width; // (no nearer than on a 3DS)
    EXPECT_GT(depths.piece, camera.nearPlane) << width;
    EXPECT_GT(depths.backdrop, depths.piece + shrink) << width;
    constexpr float kBoardNearest = 9;
    EXPECT_LT(depths.backdrop, kBoardNearest) << width;
  }
}

// Your find's tile fills the room its words leave it: nothing that comes off
// it reaches the lines of its name above or of what it gives below, on any
// screen
TEST(DiscoveryLayoutTest, APlanetsFlourishesKeepOffTheWords) {
  struct Stage {
    std::string_view name;
    StageLayout stage;
    float width, height;
    Scene::LineHeight lineHeight;
  };
  for (const Stage &screen :
       {Stage{"DS", StageLayout::Console, 256, 192, silkscreenLine},
        Stage{"3DS", StageLayout::Console, 400, 240, orbitronLine},
        Stage{"desktop", StageLayout::Desktop, 1104, 900, desktopLine},
        Stage{"small desktop", StageLayout::Desktop, 800, 500, desktopLine},
        Stage{"large desktop", StageLayout::Desktop, 2224, 1440, desktopLine}}) {
    const DiscoveryLayout layout =
        discoveryLayout(screen.stage, screen.width, screen.height, screen.lineHeight);
    const ShowArea area = grownShowArea(screen.stage, screen.width, screen.height);
    const float x = screen.width / 2, y = area.y + area.height / 2;
    const float radius = layout.tileHeight / 2;
    const auto keepsOff = [&](const Flourish::Motes &motes, float middleY, float reach) {
      Scene::Overlay overlay;
      Flourish::draw(overlay, motes, x, middleY, reach);
      for (const Scene::Overlay::Vertex &corner : overlay.triangles()) {
        ASSERT_GE(corner.y, layout.title.bottom);
        ASSERT_LE(corner.y, layout.gives.top);
      }
    };
    for (float s = 0; s < Flourish::kSecondsPlanet; s += 0.01f) {
      for (const Face face : {Face::PlanetMinerals, Face::PlanetFood, Face::PlanetFuel,
                              Face::PlanetWater, Face::PlanetCrystals}) {
        SCOPED_TRACE(testing::Message()
                     << screen.name << " face " << static_cast<int>(face) << " at " << s);
        keepsOff(Flourish::ofPlanet(face, s), y, radius);
      }
      SCOPED_TRACE(testing::Message() << screen.name << " number at " << s);
      keepsOff(Flourish::ofNumber(8, s), y + kChipDown * radius, kChipRadius * radius);
    }
  }
}

// A home's die facing you, on a console as on a desktop: its backdrop behind
// it, even as it spins, and in front of the whole board. Behind the nearest
// tiles, as it was, it left them bright under a line across them
TEST(DiscoveryLayoutTest, AHomeDiesBackdropIsInFrontOfTheBoard) {
  for (const auto &[stage, width, height] : {std::tuple{StageLayout::Console, 256.0f, 192.0f},
                                             std::tuple{StageLayout::Console, 400.0f, 240.0f},
                                             std::tuple{StageLayout::Desktop, 1104.0f, 900.0f},
                                             std::tuple{StageLayout::Desktop, 2224.0f, 1440.0f},
                                             std::tuple{StageLayout::Desktop, 952.0f, 720.0f},
                                             std::tuple{StageLayout::Desktop, 392.0f, 450.0f}}) {
    const Scene::Camera camera = fittedTo(gameCamera(0), width / height);
    const FacingDepths depths = homeDieDepths(stage, width, height, camera.fieldOfView);
    const float reach = depths.backdrop - depths.piece; // (its corners', as it spins, and a little)
    EXPECT_GT(reach, 0) << width;
    EXPECT_GT(depths.piece - reach, camera.nearPlane) << width;
    // (the near tiles' pieces stand nearer than the 9 of the board itself)
    EXPECT_LT(depths.backdrop, 8.6f) << width;
  }
}

// The home die facing you is bigger than it looked on the board as it left
// (kHomeDieGrowth, 1.3 times), never smaller than at its smallest (a DS's 40
// pixels, scaled), on a DS, a 3DS and a desktop's boards, from every home,
// under the game's camera and the move's close-up (twice as close, lower);
// and it stays in front of the board and past the near plane, with its card
// whole under it and whose home pays above it: on a console in its screen,
// on a desktop in the grown show area, what it gives above the turn's line.
// Drawn at one size on the screen (a 3DS's, in a desktop's show area) it
// shrank as it left the board on a desktop (from 71 to 137 pixels across to
// 50), and on a console under the close-up
TEST(DiscoveryLayoutTest, AHomeDieFacingYouIsBiggerThanOnTheBoard) {
  const CosmicHex::State state =
      CosmicHex::newGame(4, CosmicHex::agreedRules(CosmicHex::boardR3()));
  // (the DS, the 3DS, a desktop's 1440 x 900 window at UI size 1, 2560 x
  // 1440 at 2, a 1024 x 640 board and an 864 x 540 one; then short boards,
  // where under the close-up the die reaches up into the faded HUD's top
  // rows for its room, the full 1.3 times: at 1,360 x 640 it was 0.78
  // times its size there in the 3DS-sized show area alone, and 1.10 times
  // kept under the rows; then a board narrower than a 3DS's, where it
  // grows only as far as leaves its card room, still no smaller than on the
  // board)
  for (const auto &[stage, width, height, growth] :
       {std::tuple{StageLayout::Console, 256.0f, 192.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Console, 400.0f, 240.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Desktop, 1104.0f, 900.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Desktop, 952.0f, 720.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Desktop, 1024.0f, 640.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Desktop, 864.0f, 540.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Desktop, 800.0f, 500.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Desktop, 1360.0f, 640.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Desktop, 512.0f, 384.0f, kHomeDieGrowth},
        std::tuple{StageLayout::Desktop, 392.0f, 450.0f, 1.0f}}) {
    const bool desktop = stage == StageLayout::Desktop;
    const ShowArea area = grownShowArea(stage, width, height);
    const HomeDieLayout atSmallest = homeDieLayout(stage, width, height, 50, 0);
    const float smallest = atSmallest.across;
    // (a 3DS's card, as big in the board's units: the least a desktop's is)
    const float least = atSmallest.card.height * std::min(width, 400.0f) / area.width;
    for (const CosmicHex::Planet &planet : state.planets) {
      if (planet.kind != CosmicHex::PlanetKind::Home)
        continue;
      const Scene::Vector3 tile = BoardPieces::centre(planet.hex);
      const Scene::Camera game = gameCamera(0);
      CameraRig rig; // (the close-up, settled on the home)
      rig.aim(CameraRig::Close{.at = tile, .tilt = kCloseUpTilt});
      for (int frame = 0; frame < 300; ++frame)
        rig.step(1.0 / 60, game);
      for (const Scene::Camera &seen : {game, rig.over(game)}) {
        const Scene::Camera camera = fittedTo(seen, fittedAspect(width, height, desktop));
        const auto fieldOfView = static_cast<float>(camera.fieldOfView);
        const float onBoard = homeDieAcrossOnBoard(camera, height, tile);
        const HomeDieLayout die = homeDieLayout(stage, width, height, fieldOfView, onBoard);
        EXPECT_GE(die.across, growth * onBoard - 1e-3f) << width << " " << onBoard;
        EXPECT_GE(die.across, smallest) << width;
        // (in front of the board, past the near plane, even as it spins)
        const FacingDepths depths = homeDieDepths(stage, width, height, fieldOfView, onBoard);
        EXPECT_GT(2 * depths.piece - depths.backdrop, kBoardNearPlane) << width << " " << onBoard;
        EXPECT_LT(depths.backdrop, 8.6f) << width << " " << onBoard;
        // (on the screen, whose home pays above its drawn top, never on it;
        // its card whole under it: in a console's screen, a third of its
        // height at least; on a desktop no smaller than a 3DS's, and what
        // it gives under it or beside it above the turn's line)
        const float top = die.y - die.across / 2 * 1.1547f, bottom = die.y + die.across / 2;
        const float letters = Scene::Overlay::inkOf("Hy", die.headingScale).height;
        EXPECT_GE(die.titleY - letters / 2, 0) << width;
        EXPECT_LE(die.titleY + letters / 2, die.drawnTop) << width << " " << onBoard;
        EXPECT_LE(die.drawnTop, top) << width;
        EXPECT_GE(die.card.y, bottom) << width << " " << onBoard;
        EXPECT_GE(die.card.x, area.x) << width;
        EXPECT_LE(die.card.x + die.card.width, area.x + area.width) << width;
        const float givesHalf = Scene::Overlay::lineHeight(die.givesScale) / 2;
        if (desktop) {
          EXPECT_GE(die.headingScale, die.givesScale) << width;
          EXPECT_GE(die.card.height, std::min(atSmallest.card.height, least) - 1e-3f)
              << width << " " << onBoard;
          EXPECT_LE(die.card.y + die.card.height,
                    turnLineBandTop(height, desktopGrowth(stage, width, height)))
              << width << " " << onBoard;
          EXPECT_LE(die.gives.y + givesHalf,
                    turnLineBandTop(height, desktopGrowth(stage, width, height)))
              << width << " " << onBoard;
          if (die.givesBeside) {
            EXPECT_GT(die.gives.x, die.card.x + die.card.width) << width;
            EXPECT_LE(die.gives.x + Scene::Overlay::inkOf("+1 Water", die.givesScale).width,
                      area.x + area.width)
                << width;
          } else {
            EXPECT_GT(die.gives.y - givesHalf, die.card.y + die.card.height) << width;
          }
        } else {
          EXPECT_FALSE(die.givesBeside);
          EXPECT_GE(die.card.height, atSmallest.card.height / 3 - 1e-3f) << width << " " << onBoard;
          EXPECT_LE(die.card.y + die.card.height, area.y + area.height) << width << " " << onBoard;
          EXPECT_LE(die.gives.y + givesHalf, area.y + area.height) << width << " " << onBoard;
        }
      }
    }
  }
}

// On a desktop's board the show area grows with the board (grownShowArea)
// and the die's card with it: under the move's close-up at 1440 x 900 (UI
// size 1, the board 1,104 x 900 units) the die faces you 264 units across,
// from 203 on the board, its card under it 148 x 222 (it was 68 x 102, a
// stamp beside the die), what it gives above the turn's line. In a short
// board (1024 x 640) the card's words go beside it, so the card stays more
// than half the die's height; under it the card was 52 x 79 beside a die
// of 220. A console's card still shrinks within its screen
TEST(DiscoveryLayoutTest, OnADesktopTheDiesCardGrowsWithIt) {
  constexpr float kWidth = 1104, kHeight = 900, kOnBoard = 203;
  const float fieldOfView = fittedTo(gameCamera(0), kWidth / kHeight).fieldOfView;
  const HomeDieLayout usual = homeDieLayout(StageLayout::Desktop, kWidth, kHeight, fieldOfView, 0);
  const HomeDieLayout grown =
      homeDieLayout(StageLayout::Desktop, kWidth, kHeight, fieldOfView, kOnBoard);
  EXPECT_NEAR(grown.across, kHomeDieGrowth * kOnBoard, 1e-2f);
  EXPECT_NEAR(grown.card.width, 148, 1);
  EXPECT_FLOAT_EQ(grown.card.width, usual.card.width);
  EXPECT_FALSE(grown.givesBeside);
  EXPECT_LT(grown.gives.y, turnLineBandTop(kHeight, 2));
  constexpr float kShortWidth = 1024, kShortHeight = 640, kShortOnBoard = 188;
  const float shortFieldOfView = fittedTo(gameCamera(0), kShortWidth / kShortHeight).fieldOfView;
  const HomeDieLayout short_ = homeDieLayout(StageLayout::Desktop, kShortWidth, kShortHeight,
                                             shortFieldOfView, kShortOnBoard);
  EXPECT_NEAR(short_.across, kHomeDieGrowth * kShortOnBoard, 1e-2f);
  EXPECT_TRUE(short_.givesBeside);
  EXPECT_GT(short_.card.height, short_.across / 2);
  // (a 3DS's screen has no more room: its card is smaller, as it was)
  const HomeDieLayout onA3ds = homeDieLayout(StageLayout::Console, 400, 240, fieldOfView, 73.6f);
  EXPECT_LT(onA3ds.card.height, homePayCardBox(StageLayout::Console, 400, 240).height);
  EXPECT_LE(onA3ds.card.y + onA3ds.card.height, 240);
}

// A wide view (a desktop's camera fitted to its board) would bring the tile
// so near its corners cut the camera's near plane as it turns over: it's
// kept clear of it, smaller instead
TEST(DiscoveryLayoutTest, TheTileStaysClearOfTheNearPlane) {
  const FacingDepths depths = discoveryDepths(0.6f, 64, 1);
  EXPECT_GE(depths.piece, kBoardNearPlane + 1);
  EXPECT_GT(depths.backdrop, depths.piece);
}

// Under the move's close-up on a short, wide board (a 1,360 x 640 window, its
// dock folded) the die faces you the full 1.3 times its size on the board,
// its top up in the room of the HUD's top rows, which are faded out while it
// does: kept under them it was 1.10 times. Its card keeps its size beside
// it. On a board with room under the rows (1440 x 900 at UI size 1) it stays
// under them, as it was
TEST(DiscoveryLayoutTest, OnAShortBoardTheDieTakesTheFadedRowsRoom) {
  const CosmicHex::State state =
      CosmicHex::newGame(4, CosmicHex::agreedRules(CosmicHex::boardR3()));
  for (const auto &[width, height, intoTheRows] :
       {std::tuple{1360.0f, 640.0f, true}, std::tuple{1104.0f, 900.0f, false}}) {
    // (its top kept a 3DS's 16 under the rows, where they're kept)
    const float underTheRows =
        topRowsBottom(StageLayout::Desktop, width, height) + 16 * std::min(width, 400.0f) / 256;
    const HomeDieLayout atSmallest = homeDieLayout(StageLayout::Desktop, width, height, 50, 0);
    bool reachedTheRows = false;
    for (const CosmicHex::Planet &planet : state.planets) {
      if (planet.kind != CosmicHex::PlanetKind::Home)
        continue;
      const Scene::Vector3 tile = BoardPieces::centre(planet.hex);
      const Scene::Camera game = gameCamera(0);
      CameraRig rig;
      rig.aim(CameraRig::Close{.at = tile, .tilt = kCloseUpTilt});
      for (int frame = 0; frame < 300; ++frame)
        rig.step(1.0 / 60, game);
      const Scene::Camera camera = fittedTo(rig.over(game), fittedAspect(width, height, true));
      const auto fieldOfView = static_cast<float>(camera.fieldOfView);
      const float onBoard = homeDieAcrossOnBoard(camera, height, tile);
      const HomeDieLayout die =
          homeDieLayout(StageLayout::Desktop, width, height, fieldOfView, onBoard);
      EXPECT_NEAR(die.across, kHomeDieGrowth * onBoard, 1e-2f) << width;
      EXPECT_GE(die.card.height, std::min(atSmallest.card.height, 111.0f)) << width;
      reachedTheRows = reachedTheRows || die.y - die.across / 2 * 1.1547f < underTheRows - 0.5f;
    }
    EXPECT_EQ(reachedTheRows, intoTheRows) << width;
  }
}

// A discovery's number token written sharp over its chip stays inside the
// chip's cream (make_number_chips.py's: 88% of its radius, inside the rim):
// the cream's disc, and every corner of the digits' ink and of each dot,
// with half a pixel for the screen's rounding, on each platform's font, for
// every number, at the sizes the close-ups draw the chip (your find and
// another's, the board's largest and smallest screens) and every size from
// a few pixels up. Where the marks don't fit they aren't drawn, but at the
// close-ups' sizes they always fit, the digits at least half the picture's
TEST(TokenMarksTest, StayInsideTheChipsCreamOnEveryPlatform) {
  struct Platform {
    std::string_view name;
    const Scene::Font &font;
    StageLayout stage;
    float width, height;
  };
  const Scene::Font &desktop = Scene::Font::orbitronDesktop();
  for (const Platform &p :
       {Platform{"DS", Scene::Font::silkscreen(), StageLayout::Console, 256, 192},
        Platform{"3DS", Scene::Font::orbitron(), StageLayout::Console, 400, 240},
        Platform{"two screens", Scene::Font::orbitron(), StageLayout::TwoScreens, 400, 240},
        Platform{"Mac", desktop, StageLayout::Desktop, 1440, 900},
        Platform{"Mac", desktop, StageLayout::Desktop, 1024, 640},
        Platform{"Mac", desktop, StageLayout::Desktop, 1360, 640},
        Platform{"Mac", desktop, StageLayout::Desktop, 800, 500},
        Platform{"Mac", desktop, StageLayout::Desktop, 2560, 1440}}) {
    const Scene::Font::PlatformAs as(p.font);
    const float tile = discoveryLayout(p.stage, p.width, p.height).tileHeight;
    std::vector<float> closeUps;
    for (const float size : {Discovery::kYours.size, Discovery::kBots.size})
      closeUps.push_back(kChipRadius * size * tile);
    std::vector<float> sizes = closeUps;
    for (float across = 4; across <= 240; across += 0.5f)
      sizes.push_back(across);
    for (const float across : sizes) {
      const bool closeUp = std::ranges::find(closeUps, across) != closeUps.end();
      for (int number = 2; number <= 12; ++number) {
        if (number == 7)
          continue;
        const TokenMarks marks = tokenMarks(number, across);
        const std::string where = std::string(p.name) + " " + std::to_string(p.width) + " across " +
                                  std::to_string(across) + " number " + std::to_string(number);
        if (!marks.shown) {
          EXPECT_FALSE(closeUp) << where;
          continue;
        }
        EXPECT_LE(marks.cream, 0.88f * across / 2) << where;
        // (inside the disc's flat sides)
        const float inside = marks.cream * std::cos(kPi / static_cast<float>(marks.discSides));
        const auto corner = [&](float x, float y) {
          EXPECT_LE(std::hypot(std::abs(x) + 0.5f, std::abs(y) + 0.5f), inside) << where;
        };
        const Scene::Overlay::Ink &d = marks.digits;
        for (const float x : {d.left, d.left + d.width})
          for (const float y : {d.top, d.top + d.height})
            corner(x, y);
        EXPECT_EQ(marks.dots, 6 - std::abs(7 - number)) << where;
        for (int i = 0; i < marks.dots; ++i)
          for (const float x :
               {marks.dotX(i) - marks.dotSize / 2, marks.dotX(i) + marks.dotSize / 2})
            for (const float y : {marks.dotsY - marks.dotSize / 2, marks.dotsY + marks.dotSize / 2})
              corner(x, y);
        // (the dots apart, under the digits)
        if (marks.dots > 1) {
          EXPECT_GE(marks.dotSpacing, marks.dotSize + 1) << where;
        }
        EXPECT_LT(d.top + d.height, marks.dotsY - marks.dotSize / 2) << where;
        if (closeUp) {
          EXPECT_GE(d.height, 0.5f * 0.72f * across / 2) << where;
        }
      }
    }
  }
}
