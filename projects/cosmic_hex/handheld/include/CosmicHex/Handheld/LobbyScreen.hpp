// LobbyScreen.hpp - a table between devices as it fills, before its game
// (the lobby), on the touch panel: the host's code and address big enough
// to read across a room, who's in (the host first, the rest as they
// joined, a bot in each seat no one has taken), and the table's choices.
// The host changes them (each a button that steps through its choices, as
// the settings' are) and starts the game; everyone else sees them as they
// are and waits. Leave, or Start (the host's); the roll that orders everyone
// comes as the game starts.
//
//   Players        < 4 >           2 to 4, never fewer than are in
//   Board          < Ring (R3) >   boardChoices(players): three players a
//                                  three-home board
//   If one drops   < Wait >        wait for them, or a bot after a while
//
//   LobbyScreen lobby(320, 240);
//   lobby.show(news.lobby, news.hosting, news.code, news.address, news.problem);
//   if (lobby.press(Key::Confirm, now) == LobbyScreen::Outcome::Chose) send(lobby.choices());
//   lobby.draw(canvas, now);
#pragma once

#include <CosmicHex/Handheld/TableLobby.hpp>
#include <CosmicHex/Rules.hpp>

#include <ScratchPadd/Buttons/Buttons.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

class LobbyScreen {
public:
  // (a screen `width` across, `height` down: laid out by its width, as
  // the other screens are)
  LobbyScreen(int width, int height);

  // What it shows: the lobby as this device sees it, whether this device
  // hosts it, the code and address others join with, and, hosting, why no
  // one can yet ("port 5007 is in use": said over the code)
  void show(const TableLobby &lobby, bool hosting, std::string code, std::string address,
            std::string problem = {});
  const TableLobby &lobby() const { return lobby_; }
  bool hosting() const { return hosting_; }

  using Key = ScratchPadd::OnScreenKeyboard::Key;
  // Chose: one of the host's choices stepped on (choices(): to send the
  // host's table, which tells everyone)
  enum class Outcome : std::uint8_t { None, Leave, Start, Chose };
  Outcome press(Key key, double now);
  Outcome touch(int x, int y, double now);
  // The host's choices, with the last step taken
  TableLobby choices() const { return chosen_; }

  void draw(ScratchPadd::Canvas &canvas, double now);
  // The host's line over the code: to join with it, or why no one can yet
  std::string lineOverCode() const;
  const std::vector<ScratchPadd::Buttons::Button> &buttons() const { return buttons_.buttons(); }
  // Whether a button's press glow is still fading
  bool pressing(double now) const { return buttons_.pressing(now); }
  // Its buttons' ids (buttons()): the host's choices, Leave and Start
  enum Id : int { IdPlayers = 1, IdBoard, IdDropOut, IdLeave = 100, IdStart };

private:
  void setButtons();
  // The choice behind a button stepped on to its next (round again)
  void step(int id);
  // A row's top, a DS's pixels down: a seat's, and a choice's
  float seatTop(int seat) const;
  float choiceTop(int row) const;

  int width_; // (laid out by it: a DS's pixels, scaled)
  TableLobby lobby_, chosen_;
  bool hosting_ = false;
  std::string code_, address_, problem_;
  ScratchPadd::Buttons::Panel buttons_;
};

} // namespace CosmicHex::Handheld
