// TableEffects.hpp - the touches on the 3D board (the owner's): the
// roll's dice thrown onto the table itself, a small puff of dust where they
// hit it and where a ship lands, and soft shadows under what stands or
// flies over it. Brief and quiet, each a confirmation of something the
// player already sees happen (Schell, The Art of Game Design 2nd ed.
// ch. 15, Lens #63 Feedback and Lens #64 Juiciness: the response a little
// richer, never in the way), the polish Swink's game feel calls for
// (Fullerton, Game Design Workshop 5th ed. ch. 8, "Prototyping for Game
// Feel"). A desktop has all of it; a 3DS a ship's puff and the shadows (its
// dice are on the glass); a DS's program leaves it out but in its measuring
// build (Platform.hpp's COSMIC_HEX_TABLE_EFFECTS).
//
//   TableEffects effects;
//   const Scene::Transform table = trayOnTable(camera, camera.target);  // at the throw
//   effects.diceRolling(roll.tray(), table, now);   // each frame they roll: their dust
//   effects.shipMoving(shows.sinceLanded(), landing, now);  // a ship's: when it lands
//   effects.update(now);
//   effects.dust().forEach(...)                     // each mote, to draw
#pragma once

#include <CosmicHex/Dice/DiceTray.hpp>
#include <CosmicHex/Handheld/Platform.hpp>

#include <ScratchPadd/Effects/Puffs.hpp>
#include <ScratchPadd/Effects/ShadowBlob.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace CosmicHex::Handheld {

namespace Scene = ScratchPadd::Scene;
namespace Effects = ScratchPadd::Effects;

// ------------------------------------------------------- The dice's table

// How big the dice's tray is on the board: world units (a hex is 1, centre
// to corner) a tray unit, so a die (DiceTray::kDieSize) is about three
// quarters of a hex across and the tray three and a half hexes across
inline constexpr float kTrayOnTable = 0.6f;

// The dice's tray (DiceTray's coordinates: x across, y up, z toward the
// viewer, the floor at y = 0) laid on the board, its middle at `centre`
// (on the board's plane), its x along the camera's right as it lies on the
// board, so the dice are thrown across the view, `scale` world units a
// tray unit. Its walls are where the tray's are, unseen
Scene::Transform trayOnTable(const Scene::Camera &camera, Scene::Vector3 centre,
                             float scale = kTrayOnTable);
#if defined(COSMIC_HEX_DESKTOP)
// ...laid under what's written over the board (a desktop's who goes first:
// its band), down to `top` on a screen `width` x `height`: where the camera
// looks, or nearer the viewer, just so far that a die `dieSize` across
// (tray units) at its far side shows under it
Scene::Transform trayUnder(const Scene::Camera &camera, float width, float height, float top,
                           float dieSize, float scale = kTrayOnTable);
#endif

// A die on the table, at `position` in the tray and turned by `turn` (w,
// x, y, z), shrunk away to nothing as `gone` goes from 0 to 1 (the tray's
// pull, which on the glass slides them off the screen: goneFromTable)
Scene::Transform dieOnTable(const Scene::Transform &table, const Scene::Vector3 &position,
                            const std::array<float, 4> &turn, float gone);
// How far the dice have gone from the table (0 to 1), eased in, as the
// tray's pull has gone `offset` (DiceTray::offset)
float goneFromTable(double offset);

// A piece standing on the board where the dice roll: its foot, how far it
// reaches out from its middle, and how tall it is (world units, a hex 1)
struct StandingPiece {
  Scene::Vector3 at;
  float reach = 0.2f, height = 0.4f;
};
// The pieces' reach (BoardPieces' boxes; a ship's dart, turned any way)
inline constexpr float kStationReach = 0.2f, kColonyReach = 0.24f, kShipReach = 0.22f;
// The pieces in the tray laid on the board at `table` (trayOnTable's,
// `scale` world units a tray unit): each a box the dice bounce off
// (TrayObstacles), in the tray's units
std::vector<Dice::Obstacle> obstaclesInTray(std::span<const StandingPiece> pieces,
                                            const Scene::Transform &table,
                                            float scale = kTrayOnTable);

