#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// How a voice plays: shared by the engine and the messages that drive it
// (AudioPadd's), so a padd can ask for a sound without the engine itself.
namespace ScratchPadd::Audio {

// The mix groups, each with its own volume under the master volume
enum class Group : std::uint8_t { Sounds, Music };
constexpr std::size_t kGroups = 2;

// How much a sound matters when every voice is in use (see whichGivesWay):
// most sounds at kNormalPriority, a touch's answer at kTopPriority
inline constexpr std::uint8_t kNormalPriority = 128;
inline constexpr std::uint8_t kTopPriority = 255;

struct VoiceSettings {
  float volume = 1.0f; // 0 to anything; 1 is as recorded
  float pan = 0.0f;    // balance: -1 left only, 0 both as recorded, 1 right only
  float pitch = 1.0f;  // playback speed: 2 is an octave up and half as long
  bool loop = false;
  std::uint8_t priority = kNormalPriority;
};

// Whether `settings` can be played. A volume, pan or pitch that isn't a
// number (a caller's division by zero, say) is refused where it comes in:
// mixed, one voice's would silence every sound
inline bool playable(const VoiceSettings &settings) {
  return std::isfinite(settings.volume) && std::isfinite(settings.pan) &&
         std::isfinite(settings.pitch);
}
inline constexpr const char *kNotPlayable = "its volume, pan or pitch isn't a number";

using VoiceId = std::uint32_t; // 0 is never a voice

// A sound playing, or one asking to: what the rule below weighs
struct Contender {
  std::uint8_t priority = kNormalPriority;
  float volume = 1.0f;
};

// The one rule, on every platform, for which sound gives way when every
// voice (or a DS's every hardware channel) is in use and another asks to
// play: the one that matters least, the lowest priority, then the quietest,
// then the oldest (`playing` is oldest first). If even that one matters
// more than `incoming` (a higher priority, or the same and louder), the
// incoming one isn't played: nothing gives way. Music isn't among
// `playing` (it's never taken over); it asks at kTopPriority and as loud
// as can be, so it takes over any sound. As game audio does: a burst of
// sounds keeps the ones that matter, the touch's answer always among them.
inline std::optional<std::size_t> whichGivesWay(std::span<const Contender> playing,
                                                const Contender &incoming) {
  const auto mattersLess = [](const Contender &a, const Contender &b) {
    return a.priority != b.priority ? a.priority < b.priority : a.volume < b.volume;
  };
  std::optional<std::size_t> least;
  for (std::size_t i = 0; i < playing.size(); ++i) {
    if (!least || mattersLess(playing[i], playing[*least])) {
      least = i;
    }
  }
  if (!least || mattersLess(incoming, playing[*least])) {
    return std::nullopt;
  }
  return least;
}

} // namespace ScratchPadd::Audio
