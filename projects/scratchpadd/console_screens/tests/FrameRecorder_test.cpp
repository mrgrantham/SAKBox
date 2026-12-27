// A recording's frames: how many there are whatever the app draws at, which
// picture each is, how big, and what's said when they can't be written. The
// time is the test's own.
#include "FrameRecorder.hpp"

#include <FullDisk.hpp>

#include <gtest/gtest.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <vector>

using ScratchPadd::FrameRecorder;
using ScratchPadd::Scene::Colour;
using namespace std::chrono_literals;

namespace {

using Clock = FrameRecorder::Clock;
using Picture = std::vector<Colour>;

// What was saved, in memory: each file's name, and its picture's first pixel
struct Saved {
  std::vector<std::string> names;
  std::vector<int> reds;
  std::vector<int> widths;

  FrameRecorder::Save save() {
    return [this](const std::string &path, std::span<const std::uint8_t> bytes, std::string &) {
      int width = 0, height = 0, channels = 0;
      stbi_uc *pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width,
                                              &height, &channels, 3);
      names.push_back(path);
      widths.push_back(width);
      reds.push_back(pixels ? pixels[0] : -1);
      stbi_image_free(pixels);
      return true;
    };
  }
};

// A picture of one pixel, told by its red
void takeOne(FrameRecorder &recorder, Clock::time_point now, int red) {
  const Picture pixels{Colour{static_cast<std::uint8_t>(red), 0, 0}};
  recorder.take(now, {1, 1, pixels}, {1, 1});
}

const Clock::time_point kStart{1000s};

std::filesystem::path scratch(const std::string &name) {
  const std::filesystem::path path = std::filesystem::path(testing::TempDir()) / name;
  std::filesystem::remove_all(path);
  return path;
}

} // namespace

// An app that draws every 17 ms is nearly always a little late for a frame
// due every 100. None's lost to that: a minute is 600 frames and the first.
TEST(FrameRecorderTest, LatenessNeverAddsUp) {
  Saved saved;
  {
    FrameRecorder recorder("folder", 100ms, saved.save());
    for (Clock::time_point now = kStart; now < kStart + 60s + 17ms; now += 17ms)
      takeOne(recorder, now, 1);
  }
  EXPECT_EQ(saved.names.size(), 601u);
  EXPECT_EQ(saved.names.front(), "folder/frame00000.png");
  EXPECT_EQ(saved.names.back(), "folder/frame00600.png");
}

// The interval is what it's told, and nothing's due between
TEST(FrameRecorderTest, TheIntervalIsItsOwn) {
  Saved saved;
  {
    FrameRecorder recorder("folder", 40ms, saved.save());
    EXPECT_TRUE(recorder.due(kStart)); // (the first: at once)
    takeOne(recorder, kStart, 1);
    EXPECT_FALSE(recorder.due(kStart + 39ms));
    takeOne(recorder, kStart + 39ms, 2);
    EXPECT_TRUE(recorder.due(kStart + 40ms));
    takeOne(recorder, kStart + 47ms, 3);
    EXPECT_TRUE(recorder.due(kStart + 80ms)); // (not 87)
  }
  EXPECT_EQ(saved.reds, (std::vector<int>{1, 3}));
}

// The app draws too late for two frames: the next picture is theirs as well
// as its own, so the recording is as long as what it's of
TEST(FrameRecorderTest, AStallKeepsItsLength) {
  Saved saved;
  {
    FrameRecorder recorder("folder", 100ms, saved.save());
    takeOne(recorder, kStart, 1);
    takeOne(recorder, kStart + 110ms, 2);
    takeOne(recorder, kStart + 430ms, 3); // (due at 200, 300 and 400)
    EXPECT_FALSE(recorder.due(kStart + 499ms));
    takeOne(recorder, kStart + 500ms, 4);
  }
  EXPECT_EQ(saved.reds, (std::vector<int>{1, 2, 3, 3, 3, 4}));
}

// ...but not through a night asleep
TEST(FrameRecorderTest, ALongGapIsNotFilled) {
  Saved saved;
  {
    FrameRecorder recorder("folder", 100ms, saved.save());
    takeOne(recorder, kStart, 1);
    takeOne(recorder, kStart + 8h, 2);
    EXPECT_FALSE(recorder.due(kStart + 8h + 99ms));
    takeOne(recorder, kStart + 8h + 100ms, 3);
  }
  EXPECT_EQ(saved.reds, (std::vector<int>{1, 2, 3}));
}

