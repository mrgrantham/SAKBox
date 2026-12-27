// A game between devices on the touch panel: the lobby (LobbyScreen), the
// host's choices stepped through (the players never fewer than are in,
// the board one for the count, what happens when one drops), Leave and
// Start, and a joiner's view with nothing to change; joining (JoinScreen),
// the code and the host's address typed on the keyboard with digits, Join
// once both are there, and where it's got (looking, refused, in as many
// lines as it takes); the tables heard nearby, one picked filling in where
// it is, those that can't be joined dimmed, a few at a time. Their pictures,
// on a DS's screen and a 3DS's, written out to look at
#include <CosmicHex/Handheld/JoinScreen.hpp>
#include <CosmicHex/Handheld/LobbyScreen.hpp>
#include <CosmicHex/Handheld/TableMessages.hpp>
#include <CosmicHex/Handheld/TextMeasure.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;

namespace {
const TableLobby kTwoIn{
    .players = 4, .board = "R3", .botAfterSeconds = 0, .people = {"James", "Lee"}, .you = 0};

// Tables heard nearby: two to join, one full, one on another version
const std::vector<TableNearby> kNearby{
    {.address = "192.168.4.45", .port = 5007, .id = 11, .host = "James", .people = 2, .players = 4},
    {.address = "192.168.4.61", .port = 5107, .id = 22, .host = "Vega", .people = 1, .players = 3},
    {.address = "192.168.4.70", .port = 5007, .id = 33, .host = "Lyra", .people = 2, .players = 2},
    {.address = "192.168.4.72",
     .port = 5007,
     .id = 44,
     .host = "Orion",
     .people = 1,
     .players = 4,
     .sameRules = false},
};

// The words on the rows shown
std::vector<std::string> rowsShown(const JoinScreen &screen) {
  std::vector<std::string> rows;
  for (const auto &button : screen.buttons())
    if (button.id >= JoinScreen::IdTable && button.id < JoinScreen::IdBack)
      rows.push_back(button.label);
  return rows;
}

// The middle of a button by its id, among `buttons` (none: the far corner)
template <typename Buttons> std::pair<int, int> middleOf(const Buttons &buttons, int id) {
  for (const auto &button : buttons)
    if (button.id == id)
      return {static_cast<int>(button.area.x + button.area.width / 2),
              static_cast<int>(button.area.y + button.area.height / 2)};
  ADD_FAILURE() << "no button " << id;
  return {0, 0};
}
LobbyScreen::Outcome tap(LobbyScreen &screen, int id) {
  const auto [x, y] = middleOf(screen.buttons(), id);
  return screen.touch(x, y, 0);
}
JoinScreen::Outcome tap(JoinScreen &screen, int id) {
  const auto [x, y] = middleOf(screen.buttons(), id);
  return screen.touch(x, y, 0);
}
// Typed on the join screen's keyboard (with digits), then Done, as a
// person taps it
void type(JoinScreen &screen, const std::string &text, int width, int height) {
  ScratchPadd::OnScreenKeyboard keys({}, 40, ScratchPadd::OnScreenKeyboard::Keys::WithDigits);
  keys.layOut(width, height);
  for (int i = 0; i < 40; ++i) { // (what was there deleted first)
    const auto [x, y] = middleOf(keys.keys(), ScratchPadd::OnScreenKeyboard::KeyDelete);
    screen.touch(x, y, 0);
  }
  for (const char c : text) {
    const auto [x, y] = middleOf(keys.keys(), std::toupper(static_cast<unsigned char>(c)));
    screen.touch(x, y, 0);
  }
  const auto [x, y] = middleOf(keys.keys(), ScratchPadd::OnScreenKeyboard::KeyDone);
  screen.touch(x, y, 0);
}
} // namespace

