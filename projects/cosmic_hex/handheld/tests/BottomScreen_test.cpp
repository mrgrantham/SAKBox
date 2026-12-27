// The bottom screen in a game (BottomScreen), played by touch against real
// games: the home's pay chosen on the resource picker; Build, a row, Build,
// and where it goes chosen on the board; the board's own taps left to the
// app; nothing but the board when it isn't your move
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/MoveSpots.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>

#include "TestPictures.hpp"
#include "TestTables.hpp"

#include <GameBots/Bots.hpp>
#include <SeededRandom/Generator.hpp>

#include <gtest/gtest.h>

#include <ScratchPadd/Scene/Font.hpp>

#include <algorithm>
#include <string>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using Kind = Action::Kind;
using Mode = BottomScreen::Mode;

namespace {
constexpr int kWidth = 256, kHeight = 192;
// Confirm's place while placing: bottom right (BoardButtons' layout)
BoardButtons::Place confirmButton() {
  for (const auto &place : BoardButtons::layout(
           kWidth, kHeight, BoardButtons::Situation{.yourMove = true, .placing = true}))
    if (place.button == BoardButtons::Button::Confirm)
      return place;
  ADD_FAILURE() << "no Confirm while placing";
  return BoardButtons::Place{};
}
} // namespace

TEST(BottomScreenTest, TheHomesPayIsPickedByTouch) {
  const State state = TestTables::playedUntil([](const State &s) {
    return s.phase == Phase::HomeIncome && Game::currentPlayer(s) != GameBots::kDealer;
  });
  ASSERT_EQ(state.phase, Phase::HomeIncome);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  EXPECT_EQ(screen.mode(), Mode::Resources);
  // Fuel is the third card (6 + 49 * 2, 40 down); then Take, bottom right
  EXPECT_FALSE(screen.tap(6 + 49 * 2 + 20, 60, std::nullopt).play.has_value());
  const auto taken = screen.tap(220, 178, std::nullopt);
  ASSERT_TRUE(taken.play.has_value());
  if (taken.play) {
    EXPECT_EQ(taken.play->kind, Kind::ChooseHome);
    EXPECT_EQ(taken.play->a, static_cast<int>(Resource::Fuel));
  }
  EXPECT_EQ(screen.mode(), Mode::Board);
}

// A home paying 2: two choices in a row, the second opened afresh (the
// first's pick not carried over), each saying how many are left
TEST(BottomScreenTest, TheNextOfTwoHomeChoicesOpensAfresh) {
  State state = TestTables::playedUntil([](const State &s) {
    return s.phase == Phase::HomeIncome && Game::currentPlayer(s) != GameBots::kDealer;
  });
  ASSERT_EQ(state.phase, Phase::HomeIncome);
  state.homeIncomeLeft = 2;
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  ASSERT_TRUE(screen.resourceChoice().has_value());
  EXPECT_EQ(screen.resourceChoice()->left, 2);
  screen.tap(6 + 49 * 2 + 20, 60, std::nullopt); // (Fuel, picked)
  // The second: the picker afresh, its focus back on the first card
  state.homeIncomeLeft = 1;
  screen.update(state, Game::legalActions(state), true);
  EXPECT_EQ(screen.mode(), Mode::Resources);
  ASSERT_TRUE(screen.resourceChoice().has_value());
  EXPECT_EQ(screen.resourceChoice()->left, 1);
  EXPECT_NE(screen.resourceInFocus(), std::optional<Resource>(Resource::Fuel));
}

// Salvage: the picker opens with nothing picked (Take dimmed), two of the
// same kind picked on one screen, and Take sends a TakeSalvage for each, in
// the order picked: the first now, the second queued for once the rules
// allow it (the picker doesn't open again for it)
TEST(BottomScreenTest, SalvagesTwoArePickedOnOneScreenAndSentInOrder) {
  // Fuel is the third card, Crystals the fifth (6 + 49 * r across, 40 down)
  const auto cardAt = [](Resource r) { return 6 + 49 * static_cast<int>(r) + 20; };
  for (const auto &[first, second] :
       {std::pair{Resource::Fuel, Resource::Fuel}, std::pair{Resource::Crystals, Resource::Fuel}}) {
    State state = newGame(4, agreedRules(boardR3(), 4));
    state.phase = Phase::Salvage;
    state.salvageLeft = 2;
    BottomScreen screen(kWidth, kHeight);
    screen.update(state, Game::legalActions(state), true);
    ASSERT_EQ(screen.mode(), Mode::Resources);
    EXPECT_TRUE(screen.resourcesPicked().empty()); // (nothing picked to start)
    EXPECT_FALSE(screen.tap(220, 178, std::nullopt).play.has_value());
    screen.tap(cardAt(first), 60, std::nullopt);
    EXPECT_FALSE(screen.tap(220, 178, std::nullopt).play.has_value()); // (one isn't enough)
    screen.tap(cardAt(second), 60, std::nullopt);
    EXPECT_EQ(screen.resourcesPicked(), (std::vector<Resource>{first, second}));
    const auto taken = screen.tap(220, 178, std::nullopt);
    ASSERT_TRUE(taken.play.has_value());
    EXPECT_EQ(*taken.play, (Action{Kind::TakeSalvage, static_cast<int>(first)}));
    EXPECT_EQ(screen.mode(), Mode::Board);
    // The game after the first: still salvage, one left; the second goes
    // next, by itself
    ASSERT_TRUE(Game::apply(state, *taken.play));
    ASSERT_EQ(state.phase, Phase::Salvage);
    screen.update(state, Game::legalActions(state), true);
    EXPECT_EQ(screen.mode(), Mode::Board);
    const auto next = screen.nextQueued();
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(*next, (Action{Kind::TakeSalvage, static_cast<int>(second)}));
    EXPECT_FALSE(screen.nextQueued().has_value()); // (taken once)
    ASSERT_TRUE(Game::apply(state, *next));
    EXPECT_EQ(state.phase, Phase::Main);
  }
}

// ...and by the buttons: A picks the card in focus (twice: two of it), then
// A takes them
TEST(BottomScreenTest, SalvageByTheButtons) {
  State state = newGame(4, agreedRules(boardR3(), 4));
  state.phase = Phase::Salvage;
  state.salvageLeft = 2;
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  ASSERT_EQ(screen.mode(), Mode::Resources);
  screen.press(BottomScreen::Key::Right); // (from Minerals to Food)
  EXPECT_TRUE(screen.resourcesPicked().empty());
  screen.press(BottomScreen::Key::Confirm);
  screen.press(BottomScreen::Key::Confirm);
  EXPECT_EQ(screen.resourcesPicked(), (std::vector<Resource>{Resource::Food, Resource::Food}));
  const auto taken = screen.press(BottomScreen::Key::Confirm);
  ASSERT_TRUE(taken.play.has_value());
  EXPECT_EQ(*taken.play, (Action{Kind::TakeSalvage, static_cast<int>(Resource::Food)}));
}

// While the top screen still shows the find, the picker waits; let go, it
// opens, its cards coming up into place on the shows' clock, the screen
// drawn again meanwhile
TEST(BottomScreenTest, ThePickerWaitsForTheFindThenComesUp) {
  State state = newGame(4, agreedRules(boardR3(), 4));
  state.phase = Phase::Salvage;
  state.salvageLeft = 2;
  BottomScreen screen(kWidth, kHeight);
  screen.setTime(0, 10);
  EXPECT_TRUE(screen.setChoiceWaits(true));
  screen.update(state, Game::legalActions(state), true);
  EXPECT_EQ(screen.mode(), Mode::Board);
  EXPECT_TRUE(screen.setChoiceWaits(false));
  EXPECT_FALSE(screen.setChoiceWaits(false)); // (no change)
  EXPECT_EQ(screen.mode(), Mode::Resources);
  EXPECT_TRUE(screen.pressing()); // (its cards on their way up)
  screen.setTime(0, 10 + 1);
  EXPECT_FALSE(screen.pressing());
}