// Width and height each by its own scale: at 125% across and 150% down, what
// each pixel written shows is what's at its place in the picture, to its far
// corner
TEST(FrameRecorderTest, EachDirectionHasItsOwnScale) {
  struct Case {
    int width, height; // the picture's
    int asWide, asHigh;
  };
  for (const Case &c :
       {Case{125, 125, 100, 100}, Case{150, 150, 100, 100}, Case{125, 150, 100, 100},
        Case{200, 200, 100, 100}, Case{100, 100, 100, 100}, Case{50, 80, 100, 100},
        Case{151, 127, 100, 99}}) {
    SCOPED_TRACE(testing::Message() << c.width << " x " << c.height);
    // (each pixel says where it is; exactly as many as there are, so that
    // reading past them is caught: this runs with ASan too)
    Picture pixels;
    for (int y = 0; y < c.height; ++y)
      for (int x = 0; x < c.width; ++x)
        pixels.push_back({static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), 7});
    pixels.shrink_to_fit();
    const std::filesystem::path folder = scratch("scales");
    {
      FrameRecorder recorder(folder.string());
      recorder.take(kStart, {c.width, c.height, pixels}, {c.asWide, c.asHigh});
    }
    int width = 0, height = 0, channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> read(
        stbi_load((folder / "frame00000.png").string().c_str(), &width, &height, &channels, 3),
        stbi_image_free);
    ASSERT_NE(read, nullptr);
    EXPECT_EQ(width, c.asWide);
    EXPECT_EQ(height, c.asHigh);
    int wrong = 0;
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) {
        const stbi_uc *at = read.get() + (static_cast<std::ptrdiff_t>(y) * width + x) * 3;
        wrong += at[0] != x * c.width / c.asWide || at[1] != y * c.height / c.asHigh || at[2] != 7;
      }
    EXPECT_EQ(wrong, 0);
  }
}

// No picture yet, or fewer pixels than it says: nothing's written, and the
// frame's still due
TEST(FrameRecorderTest, ThereMustBeAPicture) {
  Saved saved;
  {
    FrameRecorder recorder("folder", 100ms, saved.save());
    const Picture three(3);
    recorder.take(kStart, {0, 0, {}}, {10, 10});
    recorder.take(kStart, {2, 2, three}, {2, 2});
    recorder.take(kStart, {3, 1, three}, {0, 0});
    EXPECT_TRUE(recorder.due(kStart));
    takeOne(recorder, kStart, 9);
  }
  EXPECT_EQ(saved.reds, std::vector<int>{9});
}

// The folder's made, with those above it
TEST(FrameRecorderTest, ItsFolderIsMade) {
  const std::filesystem::path folder = scratch("recordings") / "today" / "one";
  {
    FrameRecorder recorder(folder.string());
    takeOne(recorder, kStart, 1);
    takeOne(recorder, kStart + 100ms, 2);
  }
  EXPECT_TRUE(std::filesystem::exists(folder / "frame00000.png"));
  EXPECT_TRUE(std::filesystem::exists(folder / "frame00001.png"));
}

// A folder that can't be written in: said once, and nothing more is due
TEST(FrameRecorderTest, AFolderItCannotWriteInIsSaidOnce) {
  const std::filesystem::path file = scratch("a_file");
  std::ofstream(file) << "a file, where the folder would go";
  testing::internal::CaptureStderr();
  std::string error;
  {
    FrameRecorder recorder((file / "frames").string());
    Clock::time_point now = kStart;
    takeOne(recorder, now, 1);
    // (it's written on another thread)
    for (int waited = 0; recorder.error().empty() && waited < 5000; ++waited)
      std::this_thread::sleep_for(1ms);
    for (int i = 0; i < 20; ++i)
      takeOne(recorder, now += 100ms, 2);
    EXPECT_FALSE(recorder.due(now + 1s));
    error = recorder.error();
  }
  const std::string said = testing::internal::GetCapturedStderr();
  EXPECT_NE(error.find("frame00000.png"), std::string::npos) << error;
  EXPECT_EQ(said, "The recording stopped: " + error + "\n");
}

