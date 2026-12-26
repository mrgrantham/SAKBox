// JoinScreen.hpp - joining a table between devices, on the touch panel:
// the tables heard nearby (hosts announcing themselves on the local
// network), a row each, a few at a time; picking one fills in where it is
// (and its code, if its host announces it); or the code its host shows and
// the host's address, each a field that opens the keyboard (with digits:
// ScratchPadd::OnScreenKeyboard), typed; then Join. While the device looks
// for the table, where it's looking, and if the host refuses it, why.
//
//   JoinScreen join(320, 240);
//   join.open("K7QM", "192.168.4.45");          // (the last ones, if any)
//   join.setNearby(tables);                     // (as they're heard: TablesNearby)
//   if (join.touch(x, y, now) == JoinScreen::Outcome::Join) send(JoinTable{...join.code()...});
//   join.setLooking(true);  join.setRefused("wrong code");
#pragma once

#include <CosmicHex/Handheld/TableNearby.hpp>

#include <ScratchPadd/Buttons/Buttons.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

class JoinScreen {
public:
  static constexpr std::size_t kCodeLetters = 4; // (the bridge's codes)
  static constexpr std::size_t kLongestAddress = 39;
  // The tables nearby shown at once; More shows the next ones
  static constexpr std::size_t kRowsShown = 3;

  JoinScreen(int width, int height);

  // Shown, the fields as given (the code in capitals, as the host shows
  // it), no tables heard yet
  void open(std::string code, std::string address);
  const std::string &code() const { return code_; }
  const std::string &address() const { return address_; }
  // The host's port, as a table picked announced it (0 when typed: the usual)
  std::uint16_t port() const { return port_; }
  // Ready to join: a whole code and an address
  bool ready() const { return code_.size() == kCodeLetters && !address_.empty(); }
  bool typing() const { return keyboard_.has_value(); }

  // The tables heard nearby now (in the order first heard). One picked
  // stays picked while it's heard; its fields stay filled when it goes
  void setNearby(std::vector<TableNearby> tables);
  const std::vector<TableNearby> &nearby() const { return nearby_; }
  // The one picked (none: none, or the address typed since)
  std::optional<TableNearby> picked() const;

  // Looking for the table (Join pressed), or refused and why (looking no more)
  void setLooking(bool looking);
  void setRefused(std::string why);
  bool looking() const { return looking_; }
  // What it says of that, over the foot's buttons, a line each: its words and
  // the middle of its letters down the screen
  struct StatusLine {
    std::string words;
    float middle = 0;
  };
  std::vector<StatusLine> statusLines() const;

  using Key = ScratchPadd::OnScreenKeyboard::Key;
  enum class Outcome : std::uint8_t { None, Back, Picked, Join };
  Outcome press(Key key, double now);
  Outcome touch(int x, int y, double now);

  void draw(ScratchPadd::Canvas &canvas, double now);
  const std::vector<ScratchPadd::Buttons::Button> &buttons() const { return buttons_.buttons(); }
  bool pressing(double now) const;
  // Its buttons' ids (buttons()): the fields, More, the rows shown
  // (IdTable for the first, then on), Back and Join
  enum Id : int { IdCode = 1, IdAddress, IdMore, IdTable = 10, IdBack = 100, IdJoin };

private:
  void setButtons();
  void typed(); // (after a key on the keyboard: a field done?)
  Outcome pick(std::size_t index, double now);
  std::size_t pages() const;

  int width_, height_;
  std::string code_, address_, refused_;
  std::uint16_t port_ = 0;
  std::vector<TableNearby> nearby_;
  std::optional<std::uint32_t> picked_; // (its id)
  std::size_t page_ = 0;
  bool looking_ = false;
  int typingField_ = IdCode;
  ScratchPadd::Buttons::Panel buttons_;
  std::optional<ScratchPadd::OnScreenKeyboard> keyboard_;
};

} // namespace CosmicHex::Handheld