// Every build that goes on the board is placed there, never played the
// moment Build is pressed (the user's: a single place was chosen for you,
// with no say and no sign of where): its places marked (a station's, the
// corners of the ships that could settle), a single place chosen already
// with the pointer on it, and Confirm or A building it. A card, with
// nowhere on the board, is bought at once
TEST(BottomScreenTest, BuildThenChooseWhereOnTheBoard) {
  State state = TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  ASSERT_EQ(state.phase, Phase::Main);
  state.player[static_cast<std::size_t>(state.turn)].resources = {3, 3, 3, 3, 3};
  const auto rows = buildRows(state);
  int placedOnTheBoard = 0;
  for (std::size_t row = 0; row < rows.size(); ++row) {
    if (!rows[row].canBuild)
      continue;
    BottomScreen screen(kWidth, kHeight);
    screen.update(state, Game::legalActions(state), true);
    // Build, top right; the row; then Build
    EXPECT_TRUE(screen.tap(240, 10, std::nullopt).used);
    ASSERT_EQ(screen.mode(), Mode::Build);
    screen.tap(128, static_cast<int>(6 + 39 * row + 10), std::nullopt);
    const auto pressed = screen.tap(220, 178, std::nullopt);
    if (rows[row].what == Buildable::Card) {
      ASSERT_TRUE(pressed.play.has_value());
      EXPECT_EQ(*pressed.play, rows[row].actions.front());
      continue;
    }
    ++placedOnTheBoard;
    EXPECT_FALSE(pressed.play.has_value()) << nameOf(rows[row].what) << ": played at once";
    ASSERT_EQ(screen.mode(), Mode::Placing) << nameOf(rows[row].what);
    // (each place marked: where each of its moves would build)
    const auto corners = screen.placingCorners();
    ASSERT_EQ(corners.size(), rows[row].actions.size());
    for (std::size_t i = 0; i < corners.size(); ++i)
      EXPECT_EQ(corners[i], spotOf(state, rows[row].actions[i]).corners.back());
    if (rows[row].actions.size() == 1) {
      // One place: chosen already, A builds it there
      EXPECT_EQ(screen.chosenPlacement(), std::optional(rows[row].actions.front()));
    } else {
      // More than one: nothing chosen till one's touched
      EXPECT_FALSE(screen.chosenPlacement().has_value());
      const BoardPicture::Spot there{corners.front().hex, corners.front()};
      EXPECT_FALSE(screen.tap(128, 96, there).play.has_value());
      EXPECT_EQ(screen.chosenPlacement(), std::optional(rows[row].actions.front()));
    }
    const auto placed = screen.press(BottomScreen::Key::Confirm);
    ASSERT_TRUE(placed.play.has_value());
    EXPECT_EQ(*placed.play, rows[row].actions.front());
    EXPECT_EQ(screen.mode(), Mode::Board);
  }
  EXPECT_GT(placedOnTheBoard, 0) << "no build on the board to try";
}

TEST(BottomScreenTest, TheBoardsOwnTapsAndOthersTurns) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  // A tap on the board away from the buttons: the app's
  EXPECT_FALSE(screen.tap(128, 96, std::nullopt).used);
  // Someone else's move: only the board, Build not usable
  screen.update(state, Game::legalActions(state), false);
  EXPECT_EQ(screen.mode(), Mode::Board);
  screen.tap(240, 10, std::nullopt);
  EXPECT_EQ(screen.mode(), Mode::Board);
  // Drawn: the board's pixels with the buttons over them
  std::vector<Canvas::Colour> board(static_cast<std::size_t>(kWidth * kHeight), {24, 32, 48, 255});
  Canvas canvas = Canvas::over(board, kWidth, kHeight);
  screen.drawOverBoard(canvas);
  EXPECT_EQ(canvas.at(128, 96).b, 48);
  EXPECT_NE(canvas.at(4, 4).b, 48); // (Show resources' button)
}

// While it isn't your turn the band at the foot says whose it is, in their
// colour (the user's review: the touch screen looked the same whoever's
// turn it was); on yours, nothing there
TEST(BottomScreenTest, TheFootSaysWhoseTurnItIs) {
  const TestPictures::AsConsole asDs(kWidth);
  State state = TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  BottomScreen screen(kWidth, kHeight);
  const PlayerNames names = PlayerNames::forGame(state.players, 0, "", 3);
  screen.setNames(names);
  const int other = state.turn == 0 ? 1 : state.turn;
  state.turn = other;
  screen.update(state, Game::legalActions(state), false);
  EXPECT_EQ(screen.turnShown(), other);
  std::vector<Canvas::Colour> board(static_cast<std::size_t>(kWidth * kHeight), {24, 32, 48, 255});
  Canvas canvas = Canvas::over(board, kWidth, kHeight);
  screen.drawOverBoard(canvas);
  // (a picture for a person to look at, in the test's outputs)
  TestPictures::writeOut(canvas, "whose_turn_256.ppm");
  // (its band, and their name in their colour on it, mid-screen at the foot)
  EXPECT_EQ(canvas.at(40, kHeight - 2), Palette::kBand);
  bool theirColour = false;
  for (int x = 40; x < kWidth - 40; ++x)
    for (int y = kHeight - 14; y < kHeight - 2; ++y)
      theirColour = theirColour || canvas.at(x, y) == Palette::player(other);
  EXPECT_TRUE(theirColour);
  // (redrawn where it is)
  const auto areas = screen.overBoardAreas();
  EXPECT_TRUE(std::ranges::any_of(areas, [](const BoardPicture::Area &a) {
    return a.y + a.height >= kHeight && a.width > kWidth / 2;
  }));
  // Your turn: nothing there
  state.turn = 0;
  screen.update(state, Game::legalActions(state), true);
  EXPECT_FALSE(screen.turnShown().has_value());
}

// A game between devices waiting for someone away says for whom in the band at
// the foot, in their colour, in place of whose turn it is or what to do next,
// and over the board's marks while you place something; several each in their
// own, or how many when their names don't fit. A tapped button still says why.
// On a DS's width and a 3DS's
TEST(BottomScreenTest, WhomTheGameWaitsForIsAtTheFoot) {
  for (const int width : {256, 320}) {
    const TestPictures::AsConsole asConsole(width);
    const int height = width * 3 / 4;
    const State state =
        TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
    const int you = state.turn, ada = (you + 1) % 4, lee = (you + 2) % 4, long1 = (you + 3) % 4;
    std::array<std::string, kMaxPlayers> names;
    names[static_cast<std::size_t>(you)] = "James";
    names[static_cast<std::size_t>(ada)] = "Ada";
    names[static_cast<std::size_t>(lee)] = "Christophe";
    names[static_cast<std::size_t>(long1)] = "Maximilian";
    BottomScreen screen(width, height);
    screen.setNames(PlayerNames::ofTable(4, names, {true, true, true, true}, you));
    const auto bit = [](int player) { return 1u << player; };
    const float k = static_cast<float>(width) / 256;
    const Canvas::Colour ground{24, 32, 48, 255};
    std::vector<Canvas::Colour> board(static_cast<std::size_t>(width * height), ground);
    const auto within = [&](const std::string &picture) {
      std::ranges::fill(board, ground);
      Canvas canvas = Canvas::over(board, width, height);
      screen.drawOverBoard(canvas);
      if (!picture.empty())
        TestPictures::writeOut(canvas, picture + "_" + std::to_string(width) + ".ppm");
      std::vector<Canvas::Colour> found; // (the band's colours)
      for (int y = height - static_cast<int>(16 * k); y < height; ++y)
        for (int x = static_cast<int>(28 * k); x < width - static_cast<int>(28 * k); ++x)
          if (std::ranges::find(found, canvas.at(x, y)) == found.end())
            found.push_back(canvas.at(x, y));
      return found;
    };
    const auto has = [](const std::vector<Canvas::Colour> &colours, const Canvas::Colour &colour) {
      return std::ranges::find(colours, colour) != colours.end();
    };
    screen.update(state, Game::legalActions(state), true);
    EXPECT_FALSE(screen.waitingShown());
    screen.setIdleHint(true);
    // One, on your turn
    screen.setWaitingFor(static_cast<std::uint8_t>(bit(ada)));
    ASSERT_TRUE(screen.waitingShown());
    EXPECT_FALSE(screen.idleHintShown());
    EXPECT_TRUE(has(within("waiting_for_one"), Palette::player(ada)));
    EXPECT_TRUE(std::ranges::any_of(screen.overBoardAreas(), [&](const BoardPicture::Area &a) {
      return a.y + a.height >= height && a.width > width / 2;
    }));
    // Two, each in their colour; three, too long for the band
    screen.setWaitingFor(static_cast<std::uint8_t>(bit(ada) | bit(lee)));
    const auto two = within("waiting_for_two");
    EXPECT_TRUE(has(two, Palette::player(ada)));
    EXPECT_TRUE(has(two, Palette::player(lee)));
    screen.setWaitingFor(static_cast<std::uint8_t>(bit(ada) | bit(lee) | bit(long1)));
    const auto three = within("waiting_for_three");
    EXPECT_TRUE(has(three, Palette::player(long1))); // (the line over them: whose)
    EXPECT_TRUE(has(three, Palette::kSoftWords));
    // On another's turn, in place of whose
    State theirs = state;
    theirs.turn = lee;
    screen.update(theirs, {}, false);
    screen.setWaitingFor(static_cast<std::uint8_t>(bit(ada)));
    EXPECT_FALSE(screen.turnShown().has_value());
    EXPECT_FALSE(has(within(""), Palette::player(lee)));
    // Placing: in place of its hint, what's marked still to choose
    const State placing =
        TestTables::playedUntil([](const State &s) { return s.phase == Phase::PlaceShip; });
    screen.update(placing, Game::legalActions(placing), true);
    ASSERT_EQ(screen.mode(), BottomScreen::Mode::Placing);
    ASSERT_TRUE(screen.waitingShown());
    const auto marked = within("waiting_placing");
    EXPECT_TRUE(has(marked, Palette::player(ada)));
    EXPECT_FALSE(has(marked, Palette::kHighlight));
    // A button that can't do that now says why there, as ever
    screen.update(theirs, {}, false);
    EXPECT_TRUE(screen.tap(static_cast<int>(240 * k), static_cast<int>(10 * k), std::nullopt)
                    .refused); // (Build)
    EXPECT_FALSE(screen.waitingShown());
    screen.clearFeedback();
    EXPECT_TRUE(screen.waitingShown());
    screen.setWaitingFor(0);
    EXPECT_FALSE(screen.waitingShown());
  }
}

