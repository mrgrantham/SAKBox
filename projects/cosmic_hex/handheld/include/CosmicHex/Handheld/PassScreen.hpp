// PassScreen.hpp - the touch panel's curtain while the console is passed
// from one person to the next (pass-and-play): no one's cards, only whom
// to pass it to, in their seat's colour, and how they take it (a touch
// anywhere, or A). The game as they see it comes once they have.
//
//   if (shows.passing()) drawPassScreen(canvas, names[shows.passingTo()], Palette::player(p));
#pragma once

#include <ScratchPadd/Canvas/Canvas.hpp>

#include <string_view>

namespace CosmicHex::Handheld {

void drawPassScreen(ScratchPadd::Canvas &canvas, std::string_view name,
                    ScratchPadd::Canvas::Colour colour);

} // namespace CosmicHex::Handheld
