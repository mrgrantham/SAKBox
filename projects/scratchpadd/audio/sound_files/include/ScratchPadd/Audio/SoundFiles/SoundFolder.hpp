#pragma once

// A folder of a project's own sounds: which file goes with which of its
// names, on which platform, and what to tell the person who put them there
// when one can't be used. A project gives its names (its moments', its
// tunes'); a file there named after one is that one's:
//
//   dice-throw.wav      the sound "dice throw", everywhere
//   dice-throw.ds.wav   ...the DS's own, in place of it
//   title.mid           the tune "title"
//
// Every file in the folder is looked at, whatever its ending, so that a name
// with a letter wrong is said rather than passed over.
//
//   std::vector<std::string> problems;
//   const FolderFiles files = filesFor(names, "ds", paths, problems);

#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ScratchPadd::Audio::SoundFiles {

// A project's name as a file's: its spaces dashes, its letters small
std::string fileNameOf(std::string_view name);

// What a project's folder can hold (each as fileNameOf makes it)
struct FolderNames {
  std::vector<std::string> sounds, tunes, platforms;
};

// A file there: its name, which says what it's for, and where it is (its
// name's own place, unless it's one being tried under another name)
struct FolderFile {
  explicit FolderFile(const std::filesystem::path &path)
      : name(path.filename().string()), path(path) {}
  FolderFile(std::string name, std::filesystem::path path)
      : name(std::move(name)), path(std::move(path)) {}
  std::string name;
  std::filesystem::path path;
};

// The files a platform uses, by the name each is for
struct FolderFiles {
  std::map<std::string, std::filesystem::path> sounds, tunes;
};

// `platform`'s files among `files` (every one in the folder); each that
// isn't any platform's, a line in `problems`: which file, what's wrong, what
// to do
FolderFiles filesFor(const FolderNames &names, std::string_view platform,
                     std::span<const FolderFile> files, std::vector<std::string> &problems);

// `file` put among `files`, to try it there, in place of the one for the same
// name and platform, if there is one: another platform's own stays that
// platform's (tap.wav tried leaves tap.ds.wav, which the DS still plays)
void putAmong(std::vector<FolderFile> &files, const FolderFile &file);

// "a, b and c"
std::string listed(std::span<const std::string> words);

} // namespace ScratchPadd::Audio::SoundFiles