// A frame's written as itself, not beside its place and then put there
TEST(FrameRecorderTest, OnlyItsFramesAreWritten) {
  const std::filesystem::path folder = scratch("only_frames");
  // (in the way of a file written beside the first frame's, as a save is)
  std::filesystem::create_directories(folder / "frame00000.png.part");
  testing::internal::CaptureStderr();
  {
    FrameRecorder recorder(folder.string());
    takeOne(recorder, kStart, 1);
    takeOne(recorder, kStart + 100ms, 2);
  }
  EXPECT_EQ(testing::internal::GetCapturedStderr(), "");
  EXPECT_TRUE(std::filesystem::exists(folder / "frame00000.png"));
  EXPECT_TRUE(std::filesystem::exists(folder / "frame00001.png"));
}

#if !defined(_WIN32) // (FullDisk)
// The disk fills up: the frames before are there, the one that doesn't fit
// isn't, not half of it either, and it's said once, by its name
TEST(FrameRecorderTest, AFullDiskEndsItAtTheFrameThatDoesntFit) {
  const std::filesystem::path folder = scratch("full_disk");
  // (a picture that compresses to more than the disk has: no two pixels alike)
  constexpr int kSide = 64;
  Picture busy;
  busy.reserve(static_cast<std::size_t>(kSide) * kSide);
  std::minstd_rand noise(1);
  for (int i = 0; i < kSide * kSide; ++i) {
    const auto bits = static_cast<std::uint32_t>(noise());
    busy.push_back({static_cast<std::uint8_t>(bits >> 4), static_cast<std::uint8_t>(bits >> 12),
                    static_cast<std::uint8_t>(bits >> 20)});
  }
  testing::internal::CaptureStderr();
  std::string error;
  {
    const FullDisk full(1000);
    FrameRecorder recorder(folder.string());
    takeOne(recorder, kStart, 1);
    recorder.take(kStart + 100ms, {kSide, kSide, busy}, {kSide, kSide});
    for (int waited = 0; recorder.error().empty() && waited < 5000; ++waited)
      std::this_thread::sleep_for(1ms);
    takeOne(recorder, kStart + 200ms, 3);
    error = recorder.error();
  }
  const std::string said = testing::internal::GetCapturedStderr();
  EXPECT_NE(error.find("frame00001.png"), std::string::npos) << error;
  EXPECT_EQ(said, "The recording stopped: " + error + "\n");
  std::vector<std::string> left;
  for (const auto &file : std::filesystem::directory_iterator(folder))
    left.push_back(file.path().filename().string());
  EXPECT_EQ(left, std::vector<std::string>{"frame00000.png"});
}
#endif

// Writing falls behind: the app isn't held up, the pictures past the most
// that can wait are left out, the one before kept in place of each, so there
// are still as many frames, and it's said how many
TEST(FrameRecorderTest, ASlowDiskLeavesPicturesOutNotFrames) {
  Saved saved;
  std::mutex mutex;
  std::condition_variable changed;
  bool writing = false, disk = false;
  const auto slow = [&, save = saved.save()](const std::string &path,
                                             std::span<const std::uint8_t> bytes,
                                             std::string &error) {
    std::unique_lock lock(mutex);
    writing = true;
    changed.notify_all();
    changed.wait(lock, [&] { return disk; });
    return save(path, bytes, error);
  };
  testing::internal::CaptureStderr();
  constexpr int kMost = static_cast<int>(FrameRecorder::kMostWaiting);
  {
    FrameRecorder recorder("folder", 100ms, slow);
    takeOne(recorder, kStart, 0);
    {
      std::unique_lock lock(mutex);
      changed.wait(lock, [&] { return writing; });
    }
    // (the first is being written; as many as can wait, and three more)
    for (int i = 1; i <= kMost + 3; ++i)
      takeOne(recorder, kStart + i * 100ms, i);
    {
      const std::scoped_lock lock(mutex);
      disk = true;
    }
    changed.notify_all();
  }
  const std::string said = testing::internal::GetCapturedStderr();
  std::vector<int> expected;
  for (int i = 0; i <= kMost + 3; ++i)
    expected.push_back(std::min(i, kMost));
  EXPECT_EQ(saved.reds, expected);
  EXPECT_NE(said.find("left out 3 pictures"), std::string::npos) << said;
}
