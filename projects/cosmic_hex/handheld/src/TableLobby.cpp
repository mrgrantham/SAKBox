#include <CosmicHex/Handheld/TableLobby.hpp>

namespace CosmicHex::Handheld {

std::string dropOutWords(int botAfterSeconds) {
  if (botAfterSeconds <= 0)
    return "Wait for them";
  if (botAfterSeconds % 60 == 0)
    return "A bot after " + std::to_string(botAfterSeconds / 60) + " min";
  return "A bot after " + std::to_string(botAfterSeconds) + " s";
}

} // namespace CosmicHex::Handheld
