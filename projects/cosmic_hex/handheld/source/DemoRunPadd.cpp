#include "DesktopRunPadd.hpp"

#include "ScreenLayout.hpp"

#include <CosmicHex/Handheld/ButtonMenu.hpp>
#include <CosmicHex/Handheld/JoinScreen.hpp>
#include <CosmicHex/Handheld/LobbyScreen.hpp>
#include <CosmicHex/NetPlay/TableAnnouncement.hpp>
#include <ScratchPadd/OnScreenKeyboard/OnScreenKeyboard.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

namespace CosmicHex::Desktop {

namespace {
DesktopRun gAsked;
using Handheld::App::kTouchHeight;
using Handheld::App::kTouchWidth;
using Stage = Handheld::TableNews::Stage;

// The middle of a button with `id` among `buttons`
template <typename Buttons>
std::optional<std::pair<float, float>> middleOf(const Buttons &buttons, int id) {
  for (const auto &button : buttons)
    if (button.id == id)
      return std::pair{button.area.x + button.area.width / 2,
                       button.area.y + button.area.height / 2};
  return std::nullopt;
}
} // namespace

void DesktopRunPadd::ask(DesktopRun run) { gAsked = std::move(run); }

DesktopRunPadd::DesktopRunPadd(ScratchPadd::System *system) : Base(system), run_(gAsked) {
  receive<Handheld::TableNews>([this](const Handheld::TableNews &news) { news_ = news; });
  receive<Handheld::TablesNearby>(
      [this](const Handheld::TablesNearby &nearby) { nearby_ = nearby.tables; });
}

void DesktopRunPadd::starting() {
  send(Handheld::ThisRun{.name = run_.name,
                         .code = run_.demo == DesktopRun::Demo::Host ? run_.code : ""});
  if (run_.demo == DesktopRun::Demo::Host)
    planHost();
  else if (run_.demo == DesktopRun::Demo::Join)
    planJoin();
}

void DesktopRunPadd::repeat() {
  if (next_ >= steps_.size())
    return;
  const Step &step = steps_[next_];
  if (step.ready && !step.ready()) {
    readySince_.reset();
    return;
  }
  const auto now = Clock::now();
  if (!readySince_)
    readySince_ = now;
  if (std::chrono::duration<double>(now - *readySince_).count() < step.wait)
    return;
  step.act();
  ++next_;
  readySince_.reset();
}

void DesktopRunPadd::tap(float x, float y) {
  send(Handheld::TapScreen{.x = static_cast<int>(x), .y = static_cast<int>(y)});
}

void DesktopRunPadd::tapMenu(std::size_t labels, std::size_t button) {
  const Handheld::ButtonMenu menu{std::vector<std::string>(labels)};
  const auto places = menu.buttons(kTouchWidth, kTouchHeight);
  if (button < places.size())
    tap(places[button].x + places[button].width / 2, places[button].y + places[button].height / 2);
}

void DesktopRunPadd::tapJoin(int id) {
  Handheld::JoinScreen join(kTouchWidth, kTouchHeight);
  join.setNearby(nearby_);
  if (const auto at = middleOf(join.buttons(), id))
    tap(at->first, at->second);
}

std::optional<int> DesktopRunPadd::joinableRow() const {
  for (std::size_t i = 0; i < nearby_.size() && i < Handheld::JoinScreen::kRowsShown; ++i)
    if (nearby_[i].canJoin())
      return Handheld::JoinScreen::IdTable + static_cast<int>(i);
  return std::nullopt;
}

void DesktopRunPadd::tapKey(int id, std::size_t most) {
  ScratchPadd::OnScreenKeyboard keyboard({}, most, ScratchPadd::OnScreenKeyboard::Keys::WithDigits);
  keyboard.layOut(kTouchWidth, kTouchHeight);
  if (const auto at = middleOf(keyboard.keys(), id))
    tap(at->first, at->second);
}

void DesktopRunPadd::tapLobby(int id) {
  Handheld::LobbyScreen lobby(kTouchWidth, kTouchHeight);
  lobby.show(news_.lobby, true, news_.code, news_.address);
  if (const auto at = middleOf(lobby.buttons(), id))
    tap(at->first, at->second);
}

void DesktopRunPadd::type(const std::string &text, std::size_t most, double each) {
  for (const char c : text)
    steps_.push_back({.wait = each, .act = [this, c, most] {
                        tapKey(std::toupper(static_cast<unsigned char>(c)), most);
                      }});
  steps_.push_back({.wait = each * 2,
                    .act = [this, most] { tapKey(ScratchPadd::OnScreenKeyboard::KeyDone, most); }});
}

// The host: Play together, Host a game; once enough are in, three players
// (the board for three), a bot after a while for one who drops, and Start;
// then the scripted player
void DesktopRunPadd::planHost() {
  constexpr std::size_t kTitle = 5, kTogether = 3;
  using Lobby = Handheld::LobbyScreen;
  const auto enoughIn = [this] {
    return news_.stage == Stage::Lobby &&
           static_cast<int>(news_.lobby.people.size()) >= run_.people;
  };
  steps_ = {
      {.wait = run_.startAfter, .act = [this] { tapMenu(kTitle, 1); }},
      {.wait = 1.2, .act = [this] { tapMenu(kTogether, 0); }},
      {.wait = 2, .act = [this] { tapLobby(Lobby::IdPlayers); }, .ready = enoughIn},
      {.wait = 1.4, .act = [this] { tapLobby(Lobby::IdDropOut); }},
      {.wait = 2.2, .act = [this] { tapLobby(Lobby::IdStart); }},
      {.wait = 0,
       .act = [this] { send(Handheld::PlayByScript{.on = true}); },
       .ready = [this] { return news_.stage == Stage::Playing; }},
  };
}

// A joiner: Play together, Join a game; the host picked from the tables
// nearby once it's heard (or its address typed on the keyboard), the code
// typed (unless the table announces it), Join; once it plays, the scripted
// player
void DesktopRunPadd::planJoin() {
  constexpr std::size_t kTitle = 5, kTogether = 3;
  using Join = Handheld::JoinScreen;
  steps_ = {
      {.wait = run_.startAfter, .act = [this] { tapMenu(kTitle, 1); }},
      {.wait = 1.0, .act = [this] { tapMenu(kTogether, 1); }},
  };
  if (run_.address.empty())
    steps_.push_back({.wait = 1.5,
                      .act = [this] { tapJoin(joinableRow().value_or(0)); },
                      .ready = [this] { return joinableRow().has_value(); }});
  if (!NetPlay::kCodeAnnounced || !run_.address.empty()) {
    steps_.push_back({.wait = 1.0, .act = [this] { tapJoin(Join::IdCode); }});
    type(run_.code, Join::kCodeLetters, 0.3);
  }
  if (!run_.address.empty()) {
    steps_.push_back({.wait = 0.6, .act = [this] { tapJoin(Join::IdAddress); }});
    type(run_.address, Join::kLongestAddress, 0.2);
  }
  steps_.push_back({.wait = 0.8, .act = [this] { tapJoin(Join::IdJoin); }});
  steps_.push_back({.wait = 0,
                    .act = [this] { send(Handheld::PlayByScript{.on = true}); },
                    .ready = [this] { return news_.stage == Stage::Playing; }});
}

} // namespace CosmicHex::Desktop
