#include <ScratchPadd/Audio/SoundFiles/SoundFolder.hpp>

#include <algorithm>
#include <cctype>
#include <format>
#include <numeric>
#include <optional>

namespace ScratchPadd::Audio::SoundFiles {

namespace {

bool among(std::span<const std::string> words, std::string_view word) {
  return std::ranges::find(words, word) != words.end();
}

// How many letters to change, add or take out to make one the other
std::size_t apart(std::string_view a, std::string_view b) {
  std::vector<std::size_t> row(b.size() + 1);
  std::iota(row.begin(), row.end(), std::size_t{0});
  for (std::size_t i = 0; i < a.size(); ++i) {
    std::size_t corner = row[0];
    row[0] = i + 1;
    for (std::size_t j = 0; j < b.size(); ++j) {
      const std::size_t changed = corner + (a[i] == b[j] ? 0 : 1);
      corner = row[j + 1];
      row[j + 1] = std::min({changed, row[j] + 1, corner + 1});
    }
  }
  return row.back();
}

// The name a wrong one was likely meant to be
std::optional<std::string> meant(const FolderNames &names, std::string_view wrong) {
  const std::string tidy = fileNameOf(wrong);
  std::optional<std::string> nearest;
  std::size_t least = tidy.size() / 4 + 2; // (a letter in three or four wrong, at most)
  for (const auto *some : {&names.sounds, &names.tunes})
    for (const std::string &name : *some)
      if (const std::size_t far = apart(tidy, name); far < least) {
        least = far;
        nearest = name;
      }
  return nearest;
}

} // namespace

std::string fileNameOf(std::string_view name) {
  std::string file;
  for (const char letter : name)
    file += letter == ' ' || letter == '_'
                ? '-'
                : static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
  return file;
}

void putAmong(std::vector<FolderFile> &files, const FolderFile &file) {
  // (what comes before its ending: a name, or a name and a platform)
  const auto whatFor = [](const FolderFile &one) {
    return one.name.substr(0, one.name.rfind('.'));
  };
  std::erase_if(files, [&](const FolderFile &one) { return whatFor(one) == whatFor(file); });
  files.push_back(file);
}

std::string listed(std::span<const std::string> words) {
  std::string all;
  for (std::size_t i = 0; i < words.size(); ++i)
    all += (i == 0 ? "" : i + 1 == words.size() ? " and " : ", ") + words[i];
  return all;
}

FolderFiles filesFor(const FolderNames &names, std::string_view platform,
                     std::span<const FolderFile> files, std::vector<std::string> &problems) {
  FolderFiles found;
  std::map<std::string, std::filesystem::path> everywhere[2]; // (the sounds', the tunes')
  std::map<std::string, std::string> seen; // (a name and platform's file, to find two for one)
  for (const FolderFile &file : files) {
    const auto wrong = [&](const std::string &why) {
      problems.push_back(file.path.generic_string() + ": " + why);
    };
    // (NAME.wav, or one platform's own: NAME.PLATFORM.wav)
    const std::size_t last = std::min(file.name.rfind('.'), file.name.size());
    const std::size_t first = std::min(file.name.find('.'), file.name.size());
    const std::string name = file.name.substr(0, first),
                      ending = fileNameOf(file.name.substr(last));
    const bool isWav = ending == ".wav" || ending == ".wave";
    const bool isMidi = ending == ".mid" || ending == ".midi";
    const std::string only = first < last ? file.name.substr(first + 1, last - first - 1) : "";
    const bool sound = among(names.sounds, name), tune = among(names.tunes, name);
    if (!sound && !tune) {
      std::string perhaps;
      if (const auto near = meant(names, name))
        perhaps = std::format(" (is it {}{}?)", *near, among(names.tunes, *near) ? ".mid" : ".wav");
      wrong(std::format("the game has nothing called \"{}\"{}. Its sounds are {}; its tunes, {}",
                        name, perhaps, listed(names.sounds), listed(names.tunes)));
    } else if (sound ? !isWav : !isMidi) {
      if (sound)
        wrong(std::format("{0} is a sound, so its file is a WAV, {0}.wav: make one of this (the "
                          "README says how)",
                          name));
      else
        wrong(std::format("{0} is a tune, so its file is a MIDI file, {0}.mid: a recording can't "
                          "be one",
                          name));
    } else if (!only.empty() && !among(names.platforms, only)) {
      wrong(std::format(
          "there's no platform called \"{}\": they are {} ({}.{}{}, say), or none for "
          "all of them ({}{})",
          only, listed(names.platforms), name, names.platforms.front(), ending, name, ending));
    } else if (const auto [other, added] =
                   seen.emplace(std::format("{}.{}", name, only), file.name);
               !added) {
      wrong(std::format("there are two files for {}{}{}, this and {}: keep one", name,
                        only.empty() ? "" : " on ", only, other->second));
    } else if (only.empty()) {
      everywhere[tune ? 1 : 0].emplace(name, file.path);
    } else if (only == platform) {
      (tune ? found.tunes : found.sounds).emplace(name, file.path);
    }
  }
  // (a platform's own first: the plain one only where it has none)
  found.sounds.merge(everywhere[0]);
  found.tunes.merge(everywhere[1]);
  return found;
}

} // namespace ScratchPadd::Audio::SoundFiles