// Your turn left idle after the roll (GameShows says when): a gentle hint
// in the band at the foot of what to do next, in soft words, fitting the
// band on a DS; not on another's turn, nor over a tip or a choosing screen
TEST(BottomScreenTest, AnIdleTurnsHintIsAtTheFoot) {
  const TestPictures::AsConsole asDs(kWidth);
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  BottomScreen screen(kWidth, kHeight);
  screen.setNames(PlayerNames::forGame(state.players, state.turn, "", 3));
  screen.update(state, Game::legalActions(state), true);
  EXPECT_FALSE(screen.idleHintShown());
  EXPECT_TRUE(screen.setIdleHint(true)); // (changed: drawn again)
  ASSERT_TRUE(screen.idleHintShown());
  std::vector<Canvas::Colour> board(static_cast<std::size_t>(kWidth * kHeight), {24, 32, 48, 255});
  Canvas canvas = Canvas::over(board, kWidth, kHeight);
  screen.drawOverBoard(canvas);
  TestPictures::writeOut(canvas, "idle_hint_256.ppm");
  bool soft = false;
  for (int x = 40; x < kWidth - 40; ++x)
    for (int y = kHeight - 14; y < kHeight - 2; ++y)
      soft = soft || canvas.at(x, y) == Palette::kSoftWords;
  EXPECT_TRUE(soft);
  EXPECT_LE(ScratchPadd::Scene::Font::silkscreen().width(screen.idleHintWords()),
            static_cast<float>(kWidth - 56 - 4))
      << screen.idleHintWords();
  EXPECT_TRUE(std::ranges::any_of(screen.overBoardAreas(), [](const BoardPicture::Area &a) {
    return a.y + a.height >= kHeight && a.width > kWidth / 2;
  }));
  // (a tip over it: not shown; another's turn: not shown)
  screen.setTip(Tip::Build);
  EXPECT_FALSE(screen.idleHintShown());
  screen.setTip(std::nullopt);
  screen.update(state, Game::legalActions(state), false);
  EXPECT_FALSE(screen.idleHintShown());
}

// Every button tap shows: a glow, and a message when it can't do anything
// yet (the user couldn't tell taps had landed), and says it was refused (its
// sound: "no"); one that does something isn't
TEST(BottomScreenTest, ButtonsAlwaysAnswer) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), false);
  const BottomScreen::Outcome build = screen.tap(240, 10, std::nullopt); // Build, not your move
  EXPECT_TRUE(build.used);
  EXPECT_TRUE(build.refused); // (its "no": GameSounds)
  EXPECT_EQ(screen.message(), "Build: on your turn");
  EXPECT_TRUE(screen.showingFeedback());
  screen.clearFeedback();
  EXPECT_FALSE(screen.showingFeedback());
  EXPECT_TRUE(screen.tap(241, 36, std::nullopt).refused); // Trade (its screen still to come)
  EXPECT_FALSE(screen.message().empty());
  // Drawn: the message's band at the bottom
  std::vector<Canvas::Colour> board(static_cast<std::size_t>(kWidth * kHeight), {24, 32, 48, 255});
  Canvas canvas = Canvas::over(board, kWidth, kHeight);
  screen.drawOverBoard(canvas);
  EXPECT_NE(canvas.at(128, kHeight - 11).b, 48);
}

// Touching one of your ships marks where it can go; touching one chooses
// it (again: put down), and Confirm, the green check bottom right, moves it
TEST(BottomScreenTest, TouchAShipThenWhereItGoes) {
  State state = TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  const auto legal = Game::legalActions(state);
  const auto move = std::find_if(legal.begin(), legal.end(),
                                 [](const Action &a) { return a.kind == Kind::Move; });
  ASSERT_NE(move, legal.end());
  const Corner from = state.ships[static_cast<std::size_t>(move->a)].corner;
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  EXPECT_TRUE(screen.tap(128, 96, BoardPicture::Spot{from.hex, from}).used);
  ASSERT_EQ(screen.mode(), Mode::Placing);
  const Corner to = boardCorners()[static_cast<std::size_t>(move->b)];
  const auto marked = screen.placingCorners();
  EXPECT_NE(std::find(marked.begin(), marked.end(), to), marked.end());
  EXPECT_FALSE(screen.tap(128, 96, BoardPicture::Spot{to.hex, to}).play.has_value());
  EXPECT_EQ(screen.chosenPlacement(), *move);
  EXPECT_FALSE(screen.tap(128, 96, BoardPicture::Spot{to.hex, to}).play.has_value());
  EXPECT_FALSE(screen.chosenPlacement().has_value()); // (touched again: put down)
  screen.tap(128, 96, BoardPicture::Spot{to.hex, to});
  const auto confirm = confirmButton();
  const auto moved = screen.tap(static_cast<int>(confirm.x + confirm.size / 2),
                                static_cast<int>(confirm.y + confirm.size / 2), std::nullopt);
  ASSERT_TRUE(moved.play.has_value());
  if (moved.play) {
    EXPECT_EQ(moved.play->kind, Kind::Move);
    EXPECT_EQ(moved.play->b, move->b);
  }
  EXPECT_EQ(screen.mode(), Mode::Board);
}

// The board's pointer (the white chevron) goes where you choose; touching
// the corner chosen again puts it down and the pointer with it, not back to
// the ship or what was chosen before (the user's); B does the same, and the
// next touch brings it back. A place the app took, touched again, too
TEST(BottomScreenTest, TheChosenCornerTouchedAgainPutsThePointerAway) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  const auto legal = Game::legalActions(state);
  const auto move = std::find_if(legal.begin(), legal.end(),
                                 [](const Action &a) { return a.kind == Kind::Move; });
  ASSERT_NE(move, legal.end());
  const Corner from = state.ships[static_cast<std::size_t>(move->a)].corner;
  const Corner to = boardCorners()[static_cast<std::size_t>(move->b)];
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  EXPECT_FALSE(screen.pointerPlace(std::nullopt).has_value()); // (nothing to choose yet)
  screen.tap(128, 96, BoardPicture::Spot{from.hex, from});
  ASSERT_EQ(screen.mode(), Mode::Placing);
  EXPECT_EQ(screen.pointerPlace(std::nullopt), from); // (the ship picked up)
  screen.tap(128, 96, BoardPicture::Spot{to.hex, to});
  EXPECT_EQ(screen.pointerPlace(std::nullopt), to); // (where it's to go)
  // Touched again: put down, and no pointer (it went back to the ship)
  screen.tap(128, 96, BoardPicture::Spot{to.hex, to});
  EXPECT_FALSE(screen.chosenPlacement().has_value());
  EXPECT_EQ(screen.mode(), Mode::Placing); // (its moves still marked)
  EXPECT_FALSE(screen.pointerPlace(std::nullopt).has_value());
  EXPECT_FALSE(screen.pointerPlace(from).has_value());
  // Touched once more: chosen, the pointer there
  screen.tap(128, 96, BoardPicture::Spot{to.hex, to});
  EXPECT_EQ(screen.pointerPlace(std::nullopt), to);
  // B: put down, the pointer too; a touch after brings it back
  EXPECT_TRUE(screen.press(BottomScreen::Key::Back).used);
  EXPECT_FALSE(screen.chosenPlacement().has_value());
  EXPECT_FALSE(screen.pointerPlace(std::nullopt).has_value());
  screen.tap(128, 96, BoardPicture::Spot{to.hex, to});
  EXPECT_EQ(screen.pointerPlace(std::nullopt), to);
  // A place the app took (not this screen's), touched again: put away
  // until the next touch
  BottomScreen board(kWidth, kHeight);
  board.update(state, legal, true);
  const Corner elsewhere = boardCorners().front();
  EXPECT_EQ(board.pointerPlace(elsewhere), elsewhere);
  board.putPointerAway();
  EXPECT_FALSE(board.pointerPlace(elsewhere).has_value());
  board.tap(128, 96, BoardPicture::Spot{elsewhere.hex, elsewhere});
  EXPECT_EQ(board.pointerPlace(elsewhere), elsewhere);
}

// The start's placing: the pointer on the marked place nearest the board's
// middle until one's touched; that one touched again, it's put away (not
// back to the nearest)
TEST(BottomScreenTest, TheStartsChosenPlaceTouchedAgainPutsThePointerAway) {
  State state = newGame(4, agreedRules(boardR3(), 4));
  SeededRandom::Generator dealer(3);
  while (state.phase == Phase::StartCardsDraw)
    Game::apply(state, Game::dealerAction(state, dealer));
  ASSERT_EQ(state.phase, Phase::PlaceColony);
  const std::vector<Action> legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  const std::optional<Corner> nearest = screen.pointerPlace(std::nullopt);
  ASSERT_TRUE(nearest.has_value());
  const auto marked = screen.placingCorners();
  const auto other =
      std::find_if(marked.begin(), marked.end(), [&](const Corner &c) { return c != *nearest; });
  ASSERT_NE(other, marked.end());
  screen.tap(128, 96, BoardPicture::Spot{other->hex, *other});
  EXPECT_EQ(screen.pointerPlace(std::nullopt), *other);
  screen.tap(128, 96, BoardPicture::Spot{other->hex, *other});
  EXPECT_FALSE(screen.chosenPlacement().has_value());
  EXPECT_FALSE(screen.pointerPlace(std::nullopt).has_value());
}