// When each die hits the table: watched from frame to frame by its height
// (its middle's, in the tray's units), a hit where one falling fast enough
// stops falling near the floor (its bounce, or a face slapping down as it
// tumbles), at most one a die each kSecondsApart. No physics needed, only
// where the dice are: the same throw makes the same dust
class FloorHits {
public:
  static constexpr float kNearFloor = 1.0f; // (a die on its face is 0.6 up, on its edge 0.85)
  static constexpr float kFastFall = 2.0f;  // (tray units a second)
  static constexpr double kSecondsApart = 0.12;

  // The dice's heights at `now`; which of them hit the table since the last
  // frame. A frame the physics didn't step (the same heights) says nothing
  std::array<bool, 2> update(std::array<float, 2> heights, double now);
  // A new throw: nothing known of the dice
  void reset() { *this = FloorHits{}; }

private:
  struct Die {
    std::optional<float> height;
    float speed = 0; // (upward, tray units a second, at the last step seen)
    double at = 0, hitAt = -1e9;
  };
  std::array<Die, 2> dice_{};
};

// ------------------------------------------------------------ The effects

// The motes the board's dust can have at once: two dice bouncing and a
// ship landing together use about half
inline constexpr std::size_t kDustMotes = 48;

// The looks: the dice's puff small and quick, a ship's a little bigger
// (world units, a hex 1); the dust's colour (the dust ring's: BoardMotion's
// dustRing) and how solid it is at its most (a material's alpha, 0-31)
inline constexpr Effects::PuffLook kDiceDust{.motes = 8,
                                             .speed = 0.9f,
                                             .up = 0.2f,
                                             .life = 0.45f,
                                             .sizeFrom = 0.07f,
                                             .sizeTo = 0.22f,
                                             .drag = 6,
                                             .rise = 0.3f};
inline constexpr Effects::PuffLook kShipDust{.motes = 12,
                                             .speed = 1.3f,
                                             .up = 0.2f,
                                             .life = 0.6f,
                                             .sizeFrom = 0.1f,
                                             .sizeTo = 0.32f,
                                             .drag = 4.5f,
                                             .rise = 0.4f};
inline constexpr Scene::Colour kDustColour{236, 226, 204};
inline constexpr float kDustAlpha = 26;

// The shadows' sizes, a hex 1: under a ship, a station, a colony and a die,
// each wider than what casts it, so its soft edge shows round it from the
// camera's angle (a die's wider still: its corners turn over it)
inline constexpr float kShipShadow = 0.4f, kStationShadow = 0.45f, kColonyShadow = 0.52f,
                       kDieShadow = 0.5f;
// ...and how dark at their darkest (a material's alpha, 0-31: the middle
// about two thirds black, on the board's dark tiles)
inline constexpr std::uint8_t kShadowDarkest = 20;

class TableEffects {
public:
  // A throw begun: its hits so far forgotten
  void diceThrown() { hits_.reset(); }
  // Each frame the dice roll (`tray` on the board at `table`): a puff
  // under each die that hit the table
  void diceRolling(const Dice::DiceTray &tray, const Scene::Transform &table, double now);
  // Each frame a move shows (`sinceLanded`: GameShows::sinceLanded, below
  // zero while its ship flies): a puff at `landing`, where its ship lands
  // (none if no ship flies), as it touches down
  void shipMoving(double sinceLanded, std::optional<Scene::Vector3> landing);
  // The dust moved on to `now` (seconds, on the shows' clock)
  void update(double now);
  // Every mote gone (a game stopped, effects turned off)
  void clear();

  const Effects::Puffs<kDustMotes> &dust() const { return dust_; }

private:
  Effects::Puffs<kDustMotes> dust_;
  FloorHits hits_;
  std::optional<double> lastUpdate_;
  double lastSinceLanded_ = 0;
};

} // namespace CosmicHex::Handheld
