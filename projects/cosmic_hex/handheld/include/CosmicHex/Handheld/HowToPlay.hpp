// HowToPlay.hpp - How to play, from the title (the polish review's: nothing
// told a new player the goal or how points are made): a few short pages on
// the touch panel, each a heading and a few lines, each line beside a
// picture drawn from the game's own pieces (the map's stations, colonies,
// ships and blockade: BoardPicture's look), tile faces, number chips, the
// board's button icons and the cards (CardFace, CardSprites), so it needs
// no pictures of its own:
//
//   The goal          ships out, stations, colonies, the points to win
//   Points            stations, colonies, titles, badges, Charters
//   A turn            roll and the pay, trading
//   A turn, then      building, a card, the turn's end
//   Finds             what a hidden tile in deep space can hold
//   The blockade      a 7 or an Enforcer, its planet's pay, the steal
//
// Its numbers are the game's (Settings: the setup's board and players).
// Left and right page through it, as do touches on the page's left and
// right halves, A and Next go on (Done on the last page back to the title),
// the foot's < goes back a page; B and Back return to the title.
//
//   HowToPlay how(256, 192);
//   how.open(settings);
//   if (how.press(HowToPlay::Key::Back) == HowToPlay::Outcome::Back) toTheTitle();
//   how.draw(canvas);
#pragma once

#include <CosmicHex/Handheld/ChoiceScreens.hpp>
#include <CosmicHex/Handheld/TextMeasure.hpp>
#include <CosmicHex/Rules.hpp>

#include <ScratchPadd/Canvas/Canvas.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

class HowToPlay {
public:
  // A line's picture: one of the map's pieces, a tile's face (Art::Face),
  // a button's icon (Art::Icon), a card (Art::Card) or a number chip, by
  // its number; a face may have a piece over it (the blockade on its planet)
  enum class Piece : std::uint8_t { Station, Colony, Ship, Blockade };
  struct Picture {
    enum class Kind : std::uint8_t { None, Piece, Face, Icon, Card, Chip };
    Kind kind = Kind::None;
    int which = 0;
    std::optional<Piece> over;
  };
  struct Line {
    Picture picture;
    std::string words;
    bool stands = false; // (the goal itself: in the moments' amber)
  };
  struct Page {
    std::string title;
    std::vector<Line> lines;
  };
  // The pages, with the game's numbers
  static std::vector<Page> pagesFor(const Settings &settings);

  // A page laid out on a screen `width` x `height` (a DS's pixels in
  // proportion) in a font: its heading's middle; each line's picture (a
  // square `picture` a side) and its words wrapped beside it, from under
  // the heading down to above the foot's buttons, the pictures smaller
  // where a page needs the room
  struct Row {
    ChoiceScreens::Box picture;
    float wordsLeft = 0, wordsTop = 0;
    std::vector<std::string> words;
  };
  struct Layout {
    float titleMiddle = 0, titleScale = 1;
    float picture = 0, lineHeight = 0, lineGap = 0;
    std::vector<Row> rows;
    float bottom = 0; // (the last row's)
  };
  static Layout layOut(const Page &page, int width, int height, TextMeasure measure = {});

  HowToPlay(int width, int height);
  // Shown from its first page, with `settings`' numbers
  void open(const Settings &settings);
  int page() const { return page_; }
  int pages() const { return static_cast<int>(pages_.size()); }
  const Page &shown() const { return pages_[static_cast<std::size_t>(page_)]; }

  enum class Key : std::uint8_t { Up, Down, Left, Right, Confirm, Back };
  enum class Outcome : std::uint8_t { None, Back };
  Outcome press(Key key);
  Outcome touch(int x, int y);

  // The page shown (its pictures drawn as it's first shown), laid out in
  // the font it's drawn in (the platform's, or a test's)
  void draw(ScratchPadd::Canvas &canvas, TextMeasure measure = {});

private:
  enum Id : int { IdBack = 1, IdPrevious, IdNext };
  Outcome next();
  void drawPicture(ScratchPadd::Canvas &canvas, const Picture &picture,
                   const ChoiceScreens::Box &box, std::size_t row);

  int width_, height_;
  std::vector<Page> pages_;
  int page_ = 0;
  // The page's pictures (faces, icons, chips, cards), drawn for the page
  // shown and its size: on a DS a few kilobytes, let go as the page turns
  std::vector<std::vector<ScratchPadd::Canvas::Colour>> pictures_;
  int picturesFor_ = -1, picturesSize_ = 0;
  CardSprites cards_{1};
};

} // namespace CosmicHex::Handheld