// While a ship's moves are marked, a touch elsewhere puts it down and is
// the app's (the board's pointer goes there)
TEST(BottomScreenTest, ATouchElsewherePutsTheShipDown) {
  State state = TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  const auto legal = Game::legalActions(state);
  const auto move = std::find_if(legal.begin(), legal.end(),
                                 [](const Action &a) { return a.kind == Kind::Move; });
  ASSERT_NE(move, legal.end());
  const Corner from = state.ships[static_cast<std::size_t>(move->a)].corner;
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  screen.tap(128, 96, BoardPicture::Spot{from.hex, from});
  ASSERT_EQ(screen.mode(), Mode::Placing);
  const auto marked = screen.placingCorners();
  // (a corner that isn't marked, and has no ship of theirs)
  for (const Corner &corner : boardCorners()) {
    if (std::find(marked.begin(), marked.end(), corner) != marked.end() || corner == from)
      continue;
    if (std::any_of(state.ships.begin(), state.ships.end(),
                    [&](const Ship &s) { return s.corner == corner; }))
      continue;
    EXPECT_FALSE(screen.tap(128, 96, BoardPicture::Spot{corner.hex, corner}).used);
    EXPECT_EQ(screen.mode(), Mode::Board);
    return;
  }
  ADD_FAILURE() << "no unmarked corner";
}

// After the roll, with the turn's offers to players open (the trading
// phase): touching your ship still marks where it can go, and choosing one
// ends the offers first, then moves (the user's: it did nothing). A ship
// that can't move says why
TEST(BottomScreenTest, AShipMovesFromTheTradingPhase) {
  State state = TestTables::playedUntil([](const State &s) {
    // (the last seat's offer: the next round the table, you, answers first)
    if (s.phase != Phase::Trading || s.turn != s.players - 1)
      return false;
    State after = s;
    Game::apply(after, Action{Kind::EndTrading});
    const auto legal = Game::legalActions(after);
    return std::any_of(legal.begin(), legal.end(),
                       [](const Action &a) { return a.kind == Kind::Move; });
  });
  ASSERT_EQ(state.phase, Phase::Trading);
  State after = state;
  Game::apply(after, Action{Kind::EndTrading});
  const auto afterLegal = Game::legalActions(after);
  const Action move = *std::find_if(afterLegal.begin(), afterLegal.end(),
                                    [](const Action &a) { return a.kind == Kind::Move; });
  const Corner from = state.ships[static_cast<std::size_t>(move.a)].corner;
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  EXPECT_TRUE(screen.tap(128, 96, BoardPicture::Spot{from.hex, from}).used);
  ASSERT_EQ(screen.mode(), Mode::Placing);
  EXPECT_EQ(screen.selectedShip(), move.a); // (shown selected)
  // The moves that take a fuel, among those marked (none without fuel to spend)
  const auto fuelled = screen.placingCornersWithFuel();
  const auto marked = screen.placingCorners();
  for (const Corner &c : fuelled) {
    EXPECT_NE(std::find(marked.begin(), marked.end(), c), marked.end());
  }
  const Corner to = boardCorners()[static_cast<std::size_t>(move.b)];
  screen.tap(128, 96, BoardPicture::Spot{to.hex, to});
  const auto first = screen.press(BottomScreen::Key::Confirm);
  ASSERT_TRUE(first.play.has_value());
  if (first.play) {
    EXPECT_EQ(first.play->kind, Kind::EndTrading);
  }
  screen.update(after, afterLegal, true); // (the offers ended: the move next)
  const auto then = screen.nextQueued();
  ASSERT_TRUE(then.has_value());
  if (then) {
    EXPECT_EQ(then->kind, Kind::Move);
    EXPECT_EQ(then->b, move.b);
  }
  // Moved: touching it again says so
  Game::apply(after, move);
  screen.update(after, Game::legalActions(after), true);
  const Corner now = after.ships[static_cast<std::size_t>(move.a)].corner;
  EXPECT_TRUE(screen.tap(128, 96, BoardPicture::Spot{now.hex, now}).used);
  EXPECT_EQ(screen.message(), "That ship has moved this turn");
}

// The D-pad, A and B on a choosing screen: the home's pay's card in focus
// is the one picked, Right, Right to Fuel, and A takes it at once (the
// user's: one press); B leaves the build screen
TEST(BottomScreenTest, TheButtonsWorkTheChoosingScreens) {
  const State state = TestTables::playedUntil([](const State &s) {
    return s.phase == Phase::HomeIncome && Game::currentPlayer(s) != GameBots::kDealer;
  });
  ASSERT_EQ(state.phase, Phase::HomeIncome);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  using Key = BottomScreen::Key;
  EXPECT_EQ(screen.resourceInFocus(), Resource::Minerals);
  screen.press(Key::Right);
  screen.press(Key::Right);
  EXPECT_EQ(screen.resourceInFocus(), Resource::Fuel);
  const auto taken = screen.press(Key::Confirm);
  ASSERT_TRUE(taken.play.has_value());
  if (taken.play) {
    EXPECT_EQ(taken.play->a, static_cast<int>(Resource::Fuel));
  }
  // On the board the D-pad moves the board's pointer (TheDPadMovesAShip)
  EXPECT_TRUE(screen.press(Key::Down).used);
  const State main = TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  screen.update(main, Game::legalActions(main), true);
  screen.tap(240, 10, std::nullopt);
  ASSERT_EQ(screen.mode(), Mode::Build);
  EXPECT_TRUE(screen.press(Key::Back).used);
  EXPECT_EQ(screen.mode(), Mode::Board);
}

// Show resources opens and closes, your move or not
TEST(BottomScreenTest, ShowResourcesAnyTime) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), false);
  EXPECT_EQ(screen.info(), BottomScreen::Info::None);
  screen.tap(10, 10, std::nullopt);
  EXPECT_EQ(screen.info(), BottomScreen::Info::Resources);
  screen.update(state, Game::legalActions(state), true); // (stays open as the game goes on)
  EXPECT_EQ(screen.info(), BottomScreen::Info::Resources);
  screen.tap(10, 10, std::nullopt);
  EXPECT_EQ(screen.info(), BottomScreen::Info::None);
}

// Your roll waits for you: Roll shows only then, and a tap on
// it says to throw the dice
TEST(BottomScreenTest, RollWhenYourRollWaits) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), false, false);
  EXPECT_FALSE(screen.tap(10, 178, std::nullopt).roll);
  screen.update(state, Game::legalActions(state), false, true);
  const auto rolled = screen.tap(10, 178, std::nullopt);
  EXPECT_TRUE(rolled.roll);
  EXPECT_TRUE(rolled.used);
}

// The start move (Settings::startMove): once your ship is placed, its moves
// marked at once, as a ship's in a turn (the boost's too), and it has to
// move: a touch chooses, Confirm moves it, B only takes the choice back
TEST(BottomScreenTest, TheStartMoveIsMarkedAtOnce) {
  Settings settings = agreedRules(boardR3(), 4);
  settings.startMove = true;
  settings.firstRoundBoost = true;
  State state = newGame(4, settings);
  SeededRandom::Generator dealer(3);
  for (int guard = 0; guard < 400 && state.phase != Phase::StartMove; ++guard)
    Game::apply(state, Game::currentPlayer(state) == GameBots::kDealer
                           ? Game::dealerAction(state, dealer)
                           : Game::legalActions(state).front());
  ASSERT_EQ(state.phase, Phase::StartMove);
  state.player[static_cast<std::size_t>(state.turn)].resources = {0, 0, 1, 0, 0};
  const std::vector<Action> legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  ASSERT_EQ(screen.mode(), Mode::Placing);
  EXPECT_EQ(screen.placingCorners().size(), legal.size());
  EXPECT_EQ(screen.selectedShip(), legal.front().a);
  EXPECT_FALSE(screen.placingCornersWithFuel().empty()); // (a fuel's reach)
  const Corner to = boardCorners()[static_cast<std::size_t>(legal.back().b)];
  EXPECT_FALSE(screen.tap(128, 96, BoardPicture::Spot{to.hex, to}).play.has_value());
  screen.press(BottomScreen::Key::Back);
  EXPECT_EQ(screen.mode(), Mode::Placing); // (it must move)
  screen.tap(128, 96, BoardPicture::Spot{to.hex, to});
  const auto moved = screen.press(BottomScreen::Key::Confirm);
  ASSERT_TRUE(moved.play.has_value());
  EXPECT_EQ(*moved.play, legal.back());
}

