// FrameRecorder.hpp - what an app draws, kept as numbered PNGs in a folder
// (frame00000.png on), so many a second however fast or slowly it draws:
//
//   FrameRecorder recorder(folder);        // ten a second
//   // after each frame the app draws:
//   if (recorder.due(now)) {               // (reading a frame back takes a while)
//     Scene::Desktop::readFrame(renderer, frame);
//     recorder.take(now, {frame.width, frame.height, frame.pixels}, {width, height});
//   }
//
// Frame n is due n intervals after the first, however late the ones before
// were taken, so played at that rate a recording keeps the app's own time. If
// the app draws too late for some, the picture it draws next is kept for them
// too: a stall shows as one.
//
// They're compressed and written on a thread of its own: that takes longer
// than most apps' frames do (40 ms for 1440 x 900), and would slow what's
// being recorded. If it can't keep up the app still isn't held up: once
// kMostWaiting wait, a picture's left out, the newest one waiting is kept in
// its place, and how many is said at the end.
#pragma once

#include <ScratchPadd/Scene/Types.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace ScratchPadd {

class FrameRecorder {
public:
  using Clock = std::chrono::steady_clock;
  struct Size {
    int width = 0, height = 0;
  };
  // Rows from the top
  struct Picture {
    int width = 0, height = 0;
    std::span<const Scene::Colour> pixels;
  };
  // writeFrame, or a test's own
  using Save = std::function<bool(const std::string &path, std::span<const std::uint8_t> bytes,
                                  std::string &error)>;
  // One frame's file (its folder made if it isn't there), written straight to
  // its place and not synced, as a save is (Storage::saveFile): a recording cut
  // off by a power cut is made again. False, with `error` naming the file, if
  // it couldn't be written; no half of it is left
  static bool writeFrame(const std::string &path, std::span<const std::uint8_t> bytes,
                         std::string &error);

  // The pictures waiting to be written, at most (5 MB each at 1440 x 900)
  static constexpr std::size_t kMostWaiting = 8;
  // The longest gap one picture's kept through: after a longer one (the
  // computer was asleep) the recording goes on from there
  static constexpr Clock::duration kLongestGap = std::chrono::seconds(10);

  // Into `folder` (made if it isn't there), a frame every `interval` (a
  // millisecond at least)
  explicit FrameRecorder(std::string folder,
                         Clock::duration interval = std::chrono::milliseconds(100),
                         Save save = writeFrame);
  // Writes what's still waiting first
  ~FrameRecorder();
  FrameRecorder(const FrameRecorder &) = delete;
  FrameRecorder &operator=(const FrameRecorder &) = delete;

  // Whether a frame's due (the first is at once). None is after an error.
  bool due(Clock::time_point now) const;
  // The frame due, written `size` big: a pixel of `picture`'s for each (a
  // Retina screen's picture, twice the window's points across, at half its
  // size), its width and height each by their own scale. Nothing if none's
  // due, or there's no picture (what was due still is).
  void take(Clock::time_point now, const Picture &picture, Size size);

  // Why the recording stopped, empty while it hasn't: the first write that
  // failed ends it, and is said on stderr
  std::string error() const;

private:
  // A picture as it's written: RGB, for `times` frames in turn
  struct Waiting {
    Size size;
    std::vector<std::uint8_t> rgb;
    long long times = 1;
  };

  void writeThem();
  void stopFor(const std::string &error);

  std::string folder_;
  Clock::duration interval_;
  Save save_;
  std::optional<Clock::time_point> next_; // (when the next frame's due)

  mutable std::mutex mutex_; // (over what follows)
  std::condition_variable wake_;
  std::deque<Waiting> waiting_;
  int leftOut_ = 0;
  std::string error_;
  bool finishing_ = false;
  std::atomic<bool> stopped_ = false; // (an error: nothing more is due)

  std::thread writer_; // (last: it uses the rest)
};

} // namespace ScratchPadd
