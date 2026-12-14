#include "DiceVariants.hpp"

namespace CosmicHex::SoundReview::DiceVariants {

namespace {
namespace Made = ScratchPadd::Audio::MadeSounds;

constexpr Made::Mode kFeltKnock[] = {{170, 0.6f, 0.010f},
                                     {380, 1.0f, 0.006f},
                                     {700, 0.6f, 0.004f},
                                     {1150, 0.35f, 0.0028f},
                                     {1700, 0.15f, 0.002f}};
constexpr Made::Mode kWoodKnock[] = {
    {420, 0.5f, 0.010f}, {1180, 1.0f, 0.008f}, {1720, 0.6f, 0.006f}, {2450, 0.35f, 0.004f}};
constexpr Made::Mode kWoodTogether[] = {
    {950, 1.0f, 0.005f}, {1500, 0.6f, 0.0035f}, {2300, 0.35f, 0.0025f}};
} // namespace

const Made::DiceTable &feltTray() {
  // (the same plastic dice as the game's, shaken the same)
  static const Made::DiceTable kFelt{.knock = kFeltKnock,
                                     .softContact = 0.0018f,
                                     .hardContact = 0.0008f,
                                     .together = Made::kWoodenTable.together,
                                     .togetherContact = Made::kWoodenTable.togetherContact};
  return kFelt;
}

const Made::DiceTable &woodenBoard() {
  static const Made::DiceTable kWood{.knock = kWoodKnock,
                                     .softContact = 0.001f,
                                     .hardContact = 0.0004f,
                                     .together = kWoodTogether,
                                     .togetherContact = 0.0005f};
  return kWood;
}

std::vector<float> made(const Made::DiceTable &table, std::string_view name,
                        std::uint32_t sampleRate) {
  if (name == "rattle")
    return Made::diceShaken(sampleRate, table);
  if (name == "softClack")
    return Made::dieKnock(sampleRate, table, Made::Hit::Soft);
  if (name == "clack")
    return Made::dieKnock(sampleRate, table, Made::Hit::Firm);
  if (name == "hardClack")
    return Made::dieKnock(sampleRate, table, Made::Hit::Hard);
  return {};
}

} // namespace CosmicHex::SoundReview::DiceVariants