// The start's placing: every place marked; a touch chooses (nothing played
// yet), Confirm places it; B takes the choice back, and Confirm then only
// says to touch a corner first
TEST(BottomScreenTest, AtTheStartATouchChoosesAndConfirmPlaces) {
  State state = newGame(4, agreedRules(boardR3(), 4));
  // (the starting hands dealt first, by the dealer)
  SeededRandom::Generator dealer(3);
  while (state.phase == Phase::StartCardsDraw)
    Game::apply(state, Game::dealerAction(state, dealer));
  ASSERT_EQ(state.phase, Phase::PlaceColony);
  const std::vector<Action> legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  EXPECT_EQ(screen.mode(), Mode::Placing);
  EXPECT_EQ(screen.placingCorners().size(), legal.size());
  const auto confirm = confirmButton();
  const auto tapConfirm = [&] {
    return screen.tap(static_cast<int>(confirm.x + confirm.size / 2),
                      static_cast<int>(confirm.y + confirm.size / 2), std::nullopt);
  };
  // Confirm before a touch: nothing placed
  EXPECT_FALSE(tapConfirm().play.has_value());
  EXPECT_FALSE(screen.message().empty());
  // A touch on a marked corner: chosen, not played
  const Corner corner = boardCorners()[static_cast<std::size_t>(legal[2].a)];
  const auto touched = screen.tap(128, 96, BoardPicture::Spot{corner.hex, corner});
  EXPECT_FALSE(touched.play.has_value());
  ASSERT_TRUE(screen.chosenPlacement().has_value());
  EXPECT_EQ(*screen.chosenPlacement(), legal[2]);
  // B takes it back; touched again, Confirm places it
  screen.press(BottomScreen::Key::Back);
  EXPECT_FALSE(screen.chosenPlacement().has_value());
  screen.tap(128, 96, BoardPicture::Spot{corner.hex, corner});
  const auto placed = tapConfirm();
  ASSERT_TRUE(placed.play.has_value());
  if (placed.play) {
    EXPECT_EQ(*placed.play, legal[2]);
  }
  EXPECT_FALSE(screen.chosenPlacement().has_value());
}

// After buying: the two cards dealt open by themselves; choosing one and
// Keep keeps it
TEST(BottomScreenTest, AfterBuyingOneOfTwoIsKept) {
  const State state =
      TestTables::playedBuyingUntil([](const State &s) { return s.phase == Phase::KeepContract; });
  ASSERT_EQ(state.phase, Phase::KeepContract);
  const std::vector<Action> legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  EXPECT_EQ(screen.mode(), Mode::Keep);
  EXPECT_FALSE(screen.press(BottomScreen::Key::Confirm).play.has_value()); // (none chosen)
  screen.press(BottomScreen::Key::Right);
  const auto kept = screen.press(BottomScreen::Key::Confirm);
  ASSERT_TRUE(kept.play.has_value());
  if (kept.play) {
    EXPECT_EQ(kept.play->kind, Kind::KeepContract);
  }
}

// While the cards dealt still turn over on the top screen, the cards to
// keep wait; let go, they open
TEST(BottomScreenTest, TheCardsToKeepWaitForTheirDeal) {
  const State state =
      TestTables::playedBuyingUntil([](const State &s) { return s.phase == Phase::KeepContract; });
  BottomScreen screen(kWidth, kHeight);
  EXPECT_TRUE(screen.setChoiceWaits(true));
  screen.update(state, Game::legalActions(state), true);
  EXPECT_EQ(screen.mode(), Mode::Board);
  EXPECT_TRUE(screen.setChoiceWaits(false));
  EXPECT_EQ(screen.mode(), Mode::Keep);
}

// The cards screen: Cards opens it; a card chosen and Play plays it (an
// Enforcer here, given to the player)
TEST(BottomScreenTest, TheCardsScreenPlaysACard) {
  State state = TestTables::playedUntil([](const State &s) {
    return s.phase == Phase::Main && Game::currentPlayer(s) != GameBots::kDealer;
  });
  ASSERT_EQ(state.phase, Phase::Main);
  state.player[static_cast<std::size_t>(state.turn)].contracts.push_back(kEnforcerCard);
  const std::vector<Action> legal = Game::legalActions(state);
  const bool playable = std::any_of(legal.begin(), legal.end(),
                                    [](const Action &a) { return a.kind == Kind::PlayEnforcer; });
  ASSERT_TRUE(playable) << "an Enforcer should be playable in the main part of a turn";
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  BoardButtons::Situation situation = BoardButtons::situationOf(state, legal, true);
  for (const auto &place : BoardButtons::layout(kWidth, kHeight, situation))
    if (place.button == BoardButtons::Button::Cards)
      screen.tap(static_cast<int>(place.x + place.size / 2),
                 static_cast<int>(place.y + place.size / 2), std::nullopt);
  EXPECT_EQ(screen.mode(), Mode::Cards);
  screen.press(BottomScreen::Key::Right); // (the first card)
  const auto played = screen.press(BottomScreen::Key::Confirm);
  EXPECT_EQ(played.play.has_value(), playable);
  if (played.play) {
    EXPECT_EQ(played.play->kind, Kind::PlayEnforcer);
  }
  screen.press(BottomScreen::Key::Back);
  EXPECT_EQ(screen.mode(), Mode::Board);
}

// The cards screen's cards are drawn while it shows and let go once it
// closes (each about 19 KB on a DS: kept, every kind held in a game filled
// its heap by the results)
TEST(BottomScreenTest, TheCardsScreensCardsAreLetGoOnceItCloses) {
  State state = TestTables::playedUntil([](const State &s) {
    return s.phase == Phase::Main && Game::currentPlayer(s) != GameBots::kDealer;
  });
  state.player[static_cast<std::size_t>(state.turn)].contracts.push_back(kEnforcerCard);
  const std::vector<Action> legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  for (const auto &place :
       BoardButtons::layout(kWidth, kHeight, BoardButtons::situationOf(state, legal, true)))
    if (place.button == BoardButtons::Button::Cards)
      screen.tap(static_cast<int>(place.x + place.size / 2),
                 static_cast<int>(place.y + place.size / 2), std::nullopt);
  ASSERT_EQ(screen.mode(), Mode::Cards);
  Canvas canvas(kWidth, kHeight);
  screen.draw(canvas);
  EXPECT_GT(screen.bigCardBytes(), 0u); // (the cards held, drawn)
  screen.press(BottomScreen::Key::Back);
  ASSERT_EQ(screen.mode(), Mode::Board);
  screen.update(state, legal, true);
  EXPECT_EQ(screen.bigCardBytes(), 0u);
}

// The other players' tabs: Other players opens them on the first other
// player, the top screen told whose; a new look at the game (as holding it
// for the view brings) leaves them open; left and right go through them;
// Back closes them
TEST(BottomScreenTest, TheOtherPlayersTabsStayOpenUntilBack) {
  const State state = newGame(4, agreedRules(boardR3(), 4));
  const std::vector<Action> legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  for (const auto &place :
       BoardButtons::layout(kWidth, kHeight, BoardButtons::situationOf(state, legal, true)))
    if (place.button == BoardButtons::Button::OtherPlayers)
      screen.tap(static_cast<int>(place.x + place.size / 2),
                 static_cast<int>(place.y + place.size / 2), std::nullopt);
  EXPECT_EQ(screen.mode(), Mode::Others);
  EXPECT_EQ(screen.info(), BottomScreen::Info::Player);
  EXPECT_EQ(screen.infoPlayer(), 1);
  screen.update(state, legal, true); // (the start's placing would take the screen)
  EXPECT_EQ(screen.mode(), Mode::Others);
  screen.press(BottomScreen::Key::Right);
  EXPECT_EQ(screen.infoPlayer(), 2);
  screen.press(BottomScreen::Key::Back);
  EXPECT_EQ(screen.info(), BottomScreen::Info::None);
  EXPECT_NE(screen.mode(), Mode::Others);
}

// The log: its button opens the last few turns (once one has ended), the
// game held while it's read (Info::Log); it stays as the game moves on; up
// and down through them; B or A closes it
TEST(BottomScreenTest, TheLogOfTurnsOpensFromItsButton) {
  const State state = newGame(4, agreedRules(boardR3(), 4));
  const std::vector<Action> legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  const auto tapLog = [&] {
    for (const auto &place : BoardButtons::layout(kWidth, kHeight, {.turnsLogged = true}))
      if (place.button == BoardButtons::Button::Log)
        screen.tap(static_cast<int>(place.x + place.size / 2),
                   static_cast<int>(place.y + place.size / 2), std::nullopt);
  };
  screen.update(state, legal, false);
  tapLog(); // (no turn ended yet: it says so, and stays on the board)
  EXPECT_EQ(screen.mode(), Mode::Board);
  EXPECT_FALSE(screen.message().empty());
  screen.setTurns({{.player = 1, .who = "Vega", .what = "built a ship"},
                   {.player = 2, .who = "Lyra", .what = "passed"}},
                  2);
  screen.update(state, legal, false);
  tapLog();
  EXPECT_EQ(screen.mode(), Mode::Log);
  EXPECT_TRUE(screen.looking());
  EXPECT_TRUE(screen.coversBoard());
  EXPECT_EQ(screen.info(), BottomScreen::Info::Log);
  screen.update(state, legal, true); // (the start's placing would take the screen)
  EXPECT_EQ(screen.mode(), Mode::Log);
  screen.press(BottomScreen::Key::Down); // (down to the earlier)
  screen.press(BottomScreen::Key::Back);
  EXPECT_EQ(screen.info(), BottomScreen::Info::None);
  EXPECT_NE(screen.mode(), Mode::Log);
  // (A closes it too; and its Back, touched)
  screen.update(state, legal, false);
  tapLog();
  screen.press(BottomScreen::Key::Confirm);
  EXPECT_EQ(screen.mode(), Mode::Board);
  tapLog();
  const FootButtons::Area back = FootButtons::backArea(kWidth);
  screen.tap(static_cast<int>(back.x + back.width / 2), static_cast<int>(back.y + back.height / 2),
             std::nullopt);
  EXPECT_EQ(screen.mode(), Mode::Board);
}

