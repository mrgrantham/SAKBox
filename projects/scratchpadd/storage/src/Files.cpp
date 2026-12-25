#include <ScratchPadd/Storage/Files.hpp>
#include <ScratchPadd/Storage/Folders.hpp>

#include <cerrno>
#include <cstdio>

#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif
#if !defined(__NDS__) && !defined(__3DS__)
#include <filesystem>
#include <system_error>
#endif

namespace ScratchPadd::Storage {

namespace {

// Being written, and maybe only half of it there; and, on a console, whole
// but not in place of the old file yet
constexpr const char *kUnfinished = ".part", *kWhole = ".tmp";

// A whole save the one before didn't put in place (the power went) goes in
// place now, before anything else is written: with no file at `path`, it's
// the only good one. Beside a file at `path` it's of no more use.
void settleTheSaveBefore(const std::string &path) {
  const std::string whole = path + kWhole;
  if (std::FILE *there = std::fopen(path.c_str(), "rb")) {
    std::fclose(there);
    std::remove(whole.c_str());
  } else {
    std::rename(whole.c_str(), path.c_str());
  }
}

} // namespace

bool sync(std::FILE *file) {
  if (std::fflush(file) != 0)
    return false;
#if defined(_WIN32)
  return _commit(_fileno(file)) == 0;
#elif defined(__NDS__) || defined(__3DS__)
  // (both cards sync, and answer 0 when it went well: libfat's f_sync, the
  // 3DS's FSFILE_Flush. EINVAL is libfat's own fault inside, a real failure)
  return ::fsync(::fileno(file)) == 0;
#else
  // (what has no way to sync, some network disks or a pipe, answers with one
  // of these: the write itself went well)
  return ::fsync(::fileno(file)) == 0 || errno == EINVAL || errno == ENOTSUP;
#endif
}

bool saveFile(const std::string &path, std::span<const std::uint8_t> bytes, std::string &error) {
  if (!ready(error))
    return false;
  const auto slash = path.find_last_of("/\\");
  if (slash != std::string::npos && !makeFolder(path.substr(0, slash + 1))) {
    error = "can't make the folder for " + path;
    return false;
  }
  settleTheSaveBefore(path);
  const std::string unfinished = path + kUnfinished;
  std::FILE *file = std::fopen(unfinished.c_str(), "wb");
  if (!file) {
    error = "can't write " + unfinished;
    return false;
  }
  // (each is asked, whatever the one before said: a small file only reaches
  // a full disk as it's synced, and it's closed either way)
  const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
  const bool synced = sync(file);
  const bool closed = std::fclose(file) == 0;
  if (!written || !synced || !closed) {
    std::remove(unfinished.c_str());
    error = "couldn't write all of " + path + " (is the card full?)";
    return false;
  }
#if defined(__NDS__) || defined(__3DS__)
  // (their rename won't replace a file: the old goes first. The new one is
  // called .tmp by then, which loadFile() takes if a power-off comes between)
  const std::string whole = path + kWhole;
  bool inPlace = std::rename(unfinished.c_str(), whole.c_str()) == 0;
  if (inPlace) {
    std::remove(path.c_str());
    inPlace = std::rename(whole.c_str(), path.c_str()) == 0;
  }
  if (!inPlace) {
    std::remove(unfinished.c_str());
    error = "can't put the new " + path + " in place";
  }
  return inPlace;
#else
  std::error_code renameError;
  std::filesystem::rename(unfinished, path, renameError); // (replaces it, everywhere)
  if (renameError) {
    std::remove(unfinished.c_str());
    error = "can't put the new " + path + " in place: " + renameError.message();
    return false;
  }
  return true;
#endif
}

std::optional<Bytes> loadFile(const std::string &path) {
  std::string error;
  if (!ready(error))
    return std::nullopt;
  std::FILE *file = std::fopen(path.c_str(), "rb");
  // (never the .part: half a file, perhaps)
  if (!file)
    file = std::fopen((path + kWhole).c_str(), "rb");
  if (!file)
    return std::nullopt;
  Bytes bytes;
  std::uint8_t chunk[4096];
  // (a short read is the end, or an error)
  for (;;) {
    const std::size_t read = std::fread(chunk, 1, sizeof chunk, file);
    bytes.insert(bytes.end(), chunk, chunk + read);
    if (read < sizeof chunk)
      break;
  }
  const bool readToItsEnd = std::ferror(file) == 0;
  std::fclose(file);
  if (!readToItsEnd)
    return std::nullopt;
  return bytes;
}

} // namespace ScratchPadd::Storage
