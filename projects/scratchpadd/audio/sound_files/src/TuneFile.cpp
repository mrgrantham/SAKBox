#include <ScratchPadd/Audio/SoundFiles/TuneFile.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>
#include <utility>

namespace ScratchPadd::Audio::SoundFiles {

namespace {

// Bytes read in order, never past their end: once some weren't there,
// `short_` says so and what's read is 0
class Bytes {
public:
  explicit Bytes(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
  bool done() const { return at_ >= bytes_.size(); }
  bool ranOut() const { return short_; }
  std::size_t left() const { return bytes_.size() - at_; }
  std::uint8_t next() {
    if (done()) {
      short_ = true;
      return 0;
    }
    return bytes_[at_++];
  }
  // (MIDI's own are the highest byte first)
  std::uint32_t number(int bytes) {
    std::uint32_t value = 0;
    for (int i = 0; i < bytes; ++i)
      value = (value << 8) | next();
    return value;
  }
  // Seven bits a byte, all but the last with their top bit set, four at most
  std::uint32_t varying() {
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      const std::uint8_t byte = next();
      value = (value << 7) | (byte & 0x7F);
      if (byte < 0x80)
        return value;
    }
    short_ = true; // (longer than one may be)
    return 0;
  }
  std::span<const std::uint8_t> take(std::size_t count) {
    if (count > left()) {
      short_ = true;
      count = left();
    }
    const auto taken = bytes_.subspan(at_, count);
    at_ += count;
    return taken;
  }
  std::uint8_t peek() const { return done() ? 0 : bytes_[at_]; }

private:
  std::span<const std::uint8_t> bytes_;
  std::size_t at_ = 0;
  bool short_ = false;
};

// Times in the file's own ticks, its beats divided
struct Read {
  struct Event {
    std::uint64_t tick;
    MidiEvent event;
  };
  struct Tempo {
    std::uint64_t tick;
    std::uint32_t microsecondsPerBeat;
  };
  std::vector<Event> events;
  std::vector<Tempo> tempos;
  std::uint64_t end = 0;
};

// One track's events into `read`; false if the bytes make no sense
bool readTrack(Bytes track, Read &read) {
  std::uint64_t tick = 0;
  std::uint8_t running = 0; // (the last note's or controller's status)
  while (!track.done()) {
    tick += track.varying();
    // (a status left out is the one before's)
    const std::uint8_t status = track.peek() >= 0x80 ? track.next() : running;
    if (track.ranOut() || status < 0x80)
      return false;
    if (status == 0xFF) { // (about the piece: only its tempo and the track's end matter)
      const std::uint8_t kind = track.next();
      Bytes about(track.take(track.varying()));
      if (kind == 0x51 && about.left() == 3)
        read.tempos.push_back({.tick = tick, .microsecondsPerBeat = about.number(3)});
      if (track.ranOut())
        return false;
      if (kind == 0x2F)
        break;
    } else if (status == 0xF0 || status == 0xF7) { // (one instrument's own)
      track.take(track.varying());
    } else if (status > 0xF0) {
      return false;
    } else {
      running = status;
      const std::uint8_t kind = status & 0xF0;
      const bool two = kind != MidiEvent::ProgramChange && kind != MidiEvent::ChannelPressure;
      const std::uint8_t first = track.next(), second = two ? track.next() : std::uint8_t{0};
      if (first >= 0x80 || second >= 0x80)
        return false;
      // (how hard a key's held down: neither instrument listens to it)
      if (kind != MidiEvent::KeyPressure && kind != MidiEvent::ChannelPressure)
        read.events.push_back(
            {.tick = tick, .event = {.status = status, .data1 = first, .data2 = second}});
    }
    if (track.ranOut())
      return false;
  }
  read.end = std::max(read.end, tick);
  return true;
}

// Ticks to seconds, asked in order, the tempo changing on the way
class Clock {
public:
  Clock(std::vector<Read::Tempo> tempos, std::uint32_t ticksPerBeat)
      : tempos_(std::move(tempos)), ticksPerBeat_(ticksPerBeat) {
    std::ranges::stable_sort(tempos_, {}, &Read::Tempo::tick);
  }
  double secondsAt(std::uint64_t tick) {
    for (; next_ < tempos_.size() && tempos_[next_].tick <= tick; ++next_) {
      from_ = from_ + lasting(tempos_[next_].tick - fromTick_);
      fromTick_ = tempos_[next_].tick;
      beat_ = tempos_[next_].microsecondsPerBeat;
    }
    return from_ + lasting(tick - fromTick_);
  }

private:
  double lasting(std::uint64_t ticks) const {
    return static_cast<double>(ticks) * beat_ / 1e6 / ticksPerBeat_;
  }
  std::vector<Read::Tempo> tempos_;
  std::uint32_t ticksPerBeat_;
  std::size_t next_ = 0;
  std::uint64_t fromTick_ = 0;
  double from_ = 0;
  std::uint32_t beat_ = 500000; // (120 a minute, unless the file says)
};

} // namespace

std::optional<Tune> readTune(std::span<const std::uint8_t> file, std::uint32_t ticksPerSecond,
                             double mostSeconds, std::string &problem) {
  const auto no = [&](std::string why) {
    problem = std::move(why);
    return std::nullopt;
  };
  constexpr std::string_view kHeader = "MThd", kTrack = "MTrk";
  const auto named = [](std::span<const std::uint8_t> name, std::string_view word) {
    return std::equal(name.begin(), name.end(), word.begin(), word.end(),
                      [](std::uint8_t a, char b) { return a == static_cast<std::uint8_t>(b); });
  };
  Bytes bytes(file);
  if (!named(bytes.take(4), kHeader))
    return no("isn't a MIDI file: export the tune as one (.mid)");
  Bytes header(bytes.take(bytes.number(4)));
  const std::uint32_t kind = header.number(2), tracks = header.number(2),
                      division = header.number(2);
  if (header.ranOut() || bytes.ranOut())
    return no("was cut short, in its first few bytes: export or copy it again");
  if (kind > 1)
    return no(
        "holds several tunes one after another (MIDI format 2): export one, as format 0 or 1");
  if (division == 0 || division >= 0x8000)
    return no("is timed in frames of film, not beats: export it with ticks to a beat");
  Read read;
  std::uint32_t found = 0;
  while (!bytes.done() && found < tracks) {
    const auto name = bytes.take(4);
    const std::uint32_t length = bytes.number(4);
    if (bytes.ranOut() || length > bytes.left())
      return no("was cut short, in track " + std::to_string(found + 1) + " of " +
                std::to_string(tracks) + ": export or copy it again");
    const Bytes track(bytes.take(length));
    if (!named(name, kTrack))
      continue; // (another program's own)
    ++found;
    if (!readTrack(track, read))
      return no("can't be read: track " + std::to_string(found) +
                " is damaged. Export or copy it again");
  }
  if (found < tracks)
    return no("was cut short: it says it has " + std::to_string(tracks) + " tracks, and has " +
              std::to_string(found) + ". Export or copy it again");
  if (std::ranges::none_of(read.events,
                           [](const Read::Event &one) { return startsNote(one.event); }))
    return no("has no notes");

  std::ranges::stable_sort(read.events, {}, &Read::Event::tick);
  Clock clock(std::move(read.tempos), division);
  Tune tune;
  tune.events.reserve(read.events.size());
  // (each time checked before it's made a whole number: a file can ask for years)
  const auto tooLong = [&](double seconds) {
    char length[32]; // (in tenths, a part of one counted: over the limit reads as over)
    std::snprintf(length, sizeof length, "%.1f", std::ceil(std::min(seconds, 1e9) / 6) / 10);
    return no("is " + std::string(length) + " minutes long, and a tune can be " +
              std::to_string(static_cast<int>(mostSeconds / 60)) + " at most");
  };
  const auto ticksAt = [&](double seconds) {
    return static_cast<std::uint32_t>(std::llround(seconds * ticksPerSecond));
  };
  for (const Read::Event &one : read.events) {
    const double seconds = clock.secondsAt(one.tick);
    if (seconds > mostSeconds)
      return tooLong(seconds);
    tune.events.push_back({.frame = ticksAt(seconds), .event = one.event});
  }
  const double end = clock.secondsAt(std::max(read.end, read.events.back().tick));
  if (end > mostSeconds)
    return tooLong(end);
  tune.length = std::max(ticksAt(end), tune.events.back().frame + 1);
  return tune;
}

bool startsNote(const MidiEvent &event) {
  return event.kind() == MidiEvent::NoteOn && event.data2 > 0;
}

std::vector<MidiSequence::Timed> startsOf(const Tune &tune) {
  std::vector<MidiSequence::Timed> starts;
  std::ranges::copy_if(tune.events, std::back_inserter(starts),
                       [](const MidiSequence::Timed &one) { return startsNote(one.event); });
  return starts;
}

namespace {

// How many of a note's starts still ring at `now`: its last, if there's been
// one, and in a loop those of the times round before
int stillRinging(std::uint32_t start, std::uint32_t now, std::uint32_t ringTicks,
                 std::uint32_t length, bool loops) {
  if (start > now && !loops)
    return 0;
  const std::uint64_t ago = start <= now ? now - start : std::uint64_t{now} + length - start;
  if (ago >= ringTicks)
    return 0;
  return loops ? 1 + static_cast<int>((ringTicks - 1 - ago) / length) : 1;
}

} // namespace

Crowd mostRinging(const Tune &tune, std::uint32_t ringTicks, bool loops) {
  const std::vector<MidiSequence::Timed> starts = startsOf(tune);
  Crowd most;
  for (std::size_t last = 0; last < starts.size(); ++last) {
    const std::uint32_t now = starts[last].frame;
    int ringing = 0;
    for (const MidiSequence::Timed &one : starts)
      ringing += stillRinging(one.frame, now, ringTicks, tune.length, loops);
    if (ringing > most.notes)
      most = {.notes = ringing, .at = now};
  }
  return most;
}

Crowd mostHeld(const Tune &tune) {
  std::vector<std::pair<int, int>> held; // (each channel and key)
  Crowd most;
  for (const MidiSequence::Timed &one : tune.events) {
    const std::pair<int, int> key{one.event.channel(), one.event.data1};
    if (startsNote(one.event)) {
      held.push_back(key);
      if (static_cast<int>(held.size()) > most.notes)
        most = {.notes = static_cast<int>(held.size()), .at = one.frame};
    } else if (one.event.kind() == MidiEvent::NoteOff || one.event.kind() == MidiEvent::NoteOn) {
      if (const auto found = std::ranges::find(held, key); found != held.end())
        held.erase(found);
    }
  }
  return most;
}

} // namespace ScratchPadd::Audio::SoundFiles
