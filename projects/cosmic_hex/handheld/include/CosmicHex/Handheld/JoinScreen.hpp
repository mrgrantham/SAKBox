// JoinScreen.hpp - joining a table between devices, on the touch panel:
// the code its host shows, and the host's address, each a field that opens
// the keyboard (with digits: ScratchPadd::OnScreenKeyboard), then Join;
// while the device looks for the table, where it's looking, and if the
// host refuses it, why. The address is the one way to find a host for
// now; tables heard nearby (a host announcing itself) will fill it in.
//
//   JoinScreen join(320, 240);
//   join.open("K7QM", "192.168.4.45");          // (the last ones, if any)
//   if (join.touch(x, y, now) == JoinScreen::Outcome::Join) send(JoinTable{...join.code()...});
//   join.setLooking(true);  join.setRefused("wrong code");
#pragma once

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

  JoinScreen(int width, int height);

  // Shown, the fields as given (the code in capitals, as the host shows it)
  void open(std::string code, std::string address);
  const std::string &code() const { return code_; }
  const std::string &address() const { return address_; }
  // Ready to join: a whole code and an address
  bool ready() const { return code_.size() == kCodeLetters && !address_.empty(); }
  bool typing() const { return keyboard_.has_value(); }

  // Looking for the table (Join pressed), or refused and why (looking no more)
  void setLooking(bool looking);
  void setRefused(std::string why);
  bool looking() const { return looking_; }

  using Key = ScratchPadd::OnScreenKeyboard::Key;
  enum class Outcome : std::uint8_t { None, Back, Join };
  Outcome press(Key key, double now);
  Outcome touch(int x, int y, double now);

  void draw(ScratchPadd::Canvas &canvas, double now);
  const std::vector<ScratchPadd::Buttons::Button> &buttons() const { return buttons_.buttons(); }
  bool pressing(double now) const;
  // Its buttons' ids (buttons()): the fields, Back and Join
  enum Id : int { IdCode = 1, IdAddress, IdBack = 100, IdJoin };

private:
  void setButtons();
  void typed(); // (after a key on the keyboard: a field done?)

  int width_, height_;
  std::string code_, address_, refused_;
  bool looking_ = false;
  int typingField_ = IdCode;
  ScratchPadd::Buttons::Panel buttons_;
  std::optional<ScratchPadd::OnScreenKeyboard> keyboard_;
};

} // namespace CosmicHex::Handheld
