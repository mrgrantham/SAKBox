#include <CosmicHex/Handheld/GameSettings.hpp>

#include <array>
#include <cstddef>

namespace CosmicHex::Handheld {

namespace {
constexpr std::array<std::string_view, 3> kAnimationWords{"Full", "Quick", "Off"};
constexpr std::array<std::string_view, 2> kBotsWords{"Normal", "Quick"};
constexpr std::array<std::string_view, 3> kCloseUpsWords{"Everyone", "Yours", "Off"};

// A word's setting, by its place among `words`
template <typename Setting, std::size_t N>
std::optional<Setting> settingFrom(const std::array<std::string_view, N> &words,
                                   std::string_view word) {
  for (std::size_t i = 0; i < words.size(); ++i)
    if (word == words[i])
      return static_cast<Setting>(i);
  return std::nullopt;
}
} // namespace

std::string_view wordOf(Animations animations) {
  return kAnimationWords[static_cast<std::size_t>(animations)];
}

std::optional<Animations> animationsFrom(std::string_view word) {
  return settingFrom<Animations>(kAnimationWords, word);
}

double rateOf(Animations animations) { return animations == Animations::Quick ? 2 : 1; }

std::string_view wordOf(Bots bots) { return kBotsWords[static_cast<std::size_t>(bots)]; }

std::optional<Bots> botsFrom(std::string_view word) { return settingFrom<Bots>(kBotsWords, word); }

double rateOf(Bots bots) { return bots == Bots::Quick ? kQuickBotsRate : 1; }

std::string_view wordOf(CloseUps closeUps) {
  return kCloseUpsWords[static_cast<std::size_t>(closeUps)];
}

std::optional<CloseUps> closeUpsFrom(std::string_view word) {
  if (word == "On")
    return CloseUps::Everyone;
  return settingFrom<CloseUps>(kCloseUpsWords, word);
}

} // namespace CosmicHex::Handheld