// The host's: the players stepped 4, then round from the fewest there
// can be (the people in), the board the count's first; the board through
// the count's boards (three players: three-home boards only); the drop-out
// setting through its choices; then Start, or Leave
TEST(LobbyScreenTest, TheHostStepsThroughTheChoices) {
  LobbyScreen screen(256, 192);
  screen.show(kTwoIn, true, "K7QM", "192.168.4.45");
  EXPECT_EQ(tap(screen, LobbyScreen::IdPlayers), LobbyScreen::Outcome::Chose);
  EXPECT_EQ(screen.choices().players, 2);
  EXPECT_EQ(screen.choices().board, boardChoices(2).front().name);
  tap(screen, LobbyScreen::IdPlayers);
  EXPECT_EQ(screen.choices().players, 3);
  std::vector<std::string> seen;
  for (std::size_t i = 0; i < boardChoices(3).size(); ++i) {
    seen.push_back(screen.choices().board);
    tap(screen, LobbyScreen::IdBoard);
  }
  for (const NamedBoard &board : boardChoices(3)) {
    EXPECT_NE(std::ranges::find(seen, board.name), seen.end()) << board.name;
    EXPECT_EQ(board.board.homes.size(), static_cast<std::size_t>(homesFor(3)));
  }
  EXPECT_EQ(screen.choices().board, seen.front()); // (round again)
  std::vector<int> botAfter;
  for (std::size_t i = 0; i <= kBotAfterChoices.size(); ++i) {
    botAfter.push_back(screen.choices().botAfterSeconds);
    tap(screen, LobbyScreen::IdDropOut);
  }
  EXPECT_EQ(botAfter, (std::vector<int>{0, 30, 60, 120, 0}));
  EXPECT_EQ(tap(screen, LobbyScreen::IdStart), LobbyScreen::Outcome::Start);
  EXPECT_EQ(tap(screen, LobbyScreen::IdLeave), LobbyScreen::Outcome::Leave);
  EXPECT_EQ(screen.press(LobbyScreen::Key::Done, 0), LobbyScreen::Outcome::Start);
}

// With three in, the players go no lower than three
TEST(LobbyScreenTest, NeverFewerPlayersThanAreIn) {
  LobbyScreen screen(320, 240);
  TableLobby three = kTwoIn;
  three.people.push_back("Vega");
  screen.show(three, true, "K7QM", "10.0.0.2");
  std::vector<int> players;
  for (int i = 0; i < 3; ++i) {
    tap(screen, LobbyScreen::IdPlayers);
    players.push_back(screen.choices().players);
  }
  EXPECT_EQ(players, (std::vector<int>{3, 4, 3}));
}

// Everyone else's: the choices shown, none to change; Leave, but no Start
TEST(LobbyScreenTest, AJoinerSeesTheChoicesAndWaits) {
  LobbyScreen screen(256, 192);
  TableLobby seen = kTwoIn;
  seen.you = 1;
  screen.show(seen, false, "K7QM", "192.168.4.45");
  std::vector<int> ids;
  for (const auto &button : screen.buttons())
    ids.push_back(button.id);
  EXPECT_EQ(ids, std::vector<int>{LobbyScreen::IdLeave});
  EXPECT_EQ(screen.press(LobbyScreen::Key::Done, 0), LobbyScreen::Outcome::None);
  EXPECT_EQ(screen.press(LobbyScreen::Key::Back, 0), LobbyScreen::Outcome::Leave);
}

// The code (in capitals, however it's typed) and the address, each on the
// keyboard; Join only once both are there, and not again while it looks;
// a refusal said, and Join again
TEST(JoinScreenTest, TheCodeAndTheAddressThenJoin) {
  for (const auto &[width, height] : {std::pair{256, 192}, std::pair{320, 240}}) {
    JoinScreen screen(width, height);
    screen.open("", "");
    EXPECT_FALSE(screen.ready());
    EXPECT_EQ(tap(screen, JoinScreen::IdJoin), JoinScreen::Outcome::None);
    tap(screen, JoinScreen::IdCode);
    ASSERT_TRUE(screen.typing());
    type(screen, "k7qm", width, height);
    EXPECT_FALSE(screen.typing());
    EXPECT_EQ(screen.code(), "K7QM");
    EXPECT_FALSE(screen.ready());
    tap(screen, JoinScreen::IdAddress);
    type(screen, "192.168.4.45", width, height);
    EXPECT_EQ(screen.address(), "192.168.4.45");
    ASSERT_TRUE(screen.ready());
    EXPECT_EQ(tap(screen, JoinScreen::IdJoin), JoinScreen::Outcome::Join);
    screen.setLooking(true);
    EXPECT_EQ(tap(screen, JoinScreen::IdJoin), JoinScreen::Outcome::None);
    screen.setRefused("wrong code");
    EXPECT_FALSE(screen.looking());
    EXPECT_EQ(tap(screen, JoinScreen::IdJoin), JoinScreen::Outcome::Join);
    EXPECT_EQ(tap(screen, JoinScreen::IdBack), JoinScreen::Outcome::Back);
  }
}

