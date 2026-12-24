// BannerQueue.hpp - the banners waiting their turn, in order: for the
// stage (a show over the board has it, or the dice are out), or for the
// banner before to have gone and a moment after it (kSecondsBetweenBanners:
// one idea at a time, each given its beat). Each says what comes in after
// its words (the trade screen down the touch panel, or your turn's figure on
// the instrument) and whether it asks your choice of a resource. GameShows
// plays the banner itself and says when the stage is taken.
//
//   if (banner.moving(now) || stageTaken || queue.waits(now)) queue.push(...);
//   queue.busyUntil(bannerGone);                  // the banner sweeping, till when
//   if (auto next = queue.next(now, stageTaken))  // the next, once its turn has come
//     banner.start(now, next->title, ...);
#pragma once

#include <ScratchPadd/Scene/Types.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace CosmicHex::Handheld {

class BannerQueue {
public:
  // The gap between one banner gone and the next waiting coming in (the
  // game's seconds): a beat to see the first has ended
  static constexpr double kSecondsBetweenBanners = 0.3;

  // What comes in after a banner's words: nothing, the trade screen down
  // the touch panel (an offer to you: TradeArrival), or your turn's figure
  // on the instrument (its sound)
  enum class AfterWords : std::uint8_t { Nothing, Trade, YourTurn };

  struct Waiting {
    std::string title, note;
    ScratchPadd::Scene::Colour colour;
    AfterWords after = AfterWords::Nothing;
    bool forChoice = false; // (gone once the choice is made)
  };

  bool empty() const { return waiting_.empty(); }
  // Whether a banner coming now must wait: others are ahead of it, or the
  // gap after the last hasn't passed
  bool waits(double now) const { return now < freeAt_ || !waiting_.empty(); }
  bool holdsAChoice() const { return std::ranges::any_of(waiting_, &Waiting::forChoice); }
  void push(Waiting banner) { waiting_.push_back(std::move(banner)); }
  // The offers' banners waiting taken out (a new one replaces them): how
  // many there were
  int dropOffers() {
    return static_cast<int>(std::erase_if(
        waiting_, [](const Waiting &waiting) { return waiting.after == AfterWords::Trade; }));
  }
  void dropChoices() {
    std::erase_if(waiting_, [](const Waiting &waiting) { return waiting.forChoice; });
  }
  // The banner showing gone at `gone`: the next not before the gap after it
  void busyUntil(double gone) { freeAt_ = gone + kSecondsBetweenBanners; }
  // B or a choice made the banner go: the next after the gap from now
  void hurried(double now) { freeAt_ = std::min(freeAt_, now + kSecondsBetweenBanners); }
  // The next, taken from the queue, if its turn has come: the stage free
  // and the gap passed
  std::optional<Waiting> next(double now, bool stageTaken) {
    if (waiting_.empty() || stageTaken || now < freeAt_)
      return std::nullopt;
    Waiting front = waiting_.front();
    waiting_.erase(waiting_.begin());
    return front;
  }
  void clear() {
    waiting_.clear();
    freeAt_ = -1e9;
  }

private:
  std::vector<Waiting> waiting_;
  double freeAt_ = -1e9; // (the game's clock: the last banner gone, and the gap after)
};

} // namespace CosmicHex::Handheld
