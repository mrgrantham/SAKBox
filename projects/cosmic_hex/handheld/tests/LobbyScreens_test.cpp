// A game between devices on the touch panel: the lobby (LobbyScreen), the
// host's choices stepped through (the players never fewer than are in,
// the board one for the count, what happens when one drops), Leave and
// Start, and a joiner's view with nothing to change; joining (JoinScreen),
// the code and the host's address typed on the keyboard with digits, Join
// once both are there, and where it's got (looking, refused). Their
// pictures, on a DS's screen and a 3DS's, written out to look at
#include <CosmicHex/Handheld/JoinScreen.hpp>
#include <CosmicHex/Handheld/LobbyScreen.hpp>

#include "TestPictures.hpp"

#include <gtest/gtest.h>

#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;

namespace {
const TableLobby kTwoIn{
    .players = 4, .board = "R3", .botAfterSeconds = 0, .people = {"James", "Lee"}, .you = 0};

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
    join.open("K7QM", "192.168.4.45");
    join.setLooking(true);
    join.draw(canvas, 0);
    TestPictures::writeOut(canvas, "join_" + size + ".ppm");
  }
}
