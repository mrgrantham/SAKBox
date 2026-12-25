// FullDisk.hpp - what writing meets on a full disk or card, for tests: while
// it lasts, this process can't make any file bigger than `bytes`. A write
// that crosses that is cut short there, and the next fails. Not on Windows,
// which has no such limit.
#pragma once

#if !defined(_WIN32)

#include <gtest/gtest.h>

#include <sys/resource.h>

#include <csignal>

class FullDisk {
public:
  // `andDie`: the write that fails ends the process instead, as a power-off
  // midway through a save would
  explicit FullDisk(rlim_t bytes, bool andDie = false)
      : signalBefore_(std::signal(SIGXFSZ, andDie ? SIG_DFL : SIG_IGN)) {
    EXPECT_EQ(::getrlimit(RLIMIT_FSIZE, &before_), 0);
    rlimit limit = before_;
    limit.rlim_cur = bytes;
    EXPECT_EQ(::setrlimit(RLIMIT_FSIZE, &limit), 0);
  }
  ~FullDisk() {
    ::setrlimit(RLIMIT_FSIZE, &before_);
    std::signal(SIGXFSZ, signalBefore_);
  }
  FullDisk(const FullDisk &) = delete;
  FullDisk &operator=(const FullDisk &) = delete;

private:
  void (*signalBefore_)(int);
  rlimit before_{};
};

#endif