// The trade room: Trade opens it on your trading; a bank trade touched in
// (a kind given, a kind got) and Trade ends the turn's offers to players,
// then (once the rules allow it) makes the trade
TEST(BottomScreenTest, TheTradeRoomMakesABankTrade) {
  State state = newGame(4, agreedRules(boardR3(), 4), 0);
  SeededRandom::Generator random(41);
  for (int guard = 0; guard < 4000; ++guard) {
    if (state.phase == Phase::Trading && state.turn == 0 && state.round > 2)
      break;
    Game::apply(state, Game::currentPlayer(state) == GameBots::kDealer
                           ? Game::dealerAction(state, random)
                           : Game::legalActions(state).front());
  }
  ASSERT_EQ(state.phase, Phase::Trading);
  state.player[0].resources = {6, 0, 0, 0, 0};
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  for (const auto &place : BoardButtons::layout(
           kWidth, kHeight, BoardButtons::situationOf(state, Game::legalActions(state), true)))
    if (place.button == BoardButtons::Button::Trade)
      screen.tap(static_cast<int>(place.x + place.size / 2),
                 static_cast<int>(place.y + place.size / 2), std::nullopt);
  ASSERT_EQ(screen.mode(), Mode::Trade);
  // Minerals given (the first card of the give row, the lower), Food got
  // (the second of the get row, the upper): the cards' middles
  const ChoiceScreens::TradeLayout trade = ChoiceScreens::tradeLayout(kWidth, kHeight);
  const auto tapMiddle = [&](const ChoiceScreens::Box &card) {
    screen.tap(static_cast<int>(card.x + card.w / 2), static_cast<int>(card.y + card.h / 2),
               std::nullopt);
  };
  tapMiddle(trade.card(trade.giveTop, 0));
  tapMiddle(trade.card(trade.getTop, 1));
  const auto first = screen.press(BottomScreen::Key::Confirm);
  ASSERT_TRUE(first.play.has_value());
  if (first.play) {
    EXPECT_EQ(first.play->kind, Kind::EndTrading);
    ASSERT_TRUE(Game::apply(state, *first.play));
  }
  screen.update(state, Game::legalActions(state), true);
  const auto next = screen.nextQueued();
  ASSERT_TRUE(next.has_value());
  if (next) {
    EXPECT_EQ(next->kind, Kind::Trade);
    EXPECT_TRUE(Game::apply(state, *next));
    EXPECT_EQ(state.player[0].resources[1], 1);
  }
}

// A 7 with no planet turned over yet: the blockade stays, the only move, made
// for you: once, however often the panel's told the same state; and again when
// it's still yours after that (a move lost with its link, between devices: sent
// once only, the game stopped for good)
TEST(BottomScreenTest, ABlockadeWithNowhereToGoIsMadeAgainIfItWasLost) {
  State state = TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  state.phase = Phase::Blockade;
  const std::vector<Action> stays{{Kind::MoveBlockade, -1, -1}};
  BottomScreen screen(kWidth, kHeight);
  for (int time = 0; time < 2; ++time) {
    screen.update(state, stays, true);
    screen.update(state, stays, true);
    EXPECT_EQ(screen.nextQueued(), stays.front()) << time;
    screen.update(state, stays, true);
    EXPECT_EQ(screen.nextQueued(), std::nullopt) << time;
    screen.update(state, {}, false); // (on its way; then lost)
  }
}

// The blockade (a 7): the planets it can go to marked; a touch on one
// chooses it, Confirm moves it (or asks whom to steal from). With nowhere
// to go, the only move is queued for the app, and it says so
TEST(BottomScreenTest, TheBlockadeIsPlacedLikeEverythingElse) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Blockade; });
  ASSERT_EQ(state.phase, Phase::Blockade);
  const auto legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  const bool nowhere =
      std::all_of(legal.begin(), legal.end(), [](const Action &a) { return a.a < 0; });
  if (nowhere) {
    const auto queued = screen.nextQueued();
    ASSERT_TRUE(queued.has_value());
    EXPECT_EQ(queued->kind, Kind::MoveBlockade);
    EXPECT_FALSE(screen.message().empty());
    return;
  }
  EXPECT_EQ(screen.mode(), Mode::Placing);
  const auto hexes = screen.placingHexes();
  ASSERT_FALSE(hexes.empty());
  const Hex there = hexes.front();
  EXPECT_FALSE(screen.tap(128, 96, BoardPicture::Spot{there, Corner{there, 0}}).play.has_value());
  ASSERT_TRUE(screen.chosenPlacement().has_value());
  const auto confirmed = screen.press(BottomScreen::Key::Confirm);
  if (confirmed.play) {
    EXPECT_EQ(confirmed.play->kind, Kind::MoveBlockade);
  } else {
    EXPECT_EQ(screen.mode(), Mode::Players); // (whom to steal from)
  }
}

// Two of your ships on one corner (a new ship built on its colony, under
// one that has moved): touching it chose the first, which couldn't move,
// so the new one, which must move before End Turn, couldn't be chosen
TEST(BottomScreenTest, TouchingTwoShipsOnACornerChoosesTheOneThatCanMove) {
  State state = TestTables::playedUntil([](const State &s) {
    return s.phase == Phase::Main && Game::currentPlayer(s) != GameBots::kDealer &&
           std::any_of(s.ships.begin(), s.ships.end(),
                       [&](const Ship &ship) { return ship.owner == s.turn; });
  });
  ASSERT_EQ(state.phase, Phase::Main);
  const auto own = std::find_if(state.ships.begin(), state.ships.end(),
                                [&](const Ship &ship) { return ship.owner == state.turn; });
  const int moved = static_cast<int>(own - state.ships.begin());
  std::vector<Action> legal;
  for (const Action &a : Game::legalActions(state))
    if (a.kind != Kind::Move || a.a != moved)
      legal.push_back(a);
  // (a second ship on the same corner, with the first's moves; the first none)
  state.ships.push_back(state.ships[static_cast<std::size_t>(moved)]);
  const int fresh = static_cast<int>(state.ships.size()) - 1;
  for (const Action &a : Game::legalActions(state))
    if (a.kind == Kind::Move && a.a == moved)
      legal.push_back({Kind::Move, fresh, a.b, a.c});
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, legal, true);
  const BoardPicture map(kWidth, kHeight, ScratchPadd::TextureRecipe::Smoothing::Coarse);
  const auto at = map.where(state.ships[static_cast<std::size_t>(fresh)].corner);
  const int x = static_cast<int>(at.x), y = static_cast<int>(at.y);
  screen.tap(x, y, map.at(x, y));
  EXPECT_EQ(screen.mode(), Mode::Placing);
  EXPECT_EQ(screen.selectedShip(), std::optional<int>(fresh));
}

// An offer to you is answered with the pad too: A accepts, B declines (B did
// nothing, so a player on the buttons alone couldn't decline it)
TEST(BottomScreenTest, BDeclinesAnOffer) {
  const State state = TestTables::offeredToYou();
  ASSERT_EQ(state.phase, Phase::TradeReply);
  ASSERT_EQ(Game::currentPlayer(state), 0);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  ASSERT_EQ(screen.mode(), Mode::Trade);
  const BottomScreen::Outcome declined = screen.press(BottomScreen::Key::Back);
  ASSERT_TRUE(declined.play.has_value());
  EXPECT_EQ(declined.play->kind, Kind::DeclineTrade);
}

// ------------------------------------------------------------ The D-pad on the board

namespace {
using Key = BottomScreen::Key;
using Target = BoardFocus::Target;

// The map the D-pad's pointer steps over (where each place is drawn)
const BoardPicture &mapOfTheBoard() {
  static const BoardPicture kMap(kWidth, kHeight, ScratchPadd::TextureRecipe::Smoothing::Coarse);
  return kMap;
}
Key keyOf(BoardFocus::Direction direction) {
  using Direction = BoardFocus::Direction;
  return direction == Direction::Up     ? Key::Up
         : direction == Direction::Down ? Key::Down
         : direction == Direction::Left ? Key::Left
                                        : Key::Right;
}
// The D-pad pressed until the pointer's on `goal` (BoardFocus::towards's
// way): whether it got there
bool pointTo(BottomScreen &screen, const Target &goal) {
  for (int presses = 0; presses < 40; ++presses) {
    if (screen.boardFocus() && screen.boardFocus()->same(goal))
      return true;
    const auto targets = screen.boardTargets();
    const auto at =
        std::find_if(targets.begin(), targets.end(), [&](const Target &t) { return t.same(goal); });
    if (at == targets.end())
      return false;
    const auto way = BoardFocus::towards(targets, screen.focusOrigin(),
                                         static_cast<std::size_t>(at - targets.begin()));
    if (!way)
      return false;
    screen.press(keyOf(*way));
  }
  return false;
}
Target placeTarget(const Corner &corner) { return {.kind = Target::Kind::Place, .place = corner}; }
Target buttonTarget(BoardButtons::Button button) {
  return {.kind = Target::Kind::Button, .button = button};
}
} // namespace