// A table heard nearby, picked: its address and port filled in, the code
// still to type (the host's screen shows it); Join then. Typing another
// address leaves the table: the usual port again
TEST(JoinScreenTest, PickingATableNearby) {
  for (const auto &[width, height] : {std::pair{256, 192}, std::pair{320, 240}}) {
    JoinScreen screen(width, height);
    screen.open("", "10.0.0.9");
    EXPECT_TRUE(rowsShown(screen).empty());
    screen.setNearby(kNearby);
    EXPECT_EQ(rowsShown(screen),
              (std::vector<std::string>{"James (2 of 4)", "Vega (1 of 3)", "Lyra (full)"}));
    EXPECT_EQ(tap(screen, JoinScreen::IdTable + 1), JoinScreen::Outcome::Picked);
    EXPECT_EQ(screen.address(), "192.168.4.61");
    EXPECT_EQ(screen.port(), 5107);
    ASSERT_TRUE(screen.picked());
    EXPECT_EQ(screen.picked()->host, "Vega");
    EXPECT_FALSE(screen.ready()); // (the code to type)
    tap(screen, JoinScreen::IdCode);
    type(screen, "k7qm", width, height);
    ASSERT_TRUE(screen.ready());
    EXPECT_EQ(tap(screen, JoinScreen::IdJoin), JoinScreen::Outcome::Join);
    // (heard again, a table more: still picked)
    screen.setNearby({kNearby[3], kNearby[1]});
    ASSERT_TRUE(screen.picked());
    EXPECT_EQ(screen.picked()->id, 22u);
    // An address typed: the table left, the usual port
    tap(screen, JoinScreen::IdAddress);
    type(screen, "10.0.0.9", width, height);
    EXPECT_FALSE(screen.picked());
    EXPECT_EQ(screen.port(), 0);
    EXPECT_EQ(screen.address(), "10.0.0.9");
  }
}

// A table full, or on another version of Cosmic Hex: dimmed, its words
// saying why, and picking it fills in nothing
TEST(JoinScreenTest, ATableThatCantBeJoinedIsDimmed) {
  JoinScreen screen(256, 192);
  screen.open("", "");
  screen.setNearby({kNearby[2], kNearby[3]});
  EXPECT_EQ(rowsShown(screen),
            (std::vector<std::string>{"Lyra (full)", "Orion (another version)"}));
  for (const auto &button : screen.buttons()) {
    if (button.id == JoinScreen::IdTable || button.id == JoinScreen::IdTable + 1) {
      EXPECT_FALSE(button.usable);
    }
  }
  EXPECT_EQ(tap(screen, JoinScreen::IdTable + 1), JoinScreen::Outcome::None);
  EXPECT_EQ(tap(screen, JoinScreen::IdTable), JoinScreen::Outcome::None);
  EXPECT_TRUE(screen.address().empty());
  EXPECT_FALSE(screen.picked());
}

// Many tables: three at a time, More showing the next three, then the
// first again; the D-pad steps from a row down to the fields
TEST(JoinScreenTest, ManyTablesAFewAtATime) {
  std::vector<TableNearby> many;
  for (std::uint32_t i = 1; i <= 7; ++i)
    many.push_back({.address = "10.0.0." + std::to_string(i),
                    .port = 5007,
                    .id = i,
                    .host = "Host " + std::to_string(i),
                    .people = 1,
                    .players = 4});
  JoinScreen screen(320, 240);
  screen.open("", "");
  screen.setNearby(many);
  EXPECT_EQ(rowsShown(screen).front(), "Host 1 (1 of 4)");
  tap(screen, JoinScreen::IdMore);
  EXPECT_EQ(rowsShown(screen),
            (std::vector<std::string>{"Host 4 (1 of 4)", "Host 5 (1 of 4)", "Host 6 (1 of 4)"}));
  EXPECT_EQ(tap(screen, JoinScreen::IdTable + 2), JoinScreen::Outcome::Picked);
  EXPECT_EQ(screen.address(), "10.0.0.6");
  tap(screen, JoinScreen::IdMore);
  EXPECT_EQ(rowsShown(screen), (std::vector<std::string>{"Host 7 (1 of 4)"}));
  tap(screen, JoinScreen::IdMore);
  EXPECT_EQ(rowsShown(screen).front(), "Host 1 (1 of 4)");
  // (fewer heard now: the page that's left)
  tap(screen, JoinScreen::IdMore);
  tap(screen, JoinScreen::IdMore);
  screen.setNearby({many[0], many[1]});
  EXPECT_EQ(rowsShown(screen).size(), 2u);
  // By the pad: a row picked with Confirm, then down to the code
  screen.open("", "");
  screen.setNearby(many);
  screen.press(JoinScreen::Key::Up, 0);
  screen.press(JoinScreen::Key::Up, 0);
  EXPECT_EQ(screen.press(JoinScreen::Key::Confirm, 0), JoinScreen::Outcome::Picked);
  EXPECT_FALSE(screen.address().empty());
}

