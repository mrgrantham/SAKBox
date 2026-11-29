#include <CosmicHex/Handheld/PlayerNames.hpp>

#include <SeededRandom/Generator.hpp>

#include <algorithm>
#include <cctype>
#include <vector>

namespace CosmicHex::Handheld {

namespace {
// Short, easy to tell apart at a glance, each fitting a tab
constexpr std::array<std::string_view, 12> kStars{"Vega",   "Orion", "Lyra",   "Rigel",
                                                  "Nova",   "Atlas", "Juno",   "Cygnus",
                                                  "Altair", "Mira",  "Sirius", "Draco"};

bool sameName(std::string_view a, std::string_view b) {
  return std::ranges::equal(a, b, [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) ==
           std::tolower(static_cast<unsigned char>(y));
  });
}
} // namespace

PlayerNames PlayerNames::forGame(int players, int person, std::string_view yours,
                                 std::uint64_t seed) {
  PlayerNames out;
  std::vector<std::string_view> stars;
  for (const std::string_view star : kStars)
    if (!sameName(star, yours))
      stars.push_back(star);
  // (a shuffle by the game's seed: a different few each game)
  SeededRandom::Generator random(seed);
  for (std::size_t i = stars.size(); i > 1; --i)
    std::swap(stars[i - 1], stars[random.below(static_cast<std::uint32_t>(i))]);
  out.person_ = person >= 0 && person < players ? person : -1;
  std::size_t next = 0;
  for (int p = 0; p < players && p < kMaxPlayers; ++p)
    out.names_[static_cast<std::size_t>(p)] =
        p == person ? (yours.empty() ? std::string("You") : std::string(yours))
                    : std::string(stars[next++]);
  return out;
}

const std::string &PlayerNames::operator[](int player) const {
  static const std::string kNobody;
  return player >= 0 && player < kMaxPlayers ? names_[static_cast<std::size_t>(player)] : kNobody;
}

std::string PlayerNames::shortOf(int player) const {
  return (*this)[player].substr(0, kShortLetters);
}

std::string PlayerNames::winLine(const std::vector<int> &winners) const {
  if (winners.empty())
    return "";
  // (named as the moves' words name them: the person "You")
  const Cast named = cast();
  if (winners.size() == 1)
    return named.nameOf(winners.front()) + (winners.front() == named.you ? " win!" : " wins!");
  // (the others' names: "Vega", "Vega and Lyra", "Vega, Lyra and Mira")
  const bool yours = named.you >= 0 && std::ranges::find(winners, named.you) != winners.end();
  std::vector<std::string> others;
  for (const int p : winners)
    if (p != named.you)
      others.push_back(named.nameOf(p));
  std::string listed;
  for (std::size_t i = 0; i < others.size(); ++i)
    listed += (i == 0 ? "" : i + 1 == others.size() ? " and " : ", ") + others[i];
  return yours ? "You share the win with " + listed + "!" : listed + " share the win!";
}

std::string PlayerNames::upperOf(int player) const {
  std::string upper = (*this)[player];
  std::ranges::transform(upper, upper.begin(),
                         [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return upper;
}

std::string PlayerNames::initialsOf(int player) const {
  const std::string upper = upperOf(player);
  const auto sharesStart = [&](std::size_t letters) {
    for (int other = 0; other < kMaxPlayers; ++other)
      if (other != player && !(*this)[other].empty() &&
          sameName(upperOf(other).substr(0, letters), upper.substr(0, letters)))
        return true;
    return false;
  };
  std::size_t letters = 1;
  while (letters < upper.size() && sharesStart(letters))
    ++letters;
  return upper.substr(0, letters);
}

Cast PlayerNames::cast() const { return {.names = names_, .you = person_}; }

} // namespace CosmicHex::Handheld
