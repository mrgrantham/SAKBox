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
} // namespace

bool PlayerNames::sameName(std::string_view a, std::string_view b) {
  return std::ranges::equal(a, b, [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) ==
           std::tolower(static_cast<unsigned char>(y));
  });
}

PlayerNames PlayerNames::forGame(int players, int person, std::string_view yours,
                                 std::uint64_t seed) {
  Seating seating;
  seating.players = players;
  if (person >= 0 && person < players && person < kMaxPlayers) {
    seating.seats[static_cast<std::size_t>(person)] = Seat::Person;
    seating.names[static_cast<std::size_t>(person)] = yours;
  }
  return forGame(seating, seed);
}

PlayerNames PlayerNames::forGame(const Seating &seating, std::uint64_t seed) {
  PlayerNames out;
  out.people_ = seating.people();
  out.person_ = seating.firstPerson();
  // (the stars not a person's name, shuffled by the game's seed: a
  // different few each game)
  std::vector<std::string_view> stars;
  for (const std::string_view star : kStars)
    if (std::ranges::none_of(seating.names,
                             [&](const std::string &name) { return sameName(star, name); }))
      stars.push_back(star);
  SeededRandom::Generator random(seed);
  for (std::size_t i = stars.size(); i > 1; --i)
    std::swap(stars[i - 1], stars[random.below(static_cast<std::uint32_t>(i))]);
  std::size_t next = 0;
  for (int p = 0; p < seating.players && p < kMaxPlayers; ++p) {
    const auto seat = static_cast<std::size_t>(p);
    out.isPerson_[seat] = seating.isPerson(p);
    const std::string &given = seating.names[seat];
    out.names_[seat] = !out.isPerson_[seat] ? std::string(stars[next++])
                       : !given.empty()     ? given
                       : out.people_ == 1   ? std::string("You")
                                            : std::string(seatName(p));
  }
  return out;
}

PlayerNames PlayerNames::ofTable(int players, const std::array<std::string, kMaxPlayers> &names,
                                 const std::array<bool, kMaxPlayers> &people, int you) {
  PlayerNames out;
  out.apart_ = true;
  for (int p = 0; p < players && p < kMaxPlayers; ++p) {
    const auto seat = static_cast<std::size_t>(p);
    out.names_[seat] = names[seat];
    out.isPerson_[seat] = people[seat];
    out.people_ += people[seat] ? 1 : 0;
  }
  out.person_ = out.isPerson(you) ? you : -1;
  return out;
}

std::string_view PlayerNames::seatName(int seat) {
  // (as Palette::kPlayers: red, blue, white, yellow)
  static constexpr std::array<std::string_view, kMaxPlayers> kColours{"Red", "Blue", "White",
                                                                      "Yellow"};
  return kColours[static_cast<std::size_t>(seat) % kColours.size()];
}

bool PlayerNames::isPerson(int seat) const {
  return seat >= 0 && seat < kMaxPlayers && isPerson_[static_cast<std::size_t>(seat)];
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

Cast PlayerNames::cast() const {
  // (a table between devices: you by your own device, the others' cards
  // theirs alone)
  if (apart_)
    return {.names = names_, .you = person_, .onlookers = false};
  if (shared())
    return {.names = names_, .you = -1, .onlookers = false};
  return {.names = names_, .you = person_};
}

} // namespace CosmicHex::Handheld
