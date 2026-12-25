// WaitingWords.hpp - what the stage says while a game between devices waits
// for people whose devices are away (TableSnapshot::waitingFor): a banner that
// holds till they're back, as ROLL THE DICE holds till you roll. One person's
// name, on a band in their colour, and what comes next: a bot in their place
// after a while (the lobby's choice), or nothing till they're back. Several:
// how many, on a grey band, their names under it.
//
//   const WaitingWords words = waitingWords(snapshot.waitingFor, snapshot.botAfterSeconds, names);
//   banner.start(now, {{words.title, words.note, true}}, words.colour);
#pragma once

#include <CosmicHex/Handheld/PlayerNames.hpp>

#include <ScratchPadd/Scene/Types.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

// The players whose bits are set, in their seats' order (bit n for player n)
std::vector<int> playersIn(std::uint8_t bits);

struct WaitingWords {
  std::string title, note;
  ScratchPadd::Scene::Colour colour;
};
// `waitingFor`: at least one player; `botAfterSeconds`: how long before a
// bot plays for them (0: never)
WaitingWords waitingWords(std::uint8_t waitingFor, int botAfterSeconds, const PlayerNames &names);

} // namespace CosmicHex::Handheld