// Why the host refused it, all of it on the screen between the fields and the
// foot's buttons, however many names it says and however long they are; and
// where it's looking, the longest address too
TEST(JoinScreenTest, WhyItWasRefusedFits) {
  const std::string looking = "2001:0db8:85a3:0000:0000:8a2e:0370:7334";
  const char *const threeAway = "the game has started. If you're Maximilian, Wilhelmina or "
                                "Wilhelmina 2, join with that name";
  for (const auto &[width, height] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const TestPictures::AsConsole asConsole(width);
    const TextMeasure measure;
    JoinScreen screen(width, height);
    for (const std::string why :
         {"", "wrong code", "you joined from another device",
          "the game has started. If you're Bo, join with that name", threeAway}) {
      screen.open("K7QM", why.empty() ? looking : "192.168.4.45");
      screen.setLooking(why.empty());
      if (!why.empty())
        screen.setRefused(why);
      float fieldsBottom = 0, footTop = static_cast<float>(height);
      for (const auto &button : screen.buttons()) {
        if (button.id == JoinScreen::IdAddress)
          fieldsBottom = button.area.y + button.area.height;
        if (button.id == JoinScreen::IdBack)
          footTop = button.area.y;
      }
      const float tall = measure.lineHeight(1);
      float above = fieldsBottom;
      std::string all;
      for (const JoinScreen::StatusLine &line : screen.statusLines()) {
        EXPECT_LE(measure.width(line.words, 1), static_cast<float>(width) - 8) << line.words;
        EXPECT_GE(line.middle - tall / 2, above) << line.words;
        above = line.middle + tall / 2;
        all += (all.empty() ? "" : " ") + line.words;
      }
      EXPECT_LE(above, footTop) << why;
      EXPECT_EQ(all, why.empty() ? "Looking for the table at " + looking + "..."
                                 : "The host said: " + why);
      ScratchPadd::Canvas canvas(width, height);
      screen.draw(canvas, 0);
      TestPictures::writeOut(canvas, "join_status_" + std::to_string(width) + "_" +
                                         std::to_string(why.size()) + ".ppm");
    }
  }
}

// Why no one can join yet, whichever it is, in one line over the code on both
// consoles' screens (the longest port too), written out to look at
TEST(LobbyScreenTest, WhyNoOneCanJoinFits) {
  const std::vector<std::pair<std::string, std::string>> reasons{
      {"port_in_use", TableNews::portInUse(65535)},
      {"no_network", TableNews::kNoNetwork},
      {"something_else", TableNews::kSomethingElse}};
  for (const auto &[width, height] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const TestPictures::AsConsole asConsole(width);
    const TextMeasure measure;
    for (const auto &[name, words] : reasons) {
      LobbyScreen lobby(width, height);
      lobby.show(kTwoIn, true, "K7QM", "192.168.4.45", words);
      EXPECT_EQ(lobby.lineOverCode(), "No one can join yet: " + words);
      EXPECT_LE(measure.width(lobby.lineOverCode(), 1), static_cast<float>(width) - 8) << words;
      ScratchPadd::Canvas canvas(width, height);
      lobby.draw(canvas, 0);
      TestPictures::writeOut(canvas, "lobby_host_" + name + "_" + std::to_string(width) + ".ppm");
    }
  }
}

// The lobby (the host's and a joiner's) and joining, on both consoles'
// screens in their fonts, written out to look at
TEST(LobbyScreenTest, Pictures) {
  for (const auto &[width, height] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const TestPictures::AsConsole asConsole(width);
    const std::string size = std::to_string(width);
    ScratchPadd::Canvas canvas(width, height);
    LobbyScreen lobby(width, height);
    lobby.show(kTwoIn, true, "K7QM", "192.168.4.45");
    lobby.draw(canvas, 0);
    TestPictures::writeOut(canvas, "lobby_host_" + size + ".ppm");
    TableLobby seen = kTwoIn;
    seen.you = 1;
    seen.botAfterSeconds = 60;
    lobby.show(seen, false, "K7QM", "192.168.4.45");
    lobby.draw(canvas, 0);
    TestPictures::writeOut(canvas, "lobby_joiner_" + size + ".ppm");
    JoinScreen join(width, height);
    join.open("", "");
    join.draw(canvas, 0);
    TestPictures::writeOut(canvas, "join_listening_" + size + ".ppm");
    join.setNearby(kNearby);
    tap(join, JoinScreen::IdTable);
    join.draw(canvas, 0);
    TestPictures::writeOut(canvas, "join_nearby_" + size + ".ppm");
    join.open("K7QM", "192.168.4.45");
    join.setLooking(true);
    join.draw(canvas, 0);
    TestPictures::writeOut(canvas, "join_" + size + ".ppm");
  }
}