// The board by the buttons alone (the user's: every board action needed
// the stylus): the D-pad takes the pointer to one of your ships, A takes
// it up (its moves marked, as touching it does); the D-pad then chooses
// each marked corner it lands on, and A moves the ship there
TEST(BottomScreenTest, TheDPadMovesAShip) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  const auto legal = Game::legalActions(state);
  const auto move = std::find_if(legal.begin(), legal.end(),
                                 [](const Action &a) { return a.kind == Kind::Move; });
  ASSERT_NE(move, legal.end());
  const Corner from = state.ships[static_cast<std::size_t>(move->a)].corner;
  const Corner to = boardCorners()[static_cast<std::size_t>(move->b)];
  BottomScreen screen(kWidth, kHeight);
  screen.setMap(&mapOfTheBoard());
  screen.update(state, legal, true);
  EXPECT_FALSE(screen.boardFocus().has_value()); // (none until pressed)
  ASSERT_TRUE(pointTo(screen, placeTarget(from)));
  EXPECT_EQ(screen.focusedPlace(), from);
  EXPECT_FALSE(screen.press(Key::Confirm).play.has_value());
  ASSERT_EQ(screen.mode(), Mode::Placing);
  EXPECT_EQ(screen.selectedShip(), move->a);
  ASSERT_TRUE(pointTo(screen, placeTarget(to)));
  EXPECT_EQ(screen.chosenPlacement(), *move); // (chosen as the pointer landed)
  const auto moved = screen.press(Key::Confirm);
  ASSERT_TRUE(moved.play.has_value());
  EXPECT_EQ(*moved.play, *move);
  EXPECT_EQ(screen.mode(), Mode::Board);
}

// The start's placing by the D-pad: each marked corner the pointer lands on
// chosen (the piece shown there), B puts it down (and the pointer away;
// the start's piece must still be placed), A places it
TEST(BottomScreenTest, TheDPadPlacesAtTheStart) {
  State state = newGame(4, agreedRules(boardR3(), 4));
  SeededRandom::Generator dealer(3);
  while (state.phase == Phase::StartCardsDraw)
    Game::apply(state, Game::dealerAction(state, dealer));
  ASSERT_EQ(state.phase, Phase::PlaceColony);
  const std::vector<Action> legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.setMap(&mapOfTheBoard());
  screen.update(state, legal, true);
  for (const Key key : {Key::Right, Key::Down, Key::Left, Key::Up}) {
    screen.press(key);
    ASSERT_TRUE(screen.focusedPlace().has_value());
    ASSERT_TRUE(screen.chosenPlacement().has_value());
    EXPECT_EQ(boardCorners()[static_cast<std::size_t>(screen.chosenPlacement()->a)],
              *screen.focusedPlace());
  }
  EXPECT_TRUE(screen.press(Key::Back).used);
  EXPECT_FALSE(screen.chosenPlacement().has_value());
  EXPECT_FALSE(screen.boardFocus().has_value());
  screen.press(Key::Back);
  EXPECT_EQ(screen.mode(), Mode::Placing); // (it must be placed)
  screen.press(Key::Left);
  const auto chosen = screen.chosenPlacement();
  ASSERT_TRUE(chosen.has_value());
  const auto placed = screen.press(Key::Confirm);
  ASSERT_TRUE(placed.play.has_value());
  EXPECT_EQ(*placed.play, *chosen);
}

// The board's buttons are on the pointer's way too: A on one presses it,
// as a touch does (Build opens the build screen, End Turn ends the turn),
// and the button in focus is outlined in the focus colour
TEST(BottomScreenTest, TheDPadPressesTheBoardsButtons) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  const auto legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.setMap(&mapOfTheBoard());
  screen.update(state, legal, true);
  ASSERT_TRUE(pointTo(screen, buttonTarget(BoardButtons::Button::Build)));
  EXPECT_EQ(screen.focusedButton(), BoardButtons::Button::Build);
  // (outlined: the focus colour on the button)
  {
    std::vector<Canvas::Colour> pixels(static_cast<std::size_t>(kWidth * kHeight));
    Canvas canvas = Canvas::over(pixels, kWidth, kHeight);
    screen.drawOverBoard(canvas);
    const auto build = screen.buttonAt(BoardButtons::Button::Build);
    ASSERT_TRUE(build.has_value());
    int focusPixels = 0;
    for (int y = (*build)[1] - 11; y <= (*build)[1] + 11; ++y)
      for (int x = (*build)[0] - 11; x <= (*build)[0] + 11; ++x)
        focusPixels += canvas.at(x, y) == ScratchPadd::Buttons::Style{}.focus ? 1 : 0;
    EXPECT_GT(focusPixels, 20);
  }
  screen.press(Key::Confirm);
  EXPECT_EQ(screen.mode(), Mode::Build);
  screen.press(Key::Back);
  EXPECT_EQ(screen.mode(), Mode::Board);
  ASSERT_TRUE(pointTo(screen, buttonTarget(BoardButtons::Button::EndTurn)));
  const auto ended = screen.press(Key::Confirm);
  ASSERT_TRUE(ended.play.has_value());
  EXPECT_EQ(ended.play->kind, Kind::EndTurn);
}

// The blockade by the D-pad: the pointer steps between the planets it can
// go to (each one's middle), choosing each; A moves it there (or asks whom
// to steal from)
TEST(BottomScreenTest, TheDPadPlacesTheBlockade) {
  // (a game whose blockade has planets to go to: some turned over)
  const auto somewhere = [](const State &s) {
    return s.phase == Phase::Blockade &&
           std::ranges::any_of(Game::legalActions(s), [](const Action &a) { return a.a >= 0; });
  };
  // (the bots' ships turn planets over; first moves alone never do)
  TableGame game(TestTables::yourTable(5));
  ASSERT_TRUE(TestTables::playedOnUntil(
      game, [&](const TableGame &g) { return somewhere(g.state()); }, 4000));
  const State state = game.state();
  const auto legal = Game::legalActions(state);
  BottomScreen screen(kWidth, kHeight);
  screen.setMap(&mapOfTheBoard());
  screen.update(state, legal, true);
  ASSERT_EQ(screen.mode(), Mode::Placing);
  const auto hexes = screen.placingHexes();
  ASSERT_FALSE(hexes.empty());
  ASSERT_TRUE(pointTo(screen, placeTarget(Corner{hexes.back(), -1})));
  ASSERT_TRUE(screen.chosenPlacement().has_value());
  EXPECT_EQ(state.planets[static_cast<std::size_t>(screen.chosenPlacement()->a)].hex, hexes.back());
  const auto confirmed = screen.press(Key::Confirm);
  if (confirmed.play)
    EXPECT_EQ(confirmed.play->kind, Kind::MoveBlockade);
  else
    EXPECT_EQ(screen.mode(), Mode::Players); // (whom to steal from)
}

// A touch takes the pointer's place (the next press steps from what it
// chose); on the board, B puts the pointer away, then is the app's
TEST(BottomScreenTest, ATouchOrBPutsThePointerAway) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  BottomScreen screen(kWidth, kHeight);
  screen.setMap(&mapOfTheBoard());
  screen.update(state, Game::legalActions(state), true);
  screen.press(Key::Up);
  ASSERT_TRUE(screen.boardFocus().has_value());
  screen.tap(128, 96, std::nullopt);
  EXPECT_FALSE(screen.boardFocus().has_value());
  screen.press(Key::Up);
  ASSERT_TRUE(screen.boardFocus().has_value());
  EXPECT_TRUE(screen.press(Key::Back).used);
  EXPECT_FALSE(screen.boardFocus().has_value());
  EXPECT_FALSE(screen.press(Key::Back).used);
}

// While your roll waits, A throws the dice (as the banner says), unless the
// pointer's on another button: A presses that one
TEST(BottomScreenTest, AThrowsTheDiceUnlessThePointerIsOnAnotherButton) {
  const State state =
      TestTables::playedUntil([](const State &s) { return s.phase == Phase::Main; });
  BottomScreen screen(kWidth, kHeight);
  screen.setMap(&mapOfTheBoard());
  screen.update(state, Game::legalActions(state), false, true);
  EXPECT_TRUE(screen.confirmRolls());
  ASSERT_TRUE(pointTo(screen, buttonTarget(BoardButtons::Button::ShowResources)));
  EXPECT_FALSE(screen.confirmRolls());
  screen.press(Key::Confirm);
  EXPECT_EQ(screen.info(), BottomScreen::Info::Resources);
  ASSERT_TRUE(pointTo(screen, buttonTarget(BoardButtons::Button::Roll)));
  EXPECT_TRUE(screen.confirmRolls());
  EXPECT_TRUE(screen.press(Key::Confirm).roll);
}

