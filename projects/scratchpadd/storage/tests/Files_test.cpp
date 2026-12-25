#include <ScratchPadd/Storage/Files.hpp>

#include "FullDisk.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using ScratchPadd::Storage::Bytes;

namespace {
std::string scratch(const std::string &name) {
  const char *tmp = std::getenv("TEST_TMPDIR"); // (Bazel's; else the system's)
  return std::string(tmp ? tmp : "/tmp") + "/files/" + name;
}
Bytes bytesOf(const std::string &text) { return Bytes(text.begin(), text.end()); }
// An empty folder of the test's own, to see all that a save leaves in it
std::string emptyFolder(const std::string &name) {
  std::filesystem::remove_all(scratch(name));
  std::filesystem::create_directories(scratch(name));
  return scratch(name) + "/";
}
std::size_t filesIn(const std::string &folder) {
  const std::filesystem::directory_iterator files(folder);
  return static_cast<std::size_t>(std::distance(begin(files), end(files)));
}
} // namespace

// A save replaces the file whole (its folder made), leaving no .tmp behind,
// and loads back as it was
TEST(FilesTest, SavesWholeAndLoadsBack) {
  const std::string path = scratch("saves/slot1.bin");
  std::string error;
  ASSERT_TRUE(ScratchPadd::Storage::saveFile(path, bytesOf("first"), error)) << error;
  ASSERT_TRUE(ScratchPadd::Storage::saveFile(path, bytesOf("second, longer"), error)) << error;
  EXPECT_EQ(ScratchPadd::Storage::loadFile(path), bytesOf("second, longer"));
  EXPECT_FALSE(std::filesystem::exists(path + ".tmp"));
}

// A save that didn't get put in place (power lost between removing the old
// file and renaming, on a console) is loaded from its .tmp; nothing at all
// loads as nothing
TEST(FilesTest, LoadsASaveNotPutInPlaceAndNothingFromNothing) {
  const std::string path = scratch("half/slot.bin");
  std::filesystem::create_directories(scratch("half"));
  std::ofstream(path + ".tmp", std::ios::binary) << "whole";
  EXPECT_EQ(ScratchPadd::Storage::loadFile(path), bytesOf("whole"));
  EXPECT_FALSE(ScratchPadd::Storage::loadFile(scratch("nothing/here.bin")).has_value());
}

// Where it can't write, it says so
TEST(FilesTest, SaysWhyItCouldntSave) {
  const std::string blocker = scratch("blocker");
  std::filesystem::create_directories(scratch(""));
  std::ofstream(blocker).close(); // a file where a folder should be
  ASSERT_TRUE(std::filesystem::is_regular_file(blocker));
  std::string error;
  EXPECT_FALSE(ScratchPadd::Storage::saveFile(blocker + "/inside.bin", bytesOf("x"), error));
  EXPECT_FALSE(error.empty());
}

// What can't be read isn't a file that ends there: a folder opens as a file
// on a Mac and Linux, and every read of it fails
TEST(FilesTest, AReadThatFailsLoadsNothing) {
  EXPECT_FALSE(ScratchPadd::Storage::loadFile(emptyFolder("unreadable")).has_value());
}

// A console's save left whole as its .tmp (the old file removed, the power
// gone before the rename) doesn't stay beside the next one
TEST(FilesTest, TheNextSaveClearsUpAfterOneNotPutInPlace) {
  const std::string folder = emptyFolder("clears");
  std::ofstream(folder + "slot.bin.tmp", std::ios::binary) << "whole";
  std::string error;
  ASSERT_TRUE(ScratchPadd::Storage::saveFile(folder + "slot.bin", bytesOf("next"), error)) << error;
  EXPECT_EQ(ScratchPadd::Storage::loadFile(folder + "slot.bin"), bytesOf("next"));
  EXPECT_EQ(filesIn(folder), 1u);
}

#if !defined(_WIN32) // (FullDisk)
// A save on a full disk says so, keeps the save before and leaves nothing
// else behind
TEST(FilesTest, AFullDiskKeepsTheSaveBefore) {
  const std::string folder = emptyFolder("full");
  const std::string path = folder + "slot.bin";
  const Bytes good(3000, 'g');
  std::string error;
  ASSERT_TRUE(ScratchPadd::Storage::saveFile(path, good, error)) << error;
  bool saved = true;
  {
    const FullDisk full(1000);
    saved = ScratchPadd::Storage::saveFile(path, Bytes(3000, 'n'), error);
  }
  EXPECT_FALSE(saved);
  EXPECT_FALSE(error.empty());
  EXPECT_TRUE(ScratchPadd::Storage::loadFile(path) == good);
  EXPECT_EQ(filesIn(folder), 1u);
}

// The same when the save before is only there as a console's .tmp
TEST(FilesTest, AFullDiskKeepsASaveNotPutInPlace) {
  const std::string folder = emptyFolder("full_tmp");
  std::ofstream(folder + "slot.bin.tmp", std::ios::binary) << "whole";
  std::string error;
  {
    const FullDisk full(1000);
    EXPECT_FALSE(ScratchPadd::Storage::saveFile(folder + "slot.bin", Bytes(3000, 'n'), error));
  }
  EXPECT_TRUE(ScratchPadd::Storage::loadFile(folder + "slot.bin") == bytesOf("whole"));
}

// The very first save cut off midway (the power gone, here the process
// killed) loads as nothing, not as the half that was written
TEST(FilesTest, AFirstSaveCutOffLoadsAsNothing) {
  const std::string folder = emptyFolder("cut_off");
  const std::string path = folder + "slot.bin";
  EXPECT_EXIT(
      {
        const FullDisk full(1000, /*andDie=*/true);
        std::string error;
        ScratchPadd::Storage::saveFile(path, Bytes(3000, 'n'), error);
      },
      ::testing::KilledBySignal(SIGXFSZ), "");
  EXPECT_EQ(filesIn(folder), 1u); // (the half)
  EXPECT_FALSE(ScratchPadd::Storage::loadFile(path).has_value());
  std::string error;
  ASSERT_TRUE(ScratchPadd::Storage::saveFile(path, bytesOf("whole"), error)) << error;
  EXPECT_EQ(ScratchPadd::Storage::loadFile(path), bytesOf("whole"));
  EXPECT_EQ(filesIn(folder), 1u);
}
#endif
