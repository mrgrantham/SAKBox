// Platform.hpp - which kind of machine a build is for, worked out once:
// a console (a DS or a 3DS: COSMIC_HEX_CONSOLE) or a desktop (a Mac, Linux
// or the web: COSMIC_HEX_DESKTOP), and whether its program has the board's
// effects (COSMIC_HEX_TABLE_EFFECTS). Every file asks these rather than the
// compilers' own __NDS__ and __3DS__, so a fourth platform, or a change to
// one, is spelled in one place. An #if (not if constexpr) where the point
// is what a console's program leaves out: the DS's program must fit in
// what it loads (README, The app's files).
//
//   #if defined(COSMIC_HEX_DESKTOP)
//     ... a desktop's mouse, keys and docked panels ...
//   #endif
//   if constexpr (kOnADesktop) ...
#pragma once

#if defined(__NDS__) || defined(__3DS__)
#define COSMIC_HEX_CONSOLE 1
#else
#define COSMIC_HEX_DESKTOP 1
#endif

// The board's effects (TableEffects: a ship's puff of dust as it lands,
// soft shadows under the pieces): a desktop's and a 3DS's; a DS's program
// leaves them out but in its measuring build (COSMIC_HEX_EFFECTS_METER:
// the -watch-effects builds). The dice rolled on the table and their dust
// are a desktop's alone: COSMIC_HEX_DESKTOP
#if defined(COSMIC_HEX_DESKTOP) || defined(__3DS__) || defined(COSMIC_HEX_EFFECTS_METER)
#define COSMIC_HEX_TABLE_EFFECTS 1
#endif

namespace CosmicHex::Handheld {

#if defined(COSMIC_HEX_DESKTOP)
inline constexpr bool kOnADesktop = true;
#else
inline constexpr bool kOnADesktop = false;
#endif

} // namespace CosmicHex::Handheld
