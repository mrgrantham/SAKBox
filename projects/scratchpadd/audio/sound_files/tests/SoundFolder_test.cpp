// Which file in a folder goes with which of a project's names on a platform,
// and what's said of one that goes with none
#include <ScratchPadd/Audio/SoundFiles/SoundFolder.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

using namespace ScratchPadd::Audio::SoundFiles;

namespace {

const FolderNames kNames{.sounds = {"tap", "no", "dice-throw", "dice-knock"},
                         .tunes = {"title", "final-round"},
                         .platforms = {"ds", "3ds", "desktop"}};

// What's said of a file (nothing: it's used, or another platform's)
std::string saidOf(const std::string &file) {
  std::vector<std::string> problems;
  filesFor(kNames, "ds", std::vector<FolderFile>{FolderFile("sounds/" + file)}, problems);
  EXPECT_LE(problems.size(), 1u);
  return problems.empty() ? "" : problems.front();
}

} // namespace

TEST(SoundFolderTest, ANameIsAFilesName) {
  EXPECT_EQ(fileNameOf("dice throw"), "dice-throw");
  EXPECT_EQ(fileNameOf("Final Round"), "final-round");
  EXPECT_EQ(fileNameOf("tap"), "tap");
}

TEST(SoundFolderTest, APlatformsOwnComesFirst) {
  std::vector<FolderFile> files;
  for (const char *path : {"s/dice-throw.wav", "s/dice-throw.ds.wav", "s/tap.3ds.wav",
                           "s/title.mid", "s/title.desktop.mid"})
    files.emplace_back(std::filesystem::path(path));
  std::vector<std::string> problems;
  const FolderFiles ds = filesFor(kNames, "ds", files, problems);
  const FolderFiles threeDs = filesFor(kNames, "3ds", files, problems);
  const FolderFiles desktop = filesFor(kNames, "desktop", files, problems);
  EXPECT_TRUE(problems.empty());
  using Files = std::map<std::string, std::filesystem::path>;
  EXPECT_EQ(ds.sounds, (Files{{"dice-throw", "s/dice-throw.ds.wav"}}));
  EXPECT_EQ(threeDs.sounds, (Files{{"dice-throw", "s/dice-throw.wav"}, {"tap", "s/tap.3ds.wav"}}));
  EXPECT_EQ(desktop.sounds, (Files{{"dice-throw", "s/dice-throw.wav"}}));
  EXPECT_EQ(ds.tunes, (Files{{"title", "s/title.mid"}}));
  EXPECT_EQ(desktop.tunes, (Files{{"title", "s/title.desktop.mid"}}));
}

// One tried among them takes the place of the folder's for the same name and
// platform, however it ends, and of no other
TEST(SoundFolderTest, AFileTriedLeavesOtherPlatformsTheirOwn) {
  std::vector<FolderFile> files;
  for (const char *path : {"s/tap.wav", "s/tap.ds.wav", "s/no.wav"})
    files.emplace_back(std::filesystem::path(path));
  std::vector<std::string> problems;
  const auto tapOn = [&](std::string_view platform) {
    return filesFor(kNames, platform, files, problems).sounds.at("tap").generic_string();
  };
  putAmong(files, FolderFile("tap.wave", "new/tap.wave"));
  EXPECT_EQ(tapOn("ds"), "s/tap.ds.wav");
  EXPECT_EQ(tapOn("3ds"), "new/tap.wave");
  putAmong(files, FolderFile("tap.ds.wav", "new/short.wav"));
  EXPECT_EQ(tapOn("ds"), "new/short.wav");
  EXPECT_EQ(tapOn("3ds"), "new/tap.wave");
  EXPECT_EQ(files.size(), 3u); // (and the other as it was)
  EXPECT_TRUE(problems.empty());
}

TEST(SoundFolderTest, WhatsWrongIsSaid) {
  EXPECT_EQ(saidOf("tap.wav"), "");
  EXPECT_EQ(saidOf("tap.3ds.wav"), "");
  for (const char *file : {"tap.WAV", "tap.wave", "title.mid", "title.MIDI", "title.ds.midi"})
    EXPECT_EQ(saidOf(file), "");
  EXPECT_EQ(saidOf("dice-trow.wav"),
            "sounds/dice-trow.wav: the game has nothing called \"dice-trow\" (is it "
            "dice-throw.wav?). Its sounds are tap, no, dice-throw and dice-knock; its tunes, title "
            "and final-round");
  EXPECT_NE(saidOf("Dice Throw.wav").find("is it dice-throw.wav?"), std::string::npos);
  EXPECT_NE(saidOf("final_round.mid").find("is it final-round.mid?"), std::string::npos);
  EXPECT_EQ(saidOf("explosion.wav").find("is it"), std::string::npos); // (like none of them)
  EXPECT_EQ(saidOf("tap.mp3"), "sounds/tap.mp3: tap is a sound, so its file is a WAV, tap.wav: "
                               "make one of this (the README says how)");
  EXPECT_NE(saidOf("tap.mid").find("so its file is a WAV"), std::string::npos);
  EXPECT_EQ(saidOf("title.wav"), "sounds/title.wav: title is a tune, so its file is a MIDI file, "
                                 "title.mid: a recording can't be one");
  EXPECT_EQ(saidOf("tap.mac.wav"),
            "sounds/tap.mac.wav: there's no platform called \"mac\": they are ds, 3ds and desktop "
            "(tap.ds.wav, say), or none for all of them (tap.wav)");
  EXPECT_FALSE(saidOf("tap").empty());
  EXPECT_FALSE(saidOf(".wav").empty());
}

// Two that differ by their endings alone: neither's taken quietly
TEST(SoundFolderTest, TwoFilesForOneNameAreSaid) {
  const auto saidOfTwo = [](const char *one, const char *other) {
    std::vector<std::string> problems;
    const std::vector<FolderFile> files{FolderFile(std::filesystem::path(one)),
                                        FolderFile(std::filesystem::path(other))};
    filesFor(kNames, "3ds", files, problems);
    return problems;
  };
  EXPECT_EQ(saidOfTwo("s/title.mid", "s/title.midi"),
            (std::vector<std::string>{
                "s/title.midi: there are two files for title, this and title.mid: keep one"}));
  EXPECT_EQ(saidOfTwo("s/tap.ds.wav", "s/tap.ds.wave").size(), 1u); // (on any platform)
  EXPECT_TRUE(saidOfTwo("s/tap.wav", "s/tap.ds.wav").empty());
}