// The trade room by the buttons: down to the row to get, A adds the card
// in focus; down to the row to give, B takes one back and A adds it again;
// down to the buttons (the go button in focus once the deal can be made),
// and A trades
TEST(BottomScreenTest, TheDPadMakesABankTrade) {
  State state = newGame(4, agreedRules(boardR3(), 4), 0);
  SeededRandom::Generator random(41);
  for (int guard = 0; guard < 4000; ++guard) {
    if (state.phase == Phase::Trading && state.turn == 0 && state.round > 2)
      break;
    Game::apply(state, Game::currentPlayer(state) == GameBots::kDealer
                           ? Game::dealerAction(state, random)
                           : Game::legalActions(state).front());
  }
  ASSERT_EQ(state.phase, Phase::Trading);
  state.player[0].resources = {6, 0, 0, 0, 0};
  BottomScreen screen(kWidth, kHeight);
  screen.setMap(&mapOfTheBoard());
  screen.update(state, Game::legalActions(state), true);
  ASSERT_TRUE(pointTo(screen, buttonTarget(BoardButtons::Button::Trade)));
  screen.press(Key::Confirm);
  ASSERT_EQ(screen.mode(), Mode::Trade);
  using Row = ChoiceScreens::TradeFocus::Row;
  EXPECT_EQ(screen.tradeFocus().row, Row::Tabs);
  screen.press(Key::Down);
  EXPECT_EQ(screen.tradeFocus().row, Row::Get);
  screen.press(Key::Right); // (Food)
  screen.press(Key::Confirm);
  EXPECT_EQ(screen.trade().get()[1], 1);
  screen.press(Key::Down);
  EXPECT_EQ(screen.tradeFocus().row, Row::Give);
  screen.press(Key::Left); // (Minerals)
  screen.press(Key::Confirm);
  EXPECT_GT(screen.trade().give()[0], 0);
  screen.press(Key::Back); // (taken back, the room still open)
  EXPECT_EQ(screen.trade().give()[0], 0);
  EXPECT_EQ(screen.mode(), Mode::Trade);
  screen.press(Key::Confirm);
  screen.press(Key::Down);
  EXPECT_EQ(screen.tradeFocus().row, Row::Buttons);
  EXPECT_EQ(screen.tradeFocus().button, ChoiceScreens::ActionButton::Confirm);
  const auto first = screen.press(Key::Confirm);
  ASSERT_TRUE(first.play.has_value());
  EXPECT_EQ(first.play->kind, Kind::EndTrading);
  ASSERT_TRUE(Game::apply(state, *first.play));
  screen.update(state, Game::legalActions(state), true);
  const auto next = screen.nextQueued();
  ASSERT_TRUE(next.has_value());
  EXPECT_EQ(next->kind, Kind::Trade);
}

// An offer to you by the buttons: A accepts (the focus starts on Accept);
// left to Decline, A declines; further left, Counter, A counters (its rows
// to pick on, B back to the offer)
TEST(BottomScreenTest, TheDPadAnswersAnOffer) {
  const State state = TestTables::offeredToYou();
  ASSERT_EQ(state.phase, Phase::TradeReply);
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  ASSERT_EQ(screen.mode(), Mode::Trade);
  using ActionButton = ChoiceScreens::ActionButton;
  EXPECT_EQ(screen.tradeFocus().button, ActionButton::Confirm);
  screen.press(Key::Left);
  EXPECT_EQ(screen.tradeFocus().button, ActionButton::Decline);
  if (screen.trade().canCounter()) {
    screen.press(Key::Left);
    EXPECT_EQ(screen.tradeFocus().button, ActionButton::Back);
    screen.press(Key::Confirm);
    EXPECT_TRUE(screen.trade().countering());
    EXPECT_EQ(screen.tradeFocus().row, ChoiceScreens::TradeFocus::Row::Get);
    screen.press(Key::Up); // (no tabs while countering)
    EXPECT_EQ(screen.tradeFocus().row, ChoiceScreens::TradeFocus::Row::Get);
    screen.press(Key::Down); // (to the row to give: nothing to take back there yet...)
    while (screen.trade().give()[static_cast<std::size_t>(screen.tradeFocus().card)] > 0)
      screen.press(Key::Right);
    screen.press(Key::Back); // (...so B goes back to the offer)
    EXPECT_FALSE(screen.trade().countering());
    EXPECT_EQ(screen.tradeFocus().button, ActionButton::Confirm);
    screen.press(Key::Left);
  }
  const auto declined = screen.press(Key::Confirm);
  ASSERT_TRUE(declined.play.has_value());
  EXPECT_EQ(declined.play->kind, Kind::DeclineTrade);
}

// A first-time tip over whatever the touch panel shows: over the board's
// buttons, its area drawn again under it (and once more after it's gone),
// and over a choosing screen too
TEST(BottomScreenTest, ATipIsDrawnOverTheBoardAndTheChoosingScreens) {
  const State state = TestTables::atFirstMain();
  BottomScreen screen(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), false);
  const std::size_t without = screen.overBoardAreas().size();
  screen.setTip(Tip::Build);
  EXPECT_EQ(screen.overBoardAreas().size(), without + 1);
  const TipLayout tip = tipLayout(Tip::Build, kWidth, kHeight);
  std::vector<Canvas::Colour> map(static_cast<std::size_t>(kWidth * kHeight), Palette::kSpace);
  Canvas board = Canvas::over(map, kWidth, kHeight);
  screen.drawOverBoard(board);
  // (its amber edge, at its left)
  EXPECT_EQ(board.at(static_cast<int>(tip.x), static_cast<int>(tip.y + tip.h / 2)),
            Palette::kHighlight);
  Canvas canvas(kWidth, kHeight);
  screen.update(state, Game::legalActions(state), true);
  screen.tap(230, 10, std::nullopt); // (Build: the build screen covers the board)
  if (screen.coversBoard()) {
    screen.draw(canvas);
    EXPECT_EQ(canvas.at(static_cast<int>(tip.x), static_cast<int>(tip.y + tip.h / 2)),
              Palette::kHighlight);
  }
  const std::size_t withTip = screen.overBoardAreas().size();
  screen.setTip(std::nullopt);
  EXPECT_EQ(screen.overBoardAreas().size(), withTip - 1);
}

// The log as a desktop's dock shows it beside the main screen
// (drawPanel): the turns drawn, and no foot (nothing there to press: its
// bottom rows the ground's alone)
TEST(BottomScreenTest, TheLogPanelShowsTheTurnsWithoutAFoot) {
  BottomScreen screen(320, 240);
  screen.setTurns({{.player = 1, .round = 1, .who = "Lyra", .what = "built a station"}}, 1);
  Canvas canvas(320, 168);
  screen.drawPanel(BottomScreen::Panel::Log, canvas);
  const auto pixels = canvas.pixels();
  const Canvas::Colour ground = pixels[0];
  const auto rowIsGround = [&](int y) {
    const auto row = static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.width());
    for (int x = 0; x < canvas.width(); ++x)
      if (!(pixels[row + static_cast<std::size_t>(x)] == ground))
        return false;
    return true;
  };
  bool drawn = false;
  for (int y = 0; y < 60; ++y)
    drawn = drawn || !rowIsGround(y);
  EXPECT_TRUE(drawn); // (the heading and Lyra's turn)
  for (int y = canvas.height() - 36; y < canvas.height(); ++y) {
    EXPECT_TRUE(rowIsGround(y)) << y;
  }
}

// The docked log is drawn again each time a turn ends, also once the log
// keeps no more (TurnLog::kKept: after the 8th its turns' count stays the
// same, while the turns in it change)
TEST(BottomScreenTest, TheLogPanelsKeyChangesEveryTurn) {
  BottomScreen screen(320, 240);
  std::vector<TurnLog::Turn> kept;
  std::vector<int> before = screen.panelKey(BottomScreen::Panel::Log);
  for (int ended = 1; ended <= 20; ++ended) {
    kept.push_back({.player = ended % 4, .round = 1 + (ended - 1) / 4, .what = "passed"});
    if (kept.size() > TurnLog::kKept)
      kept.erase(kept.begin());
    screen.setTurns(kept, ended);
    const std::vector<int> key = screen.panelKey(BottomScreen::Panel::Log);
    EXPECT_NE(key, before) << "turn " << ended;
    before = key;
  }
  EXPECT_EQ(kept.size(), TurnLog::kKept); // (the 9th and 20th among them)
}

// The other players' panel follows the game as the touch panel does, so a
// trade mid-turn changes what it shows (its key) without a turn ending; the
// log's key waits for a turn. Its ships are the ships on the board
TEST(BottomScreenTest, TheOtherPlayersPanelChangesMidTurn) {
  State state = TestTables::atFirstMain();
  BottomScreen screen(320, 240);
  screen.update(state, Game::legalActions(state), true);
  const auto players = screen.panelKey(BottomScreen::Panel::Players);
  const auto log = screen.panelKey(BottomScreen::Panel::Log);
  const int other = (state.turn + 1) % state.players;
  ++state.player[static_cast<std::size_t>(other)].resources[0];
  screen.update(state, Game::legalActions(state), true);
  EXPECT_NE(screen.panelKey(BottomScreen::Panel::Players), players);
  EXPECT_EQ(screen.panelKey(BottomScreen::Panel::Log), log);
  const auto ships = std::count_if(state.ships.begin(), state.ships.end(),
                                   [&](const Ship &s) { return s.owner == other; });
  EXPECT_GT(ships, 0);
  EXPECT_EQ(viewOf(state, other).ships, ships);
}
