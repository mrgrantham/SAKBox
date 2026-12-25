// RunningSystems.hpp - for tests of messages between devices on localhost:
// a ScratchPadd system running on a thread of its own (each as on its own
// device; one NetworkPadd runs the network for them all, as services are
// registered process-wide), a wait for something to come true, and a port
// free to listen on.
//
//   ScratchPadd::Testing::Running<NetworkPadd, MyBridge, MyPadd> host;
//   ASSERT_TRUE(ScratchPadd::Testing::eventually([&] { return ...; }));
#pragma once

#include <ScratchPadd/Network/Sockets.hpp>
#include <ScratchPadd/ScratchPadd.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <tuple>

namespace ScratchPadd::Testing {

// Whether `done` comes true within `within` (looked at every 5 ms)
template <typename Done>
bool eventually(Done done, std::chrono::milliseconds within = std::chrono::seconds(6)) {
  for (auto until = std::chrono::steady_clock::now() + within;
       std::chrono::steady_clock::now() < until;
       std::this_thread::sleep_for(std::chrono::milliseconds(5)))
    if (done())
      return true;
  return done();
}

// A port nothing listens on now
inline std::uint16_t freshPort() {
  std::string error;
  return Network::Socket::listenTcp(0, error).port();
}

// A UDP port nothing on this computer has now (one free for TCP may not be)
inline std::uint16_t freshUdpPort() {
  std::string error;
  return Network::Socket::udp(std::uint16_t{0}, error).port();
}

// A system of these padds, started on its own thread, stopped when it goes
template <typename... Padds> class Running {
public:
  SystemImplementation<Padds...> system;
  std::thread thread;
  Running() {
    system.instantiate();
    thread = std::thread([this] { system.start(); });
    system.waitForStart();
  }
  ~Running() {
    system.stop();
    thread.join();
  }
  Running(const Running &) = delete;
  Running &operator=(const Running &) = delete;
  template <typename Padd> Padd &padd() {
    return *std::get<std::unique_ptr<Padd>>(system.workers());
  }
};

} // namespace ScratchPadd::Testing
