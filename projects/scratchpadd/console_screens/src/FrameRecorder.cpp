#include "FrameRecorder.hpp"

#include <ScratchPadd/Storage/Folders.hpp>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <utility>

namespace ScratchPadd {

namespace {

// `picture`, `size` big, as RGB
std::vector<std::uint8_t> scaled(const FrameRecorder::Picture &picture, FrameRecorder::Size size) {
  // (each less than the picture's own size, as x and y are less than `size`'s)
  const auto across = [&](int x) {
    return static_cast<std::size_t>(static_cast<long long>(x) * picture.width / size.width);
  };
  const auto down = [&](int y) {
    return static_cast<std::size_t>(static_cast<long long>(y) * picture.height / size.height);
  };
  std::vector<std::uint8_t> rgb(static_cast<std::size_t>(size.width) *
                                static_cast<std::size_t>(size.height) * 3);
  std::uint8_t *to = rgb.data();
  for (int y = 0; y < size.height; ++y) {
    const std::span<const Scene::Colour> row = picture.pixels.subspan(
        down(y) * static_cast<std::size_t>(picture.width), static_cast<std::size_t>(picture.width));
    for (int x = 0; x < size.width; ++x) {
      const Scene::Colour &c = row[across(x)];
      *to++ = c.r;
      *to++ = c.g;
      *to++ = c.b;
    }
  }
  return rgb;
}

std::vector<std::uint8_t> asPng(const std::vector<std::uint8_t> &rgb, FrameRecorder::Size size) {
  std::vector<std::uint8_t> png;
  stbi_write_png_to_func(
      [](void *to, void *bytes, int count) {
        const auto *from = static_cast<const std::uint8_t *>(bytes);
        auto &all = *static_cast<std::vector<std::uint8_t> *>(to);
        all.insert(all.end(), from, from + count);
      },
      &png, size.width, size.height, 3, rgb.data(), size.width * 3);
  return png;
}

} // namespace

bool FrameRecorder::writeFrame(const std::string &path, std::span<const std::uint8_t> bytes,
                               std::string &error) {
  std::FILE *file = std::fopen(path.c_str(), "wb");
  if (!file && Storage::makeFolder(path.substr(0, path.find_last_of("/\\") + 1)))
    file = std::fopen(path.c_str(), "wb");
  if (!file) {
    error = "can't write " + path;
    return false;
  }
  // (closed whatever was written: the last of it only reaches the disk then)
  const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
  const bool closed = std::fclose(file) == 0;
  if (!written || !closed) {
    std::remove(path.c_str());
    error = "couldn't write all of " + path + " (is the disk full?)";
    return false;
  }
  return true;
}

FrameRecorder::FrameRecorder(std::string folder, Clock::duration interval, Save save)
    : folder_(std::move(folder)),
      interval_(std::max<Clock::duration>(interval, std::chrono::milliseconds(1))),
      save_(std::move(save)), writer_([this] { writeThem(); }) {}

FrameRecorder::~FrameRecorder() {
  {
    const std::scoped_lock lock(mutex_);
    finishing_ = true;
  }
  wake_.notify_one();
  writer_.join();
  if (leftOut_ > 0)
    std::fprintf(stderr,
                 "The recording left out %d pictures (the one before kept in place of each): "
                 "they came faster than they could be written\n",
                 leftOut_);
}

bool FrameRecorder::due(Clock::time_point now) const {
  return !stopped_ && (!next_ || now >= *next_);
}

void FrameRecorder::take(Clock::time_point now, const Picture &picture, Size size) {
  if (!due(now) || size.width <= 0 || size.height <= 0 || picture.width <= 0 ||
      picture.height <= 0 ||
      picture.pixels.size() <
          static_cast<std::size_t>(picture.width) * static_cast<std::size_t>(picture.height))
    return;
  // Every frame that's come due since the last taken is this picture
  const Clock::time_point first = next_.value_or(now);
  long long times = (now - first) / interval_ + 1;
  next_ = first + times * interval_;
  if (now - first > kLongestGap) {
    times = 1;
    next_ = now + interval_;
  }
  {
    const std::scoped_lock lock(mutex_);
    if (waiting_.size() >= kMostWaiting) {
      waiting_.back().times += times;
      ++leftOut_;
      return;
    }
  }
  // (only this thread adds to them, so there's room still)
  Waiting ready{.size = size, .rgb = scaled(picture, size), .times = times};
  {
    const std::scoped_lock lock(mutex_);
    waiting_.push_back(std::move(ready));
  }
  wake_.notify_one();
}

std::string FrameRecorder::error() const {
  const std::scoped_lock lock(mutex_);
  return error_;
}

// The writer's thread: the pictures in turn, until it's told to finish and
// there are no more, or one can't be written
void FrameRecorder::writeThem() {
  int frame = 0;
  for (;;) {
    Waiting next;
    {
      std::unique_lock lock(mutex_);
      wake_.wait(lock, [this] { return finishing_ || !waiting_.empty(); });
      if (waiting_.empty())
        return;
      next = std::move(waiting_.front());
      waiting_.pop_front();
    }
    const std::vector<std::uint8_t> png = asPng(next.rgb, next.size);
    if (png.empty())
      return stopFor("no memory to compress a frame");
    for (long long i = 0; i < next.times; ++i) {
      char name[32];
      std::snprintf(name, sizeof(name), "/frame%05d.png", frame++);
      std::string error;
      if (!save_(folder_ + name, png, error))
        return stopFor(error);
    }
  }
}

void FrameRecorder::stopFor(const std::string &error) {
  std::fprintf(stderr, "The recording stopped: %s\n", error.c_str());
  stopped_ = true;
  const std::scoped_lock lock(mutex_);
  error_ = error;
  waiting_.clear();
}

} // namespace ScratchPadd
