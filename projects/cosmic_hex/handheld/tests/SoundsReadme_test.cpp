// The sounds folder's README (projects/cosmic_hex/sounds/README.md) held to
// the game: a line for every moment and tune and none for one it hasn't, the
// made sound a file takes the place of and its length, and how much of each
// platform's memory is left. A moment added to the game's table fails this
// until the README says when it's heard.
#include "../tools/sounds_folder/PackSounds.hpp"

#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/SoundBudget.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace CosmicHex::SoundsFolder::Readme {
extern const unsigned char kReadme[];
extern const std::size_t kReadmeSize;
} // namespace CosmicHex::SoundsFolder::Readme

using namespace CosmicHex::Handheld;
using namespace CosmicHex::SoundsFolder;

namespace {

std::string_view readme() {
  return {reinterpret_cast<const char *>(Readme::kReadme), Readme::kReadmeSize};
}
bool says(std::string_view words) { return readme().contains(words); }

// The files its tables have a line for, each line whole: "| `tap.wav` | ..."
struct Row {
  std::string file, line;
};
std::vector<Row> rows() {
  constexpr std::string_view kStart = "\n| `";
  std::vector<Row> found;
  const std::string_view text = readme();
  for (std::size_t at = text.find(kStart); at != std::string_view::npos;
       at = text.find(kStart, at + 1)) {
    const std::string_view line = text.substr(at + 1, text.find('\n', at + 1) - at - 1);
    const std::string_view name = line.substr(kStart.size() - 1);
    found.push_back({std::string(name.substr(0, name.find('`'))), std::string(line)});
  }
  return found;
}
std::string lineFor(const std::string &file) {
  const std::vector<Row> all = rows();
  EXPECT_EQ(std::ranges::count(all, file, &Row::file), 1)
      << "projects/cosmic_hex/sounds/README.md needs one line for " << file;
  const auto row = std::ranges::find(all, file, &Row::file);
  return row == all.end() ? "" : row->line;
}

Packed withNoFiles(Platform platform) {
  std::vector<std::string> problems;
  return pack(platform, {}, problems);
}

std::string printed(const char *format, double value) {
  char text[64];
  std::snprintf(text, sizeof text, format, value);
  return text;
}

} // namespace

TEST(SoundsReadmeTest, HasALineForEveryMomentAndTuneAndNoOthers) {
  std::size_t files = 0;
  for (std::size_t i = 0; i < kSoundMoments; ++i) {
    const auto moment = static_cast<SoundMoment>(i);
    if (moment == SoundMoment::Fanfare) // (a tune)
      continue;
    ++files;
    // ...with the made sound there, and how long it is; and how many notes a
    // DS plays, where it hasn't the sound
    const std::string line = lineFor(fileNameOf(moment) + ".wav");
    const std::string made(cueOf(moment).sound);
    const std::size_t notes = cueOf(moment).figure.notes.size();
    const Packed packed = withNoFiles(notes > 0 ? Platform::ThreeDs : Platform::Ds);
    const auto sound = std::ranges::find(packed.sounds, made, &PackedSound::name);
    ASSERT_NE(sound, packed.sounds.end()) << made;
    std::string own = "`" + made + "`, " + printed("%.2f s", sound->seconds);
    if (notes > 0) {
      constexpr std::array<std::string_view, 5> kWords{"no", "one", "two", "three", "four"};
      ASSERT_LT(notes, kWords.size());
      own += "; on a DS, " + std::string(kWords[notes]) + " notes";
    }
    EXPECT_TRUE(line.contains(own)) << line << "\nshould say " << own;
  }
  for (std::size_t i = 0; i < kTunes; ++i, ++files)
    lineFor(fileNameOf(static_cast<Tune>(i)) + ".mid");
  EXPECT_EQ(rows().size(), files) << "a line for a file the game has no moment or tune for";
}

TEST(SoundsReadmeTest, NamesEachPlatform) {
  for (const Platform platform : kPlatforms)
    EXPECT_TRUE(says("`" + std::string(nameOf(platform)) + "`")) << nameOf(platform);
}

TEST(SoundsReadmeTest, SaysWhatIsLeftOnEachPlatform) {
  const Packed ds = withNoFiles(Platform::Ds);
  const std::size_t left = ds.share - ds.takes;
  ASSERT_LT(left, 1000000u);
  const std::string bytes = left < 1000 ? std::to_string(left)
                                        : std::to_string(left / 1000) + "," +
                                              std::to_string(1000 + left % 1000).substr(1);
  EXPECT_TRUE(says(bytes + " bytes of it left")) << bytes;
  for (const auto &[platform, rate, room] :
       {std::tuple{Platform::ThreeDs, SoundBudget::kThreeDsRate, "1 MB"},
        std::tuple{Platform::Desktop, SoundBudget::kDesktopRate, "1.5 MB"}}) {
    const Packed packed = withNoFiles(platform);
    const std::size_t frame =
        SoundBudget::kMixedFrameBytes + (platform == Platform::ThreeDs ? sizeof(std::int16_t) : 0);
    const double seconds =
        static_cast<double>(packed.share - packed.takes) / static_cast<double>(frame) / rate;
    const std::string words = std::string(room) + ", " +
                              printed("%.1f", std::floor(seconds * 10) / 10) + " s of sound left";
    EXPECT_TRUE(says(words)) << words;
  }
}

TEST(SoundsReadmeTest, SaysTheLimits) {
  EXPECT_TRUE(says("up to " + printed("%.0f", kMostSoundSeconds) + " seconds long"));
  EXPECT_TRUE(says("at most " + std::to_string(kDsNotesAtOnce) + " notes ringing at once"));
  EXPECT_TRUE(says(std::to_string(kDsFanfareNotesAtOnce) + " in the fanfare"));
  EXPECT_EQ(cueOf(SoundMoment::Tap).mostAtOnce, 2);
  EXPECT_EQ(cueOf(SoundMoment::No).mostAtOnce, 1);
  EXPECT_TRUE(says("two taps sound at once at most, and one `no`"));
  EXPECT_EQ(kDsTuneNotes, 1000u);
  EXPECT_TRUE(says("1,000 notes in all your tunes together"));
}
