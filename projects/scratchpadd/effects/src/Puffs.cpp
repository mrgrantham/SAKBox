// Puffs.cpp - a mote of dust moving on, and how a puff throws them (Puffs.hpp)
#include <ScratchPadd/Effects/Puffs.hpp>

#include <algorithm>
#include <cmath>

namespace ScratchPadd::Effects {

bool Mote::update(float seconds) {
  age += seconds;
  if (age >= life)
    return false;
  // The air slowing it, a share of its speed a second: moved as far as
  // that slowing takes it over the step (the drag's exact path, so it goes
  // as far at any frame rate), and its rise added
  velocity.y += rise * seconds;
  const float kept = std::exp(-drag * seconds);
  const float travel = drag > 0 ? (1 - kept) / drag : seconds;
  at = {at.x + velocity.x * travel, at.y + velocity.y * travel, at.z + velocity.z * travel};
  velocity = {velocity.x * kept, velocity.y * kept, velocity.z * kept};
  return true;
}

float Mote::through() const { return life > 0 ? std::clamp(age / life, 0.0f, 1.0f) : 1.0f; }

float Mote::size() const {
  const float t = through();
  const float out = 1 - (1 - t) * (1 - t); // (easing out)
  return sizeFrom + (sizeTo - sizeFrom) * out;
}

float Mote::opacity() const {
  const float t = through();
  return std::pow(1 - t, 1.5f); // (thinning quickly, a trace to the end)
}

Mote moteOf(Point at, const PuffLook &look, int i, float turn) {
  constexpr float kWholeTurn = 6.2831853f;
  const int motes = std::max(1, look.motes);
  // (evenly round, each a little off its place and speed, the same every
  // time for the same puff: no randomness to test round)
  const float wobble = 0.5f * std::sin(static_cast<float>(i) * 12.9898f + turn * 78.233f);
  const float angle =
      turn + kWholeTurn * (static_cast<float>(i) + 0.3f * wobble) / static_cast<float>(motes);
  const float speed = look.speed * (1 + 0.3f * wobble);
  Mote mote;
  mote.at = at;
  mote.velocity = {std::cos(angle) * speed, look.up * (1 - 0.4f * wobble), std::sin(angle) * speed};
  mote.life = look.life * (1 + 0.2f * wobble);
  mote.sizeFrom = look.sizeFrom;
  mote.sizeTo = look.sizeTo;
  mote.drag = look.drag;
  mote.rise = look.rise;
  return mote;
}

} // namespace ScratchPadd::Effects
