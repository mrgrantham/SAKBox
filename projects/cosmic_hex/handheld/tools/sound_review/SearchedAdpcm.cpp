#include "SearchedAdpcm.hpp"

#include <ScratchPadd/Audio/ImaAdpcm.hpp>

#include <limits>

namespace CosmicHex::SoundReview::SearchedAdpcm {

namespace {

using ScratchPadd::Audio::ImaAdpcm::State;

// The sample to code at `i` (past the end: the padding's silence)
int sampleAt(std::span<const std::int16_t> samples, std::size_t i) {
  return i < samples.size() ? samples[i] : 0;
}

// The nibble for sample `i`, from `state`, looking ahead
int bestNibble(const State &state, std::span<const std::int16_t> samples, std::size_t i,
               int lookahead) {
  int best = 0;
  double leastError = std::numeric_limits<double>::infinity();
  for (int nibble = 0; nibble < 16; ++nibble) {
    State trial = state;
    double error = 0;
    const double first = trial.decode(nibble) - sampleAt(samples, i);
    error += first * first;
    for (int ahead = 1; ahead <= lookahead && error < leastError; ++ahead) {
      const int wanted = sampleAt(samples, i + static_cast<std::size_t>(ahead));
      trial.encode(wanted);
      const double miss = trial.predicted - wanted;
      error += miss * miss;
    }
    if (error < leastError) {
      leastError = error;
      best = nibble;
    }
  }
  return best;
}

} // namespace

std::vector<std::uint8_t> forDs(std::span<const std::int16_t> samples, int lookahead) {
  if (samples.empty())
    return {};
  State state{.predicted = samples[0],
              .index = ScratchPadd::Audio::ImaAdpcm::startingIndex(samples)};
  std::vector<std::uint8_t> out{static_cast<std::uint8_t>(samples[0] & 0xFF),
                                static_cast<std::uint8_t>((samples[0] >> 8) & 0xFF),
                                static_cast<std::uint8_t>(state.index), 0};
  for (std::size_t i = 1; i < samples.size(); i += 2) {
    const int low = bestNibble(state, samples, i, lookahead);
    state.decode(low);
    const int high = bestNibble(state, samples, i + 1, lookahead);
    state.decode(high);
    out.push_back(static_cast<std::uint8_t>(low | (high << 4)));
  }
  out.resize((out.size() + 3) / 4 * 4);
  return out;
}

} // namespace CosmicHex::SoundReview::SearchedAdpcm
