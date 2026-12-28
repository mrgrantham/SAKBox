// scripted_play - whole games of Cosmic Hex played through the handheld
// app's own shows and touch panel, the people by the scripted player
// (ScriptedGame), over many seeds: a table of every show by how it ended,
// and each one cut short or skipped without the player asking, with what
// the game was doing when it started; and the sounds each game played (as
// the app plays them, logged), each out of line with its show listed
// (soundsOutOfLine: none in a good run).
//
//   bazel run //projects/cosmic_hex/handheld:scripted_play -- GAMES [FIRST_SEED] [options]
//     --watch       four bots, watched (no player)
//     --people N    N people passing the console round (pass-and-play), the
//                   rest bots: each pass counted, and every state the
//                   screens got checked for another's cards (none in a
//                   good run)
//     --quick       Animations Quick       --off   Animations Off
//     --quick-bots  Bots Quick (the bots' turns quicker)
//     --quieter-bots the bots' shows quieter
//     --ds          a DS's slower frames (20 a second)
//     --impatient   B pressed now and then while something animates
//     --buttons     the player's moves by the buttons alone (no taps): each
//                   game's taps and stalls shown, both none in a good run
// Every pace: each choice that opened on the touch panel while a show it
// follows still played (choicesBeforeTheirShows), none in a good run.
//     --short       short games: a home exhausted at 4 points, the win at 8
//     --quiet       the table only
//     --shows       every show of every game, not only those cut short (to
//                   study a seed: GAMES 1, FIRST_SEED the seed)
//     --listen OUT.wav  the first game's sounds and music as a DS plays them
//                   (its AudioPadd's player, its channels a recording, mixed
//                   down: RecordingChannels), to OUT.wav, to hear the mix
//     --for SECONDS a game stopped there (with --listen: a render that long)
// It exits 1 if a game didn't end by the win (unless --for stopped it): the
// scripted player builds and trades well enough that every game ends.
#include <AudioPadd/HardwareChannelsPlayer.hpp>
#include <AudioPadd/RecordingChannels.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/ScriptedGame.hpp>
#include <ScratchPadd/Audio/WavReader.hpp>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <optional>
#include <string>

namespace {

using CosmicHex::Handheld::ScriptedGame;
using CosmicHex::Handheld::ScriptedGameSettings;
using CosmicHex::Handheld::ShowLog;
using CosmicHex::Handheld::SoundMoment;
using ScratchPadd::Audio::HardwareChannelsPlayer;

// A game heard as a DS's AudioPadd would play it, on its own clock (the
// game's): the game's sounds loaded, each sound and tune played, the voices
// ended as the game goes on, the channels recorded and mixed down
class Listener {
public:
  static constexpr std::uint32_t kRate = 32768; // (the DS's mixer's)

  explicit Listener(ScriptedGame &game) : game_(game) {
    channels_.setClock([this] { return game_.seconds(); });
    for (const CosmicHex::Handheld::GameSoundSamples::Rendered &sound :
         CosmicHex::Handheld::GameSoundSamples::all())
      player_.load(ScratchPadd::Audio::LoadSoundImaAdpcm{
          .name = std::string(sound.name), .bytes = sound.bytes, .rate = sound.rate});
    game.listen(
        [this](const ScratchPadd::Audio::PlaySound &play) { player_.play(play, {}, now()); },
        [this](const std::optional<ScratchPadd::Audio::PlayMidiSequence> &play) {
          if (play)
            player_.play(*play, {}, now());
          else
            player_.stopMusic();
        },
        [this](const ScratchPadd::Audio::StopTagged &stop) {
          player_.stopTagged(stop.tag, now());
        });
  }
  // Each frame: the music's notes due, the voices ended
  void frame() { player_.update(now()); }
  bool write(const std::string &path) const {
    const std::vector<std::uint8_t> wav =
        ScratchPadd::Audio::Wav::write16(channels_.mixDown(kRate, game_.seconds()), kRate, 2);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(wav.data()), static_cast<std::streamsize>(wav.size()));
    return static_cast<bool>(out);
  }

private:
  HardwareChannelsPlayer::Clock::time_point now() const {
    return HardwareChannelsPlayer::Clock::time_point{} +
           std::chrono::duration_cast<HardwareChannelsPlayer::Clock::duration>(
               std::chrono::duration<double>(game_.seconds()));
  }

  ScriptedGame &game_;
  ScratchPadd::Audio::RecordingChannels channels_;
  HardwareChannelsPlayer player_{channels_, {}};
};

} // namespace

