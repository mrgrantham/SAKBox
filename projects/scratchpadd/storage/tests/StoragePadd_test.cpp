// StoragePadd in a running system: a registered source's pieces written on
// its thread when the source rings, sources registered while it runs
// attached (and their controls shown) and let go when removed, whole files
// saved for a padd and answered, those still asked for when it stops saved
// before the system is gone, and the sources writing for themselves again
// once it stops. Built twice: with threads, and without
// (StoragePaddUnthreaded_test), where it runs on the main thread.
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/Storage/AppendFile.hpp>
#include <ScratchPadd/Storage/StoragePadd.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>
#include <spdlog/sinks/ringbuffer_sink.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
namespace Storage = ScratchPadd::Storage;

namespace {

std::string root() { return ::testing::TempDir() + "/storage"; }

std::string contentsOf(const std::string &path) {
  std::ifstream file(path);
  std::stringstream contents;
  contents << file.rdbuf();
  return contents.str();
}

// Waits up to 2 s for `done`
template <typename Done> bool eventually(Done done) {
  for (auto until = std::chrono::steady_clock::now() + 2s; std::chrono::steady_clock::now() < until;
       std::this_thread::sleep_for(5ms))
    if (done())
      return true;
  return done();
}

// StoragePadd with the app's files under the test's own folder
class TestStoragePadd : public Storage::StoragePadd {
public:
  explicit TestStoragePadd(ScratchPadd::System *system)
      : StoragePadd(system, Storage::Folders::under(root())) {}
  bool has(const std::string &control) {
    return ScratchPadd::onPaddThread(*this,
                                     [&](TestStoragePadd &p) { return p.hasControl(control); });
  }
};

Storage::SaveFile saveOf(const std::string &path, const std::string &text) {
  return {.path = path, .bytes = std::make_shared<const Storage::Bytes>(text.begin(), text.end())};
}

// Saves a file named after itself as it finishes, as a padd keeping its
// place would, and doesn't listen for the answer
class PartingPadd : public ScratchPadd::Base {
public:
  explicit PartingPadd(ScratchPadd::System *system) : Base(system) {}
  std::string name() override { return "Parting"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  bool save(const std::string &path) {
    return sendTo(addressOf("StoragePadd"), saveOf(path, paddName()));
  }
  void finishing() override { save("parting/" + paddName()); }
};
class PartingOnMainPadd : public PartingPadd {
public:
  using PartingPadd::PartingPadd;
  std::string name() override { return "PartingOnMain"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
};

// The errors logged while it lasts, by any logger
class ErrorsLogged {
public:
  ErrorsLogged() {
    sink_->set_level(spdlog::level::err);
    ScratchPadd::Logger::routeTo({sink_}, true);
  }
  ~ErrorsLogged() { ScratchPadd::Logger::routeTo({}, true); }
  ErrorsLogged(const ErrorsLogged &) = delete;
  ErrorsLogged &operator=(const ErrorsLogged &) = delete;
  std::vector<std::string> all() const { return sink_->last_formatted(); }

private:
  std::shared_ptr<spdlog::sinks::ringbuffer_sink_mt> sink_ =
      std::make_shared<spdlog::sinks::ringbuffer_sink_mt>(64);
};

// Asks StoragePadd to save files and keeps its answers
class SaverPadd : public ScratchPadd::Base {
public:
  explicit SaverPadd(ScratchPadd::System *system) : Base(system) {
    receive<Storage::FileSaved>([this](const Storage::FileSaved &saved) {
      std::lock_guard lock(mutex_);
      answers_.push_back(saved);
    });
  }
  std::string name() override { return "Saver"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  bool save(const std::string &path, const std::string &text) {
    return sendTo(addressOf("StoragePadd"), saveOf(path, text));
  }
  std::vector<Storage::FileSaved> answers() {
    std::lock_guard lock(mutex_);
    return answers_;
  }

private:
  std::mutex mutex_;
  std::vector<Storage::FileSaved> answers_;
};

template <typename... Padds> class RunningSystem {
public:
  ScratchPadd::SystemImplementation<Padds...> system;
  std::thread mainThread;
  std::atomic<bool> stopping{false};
  RunningSystem() {
    system.instantiate();
    mainThread = std::thread([this] { system.start(); });
    system.waitForStart();
  }
  ~RunningSystem() { stop(); }
  void stop() {
    if (mainThread.joinable()) {
      system.stop();
      stopping = true;
      mainThread.join();
    }
  }
  template <typename Padd> Padd &padd() {
    return *std::get<std::unique_ptr<Padd>>(system.workers());
  }
};

std::unique_ptr<Storage::AppendFile> openLog(const std::string &name, unsigned writeEvery) {
  std::string error;
  auto file = Storage::AppendFile::open(root() + "/logs/" + name + ".log",
                                        {.name = name, .writeEvery = writeEvery}, error);
  EXPECT_TRUE(file) << error;
  return file;
}

} // namespace

// A source registered before it starts (the log, made in main) is written
// by it when the source rings; its tab shows where and a batch control
TEST(StoragePaddTest, WritesARegisteredSourceWhenRung) {
  auto log = openLog("log", 2);
  Storage::sources().add(log.get());
  {
    RunningSystem<TestStoragePadd> running;
    EXPECT_TRUE(running.padd<TestStoragePadd>().has("log"));
    EXPECT_TRUE(running.padd<TestStoragePadd>().has("log batch"));
    log->add("one\n");
    EXPECT_EQ(contentsOf(log->path()), "");
    log->add("two\n"); // rings it
    EXPECT_TRUE(eventually([&] { return contentsOf(log->path()) == "one\ntwo\n"; }));
    running.stop();
    log->add("after\n");
    log->add("stopped\n"); // its own batch again
    EXPECT_EQ(contentsOf(log->path()), "one\ntwo\nafter\nstopped\n");
  }
  Storage::sources().remove(log.get());
}

// A source registered while it runs is attached (and shown); removed, it's
// let go (and its controls go)
TEST(StoragePaddTest, AttachesSourcesAsTheyCome) {
  RunningSystem<TestStoragePadd> running;
  auto &padd = running.padd<TestStoragePadd>();
  auto recording = openLog("replay", 1);
  Storage::sources().add(recording.get());
  EXPECT_TRUE(eventually([&] { return padd.has("replay"); }));
  EXPECT_TRUE(padd.has("replay writes"));
  recording->add("frame 1\n");
  EXPECT_TRUE(eventually([&] { return contentsOf(recording->path()) == "frame 1\n"; }));
  Storage::sources().remove(recording.get());
  EXPECT_TRUE(eventually([&] { return !padd.has("replay"); }));
  recording.reset();                   // (gone, and the padd doesn't touch it)
  std::this_thread::sleep_for(1100ms); // a repeat() passes
}

// A padd's file saved whole under the app's folder, and answered; a path
// out of the folder refused
TEST(StoragePaddTest, SavesFilesForAPadd) {
  RunningSystem<TestStoragePadd, SaverPadd> running;
  auto &saver = running.padd<SaverPadd>();
  saver.save("saves/slot1.bin", "level 3");
  saver.save("../outside.bin", "no");
  ASSERT_TRUE(eventually([&] { return saver.answers().size() == 2; }));
  const auto answers = saver.answers();
  EXPECT_EQ(answers[0].path, "saves/slot1.bin");
  EXPECT_TRUE(answers[0].ok) << answers[0].error;
  EXPECT_EQ(contentsOf(root() + "/saves/slot1.bin"), "level 3");
  EXPECT_FALSE(answers[1].ok);
  EXPECT_FALSE(answers[1].error.empty());
  EXPECT_FALSE(std::filesystem::exists(root() + "/../outside.bin"));
}

// The saves still waiting when it stops (here all of them: it's held up
// until then) are all written before the system is gone
TEST(StoragePaddTest, SavesWhatWasAskedForBeforeItStopped) {
  std::filesystem::remove_all(root() + "/waiting");
  RunningSystem<TestStoragePadd, SaverPadd> running;
  auto &storage = running.padd<TestStoragePadd>();
  std::promise<void> held;
  ScratchPadd::PaddTestAccess::push(storage, [&] {
    held.set_value();
    while (ScratchPadd::kHasThreads ? storage.isRunning() : !running.stopping.load())
      std::this_thread::sleep_for(1ms);
  });
  held.get_future().wait();
  constexpr int kSaves = 50;
  for (int i = 0; i < kSaves; ++i)
    running.padd<SaverPadd>().save("waiting/" + std::to_string(i), "save " + std::to_string(i));
  running.stop();
  int saved = 0;
  for (int i = 0; i < kSaves; ++i)
    saved += contentsOf(root() + "/waiting/" + std::to_string(i)) == "save " + std::to_string(i);
  EXPECT_EQ(saved, kSaves);
}

// So are those the other padds ask for as they finish, whichever thread they
// run on and wherever StoragePadd is in the list
template <typename... Padds> void savesWhatIsAskedForAtTheEnd() {
  std::filesystem::remove_all(root() + "/parting");
  RunningSystem<Padds...>().stop();
  EXPECT_EQ(contentsOf(root() + "/parting/Parting"), "Parting");
  EXPECT_EQ(contentsOf(root() + "/parting/PartingOnMain"), "PartingOnMain");
}
TEST(StoragePaddTest, SavesWhatPaddsAskForAsTheyFinish) {
  savesWhatIsAskedForAtTheEnd<TestStoragePadd, PartingPadd, PartingOnMainPadd>();
  savesWhatIsAskedForAtTheEnd<PartingPadd, PartingOnMainPadd, TestStoragePadd>();
}

// A padd that doesn't listen for the answer isn't an error; a save asked for
// once StoragePadd is gone is one, said and refused
TEST(StoragePaddTest, LogsOnlyTheSaveThatCameTooLate) {
  std::filesystem::remove_all(root() + "/quiet");
  const ErrorsLogged errors;
  RunningSystem<TestStoragePadd, PartingPadd> running;
  auto &quiet = running.padd<PartingPadd>();
  EXPECT_TRUE(quiet.save("quiet/early"));
  running.stop();
  EXPECT_EQ(contentsOf(root() + "/quiet/early"), "Parting");
  EXPECT_TRUE(errors.all().empty()) << errors.all().front();
  EXPECT_FALSE(quiet.save("quiet/late"));
  EXPECT_FALSE(std::filesystem::exists(root() + "/quiet/late"));
  ASSERT_EQ(errors.all().size(), 1u);
  EXPECT_NE(errors.all().front().find("SaveFile"), std::string::npos) << errors.all().front();
  EXPECT_NE(errors.all().front().find("StoragePadd has stopped"), std::string::npos)
      << errors.all().front();
}