int main(int argc, char **argv) {
  // (heard as a DS plays it: its sounds, the folder's too)
  CosmicHex::Handheld::GameSoundSamples::use(CosmicHex::Handheld::GameSoundSamples::Packs::kDs);
  int games = 10;
  std::uint64_t first = 1;
  ScriptedGameSettings settings;
  bool quiet = false, trace = false, everyShow = false;
  bool stopAt = false; // (--for: a game stopped there, not a failure)
  std::string listenTo;
  int numbers = 0;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--watch")
      settings.people = 0;
    else if (arg == "--people" && i + 1 < argc)
      settings.people = static_cast<int>(std::strtol(argv[++i], nullptr, 10));
    else if (arg == "--quick")
      settings.animations = CosmicHex::Handheld::Animations::Quick;
    else if (arg == "--off")
      settings.animations = CosmicHex::Handheld::Animations::Off;
    else if (arg == "--quick-bots")
      settings.bots = CosmicHex::Handheld::Bots::Quick;
    else if (arg == "--quieter-bots")
      settings.quieterBots = true;
    else if (arg == "--buttons")
      settings.buttonsOnly = true;
    else if (arg == "--impatient")
      settings.impatience = 10;
    else if (arg == "--ds")
      settings.frameSeconds = 1.0 / 20;
    else if (arg == "--short") {
      settings.winPoints = 8;
      settings.exhaustHomesAt = 4;
    } else if (arg == "--quiet")
      quiet = true;
    else if (arg == "--shows")
      everyShow = true;
    else if (arg == "--trace")
      trace = true;
    else if (arg == "--listen" && i + 1 < argc)
      listenTo = argv[++i];
    else if (arg == "--for" && i + 1 < argc) {
      settings.mostSeconds = std::strtod(argv[++i], nullptr);
      stopAt = true;
    } else if (numbers++ == 0)
      games = static_cast<int>(std::strtol(argv[i], nullptr, 10));
    else
      first = std::strtoull(argv[i], nullptr, 10);
  }
  ShowLog all(false);
  std::size_t shows = 0, cut = 0, finished = 0;
  int taps = 0, stalls = 0, passes = 0;
  std::size_t secrets = 0;
  std::size_t earlyChoices = 0;
  std::size_t sounds = 0, heldBack = 0, outOfLine = 0;
  std::array<std::size_t, CosmicHex::Handheld::kSoundMoments> eachSound{};
  // (each game's own log; the counts summed into one table)
  std::array<std::array<std::size_t, 8>, CosmicHex::Handheld::kShowKinds> counts{};
  for (int g = 0; g < games; ++g) {
    settings.seed = first + static_cast<std::uint64_t>(g);
    ScriptedGame game(settings);
    // (--listen: the first game heard)
    std::optional<Listener> listener;
    if (!listenTo.empty() && g == 0)
      listener.emplace(game);
    // (--trace: each of the player's inputs, as the screen stood)
    int inputs = 0;
    if (listener)
      game.onFrame([&listener](ScriptedGame &) { listener->frame(); });
    else if (trace)
      game.onFrame([&inputs](ScriptedGame &g) {
        static double lastLook = 0;
        const bool periodic = g.seconds() - lastLook > 200;
        if ((g.inputs() == inputs && !periodic) || !g.shows().latest())
          return;
        lastLook = g.seconds();
        inputs = g.inputs();
        const auto &state = g.shows().latest()->state;
        std::string moves;
        for (const CosmicHex::Action &move : g.shows().latest()->moves)
          moves += std::to_string(static_cast<int>(move.kind)) + " ";
        std::fprintf(stderr,
                     "%8.2fs input %d: round %d turn %d phase %d mode %d yours %d '%s' %s\n",
                     g.seconds(), inputs, state.round, state.turn, static_cast<int>(state.phase),
                     static_cast<int>(g.screen().mode()), g.shows().latest()->yourMove ? 1 : 0,
                     g.screen().message().c_str(), moves.c_str());
        std::fprintf(stderr,
                     "          held %d pieces %d playing %d; table: phase %d turn %d person %d "
                     "held %d moves %zu\n",
                     g.shows().holding() ? 1 : 0, g.shows().piecesMoving() ? 1 : 0,
                     g.shows().showsPlaying() ? 1 : 0, static_cast<int>(g.table().state().phase),
                     g.table().state().turn, g.table().waitingForPerson() ? 1 : 0,
                     g.tableHeld() ? 1 : 0, g.table().played().size());
      });
    game.run();
    if (listener && !listener->write(listenTo))
      std::fprintf(stderr, "couldn't write %s\n", listenTo.c_str());
    else if (listener)
      std::fprintf(stderr, "heard: %.0f s of the game in %s\n", game.seconds(), listenTo.c_str());
    finished += game.table().over() ? 1 : 0;
    for (const ShowLog::Entry &entry : game.log().entries()) {
      ++shows;
      ++counts[static_cast<std::size_t>(entry.kind)][static_cast<std::size_t>(entry.cut())];
      const bool unasked = entry.cut() != ShowLog::Cut::None && !ShowLog::asked(entry.cut());
      cut += unasked ? 1 : 0;
      if ((unasked || everyShow) && !quiet)
        std::printf(
            "seed %llu %8.2fs %-12s %-15s late %.2fs seen %.2f/%.2fs under %s | %s\n",
            static_cast<unsigned long long>(settings.seed), entry.startedAt,
            std::string(CosmicHex::Handheld::nameOf(entry.kind)).c_str(),
            std::string(ShowLog::nameOf(entry.cut())).c_str(), entry.lateBy, entry.seenSeconds,
            entry.movingSeconds,
            entry.covered ? std::string(CosmicHex::Handheld::nameOf(entry.coveredBy)).c_str() : "-",
            entry.note.c_str());
    }
    taps += game.taps();
    stalls += game.stalls();
    passes += game.passes();
    for (const std::string &line : game.secretsShown()) {
      ++secrets;
      if (!quiet)
        std::printf("seed %llu secret shown: %s\n", static_cast<unsigned long long>(settings.seed),
                    line.c_str());
    }
    for (const std::string &line : game.choicesBeforeTheirShows()) {
      ++earlyChoices;
      if (!quiet)
        std::printf("seed %llu %s\n", static_cast<unsigned long long>(settings.seed), line.c_str());
    }
    // (the sounds: each in line with its show, give or take two frames)
    for (std::size_t m = 0; m < eachSound.size(); ++m) {
      const auto moment = static_cast<SoundMoment>(m);
      eachSound[m] += game.sounds().count(moment);
      heldBack += game.sounds().heldBack(moment);
    }
    sounds += game.sounds().entries().size();
    for (const std::string &line : CosmicHex::Handheld::soundsOutOfLine(
             game.log(), game.sounds(), 2 * settings.frameSeconds)) {
      ++outOfLine;
      if (!quiet)
        std::printf("seed %llu %s\n", static_cast<unsigned long long>(settings.seed), line.c_str());
    }
    std::fprintf(stderr, "game %d (seed %llu): %s after %.0f s, %d inputs (%d taps), %d stalls\n",
                 g + 1, static_cast<unsigned long long>(settings.seed),
                 game.table().over() ? "over" : "unfinished", game.seconds(), game.inputs(),
                 game.taps(), game.stalls());
  }
  std::printf("\n%d games (%zu finished), %zu shows, %zu cut short or skipped unasked\n", games,
              finished, shows, cut);
  std::printf("the player: %d taps, %d stalls, %zu choices before their shows\n", taps, stalls,
              earlyChoices);
  std::printf("sounds: %zu played, %zu held back, %zu out of line with their shows\n", sounds,
              heldBack, outOfLine);
  std::printf("pass-and-play: %d people, %d passes, %zu secrets shown\n", settings.people, passes,
              secrets);
  for (std::size_t m = 0; m < eachSound.size(); ++m)
    std::printf("  %-12s %zu\n",
                std::string(CosmicHex::Handheld::nameOf(static_cast<SoundMoment>(m))).c_str(),
                eachSound[m]);
  std::printf("%-14s", "show");
  for (std::size_t c = 0; c < 8; ++c)
    std::printf("%15s", std::string(ShowLog::nameOf(static_cast<ShowLog::Cut>(c))).c_str());
  std::printf("\n");
  for (std::size_t k = 0; k < counts.size(); ++k) {
    std::printf("%-14s", std::string(CosmicHex::Handheld::nameOf(
                                         static_cast<CosmicHex::Handheld::ShowKind>(k)))
                             .c_str());
    for (const std::size_t n : counts[k])
      std::printf("%15zu", n);
    std::printf("\n");
  }
  return finished == static_cast<std::size_t>(games) || stopAt ? 0 : 1;
}
