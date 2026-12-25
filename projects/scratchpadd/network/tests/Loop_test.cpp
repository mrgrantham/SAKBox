// The network loop on this machine's localhost, without padds: a stream
// served to readers from the start and as it grows; lines both ways between
// a listening service and a connecting one, through two loops; a connecting
// service waiting for its listener; letting go of a service closing its
// connections; a line too long, and lines for those who've left. A
// connection, accepted or made, sends small writes at once (TCP_NODELAY).
#include <ScratchPadd/Network/LineService.hpp>
#include <ScratchPadd/Network/Loop.hpp>
#include <ScratchPadd/Network/StreamService.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <future>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
namespace Network = ScratchPadd::Network;

namespace {

template <typename Done> bool eventually(Done done, std::chrono::milliseconds within = 3s) {
  for (auto until = std::chrono::steady_clock::now() + within;
       std::chrono::steady_clock::now() < until; std::this_thread::sleep_for(5ms))
    if (done())
      return true;
  return done();
}

// The port the loop's service `name` got
std::uint16_t portOf(const Network::Loop &loop, const std::string &name) {
  std::uint16_t port = 0;
  eventually([&] {
    for (const auto &state : loop.states())
      if (state.name == name && state.state == "listening")
        port = state.port;
    return port != 0;
  });
  return port;
}

// What a plain socket reads within `within`
std::string readFor(Network::Socket &socket, std::chrono::milliseconds within) {
  std::string got;
  char chunk[1024];
  for (auto until = std::chrono::steady_clock::now() + within;
       std::chrono::steady_clock::now() < until; std::this_thread::sleep_for(5ms))
    for (long n; (n = socket.receive(chunk)) > 0;)
      got.append(chunk, static_cast<std::size_t>(n));
  return got;
}

// Sends all of `bytes`, waiting where the other side is slow to take them;
// false once the connection's gone
bool sendAll(const Network::Socket &socket, std::string_view bytes) {
  for (auto until = std::chrono::steady_clock::now() + 5s;
       !bytes.empty() && std::chrono::steady_clock::now() < until;) {
    const long sent = socket.send(bytes);
    if (sent < 0)
      return false;
    if (sent == 0)
      std::this_thread::sleep_for(1ms);
    bytes.remove_prefix(static_cast<std::size_t>(sent));
  }
  return bytes.empty();
}

// A growing text, as a LogBuffer is
struct Text {
  std::mutex mutex;
  std::string text;
  std::string from(std::uint64_t &position) {
    std::lock_guard lock(mutex);
    std::string after = text.substr(position);
    position = text.size();
    return after;
  }
  void append(const std::string &more) {
    std::lock_guard lock(mutex);
    text += more;
  }
};

} // namespace

TEST(LoopTest, StreamsToEachReaderFromTheStartAndAsItGrows) {
  Text log;
  log.append("one\n");
  Network::StreamService stream("log", 0, [&](std::uint64_t &p) { return log.from(p); });
  Network::Loop loop;
  std::string error;
  ASSERT_TRUE(loop.start(error)) << error;
  loop.attach(&stream);
  const std::uint16_t port = portOf(loop, "log");
  ASSERT_NE(port, 0);

  Network::Socket first = Network::Socket::connectTcp("127.0.0.1", port, error);
  ASSERT_TRUE(first.valid()) << error;
  EXPECT_EQ(readFor(first, 300ms), "one\n");
  log.append("two\n");
  stream.wake();
  EXPECT_EQ(readFor(first, 300ms), "two\n");
  Network::Socket second = Network::Socket::connectTcp("127.0.0.1", port, error);
  EXPECT_EQ(readFor(second, 300ms), "one\ntwo\n"); // (from the start too)
  EXPECT_TRUE(eventually([&] { return loop.states().at(0).connections == 2; }));

  loop.detach(&stream); // its connections closed
  char chunk[16];
  EXPECT_TRUE(eventually([&] { return first.receive(chunk) == 0; }));
}

// A port another socket listens on is refused, on every platform (on
// Windows, SO_REUSEADDR used to let a second listener take it)
TEST(LoopTest, APortInUseIsRefused) {
  std::string error;
  Network::Socket first = Network::Socket::listenTcp(0, error);
  ASSERT_TRUE(first.valid()) << error;
  Network::Socket second = Network::Socket::listenTcp(first.port(), error);
  EXPECT_FALSE(second.valid());
  EXPECT_NE(error.find(std::to_string(first.port())), std::string::npos) << error;
}

TEST(LoopTest, LinesBothWaysAndAConnectionWaitingForItsListener) {
  // A free port, for the server to listen on once the client is waiting
  std::string error;
  std::uint16_t port = 0;
  {
    Network::Socket probe = Network::Socket::listenTcp(0, error);
    ASSERT_TRUE(probe.valid()) << error;
    port = probe.port();
  }
  std::mutex mutex;
  std::vector<std::string> atServer, atClient;
  Network::LineService *serverPtr = nullptr;
  Network::LineService server("server", {.port = port},
                              {.onLine = [&](std::uint32_t from, const std::string &line) {
                                {
                                  std::lock_guard lock(mutex);
                                  atServer.push_back(line);
                                }
                                serverPtr->send("echo " + line, from);
                              }});
  serverPtr = &server;

  Network::Loop serverLoop;
  ASSERT_TRUE(serverLoop.start(error)) << error;

  Network::LineService client("client", {.host = "127.0.0.1", .port = port},
                              {.onLine =
                                   [&](std::uint32_t, const std::string &line) {
                                     std::lock_guard lock(mutex);
                                     atClient.push_back(line);
                                   },
                               .onConnected = [&](std::uint32_t) { /* (sent below) */ }});
  Network::Loop clientLoop;
  ASSERT_TRUE(clientLoop.start(error)) << error;
  clientLoop.attach(&client);
  EXPECT_TRUE(eventually([&] { return clientLoop.states().size() == 1; }));
  EXPECT_NE(clientLoop.states().at(0).state, "connected");

  serverLoop.attach(&server); // now listening: the client connects on its next try
  EXPECT_TRUE(eventually([&] { return clientLoop.states().at(0).state == "connected"; },
                         Network::Loop::kRetry + 2s));
  client.send("hello");
  client.send("two\\tparts"); // (text as it is)
  EXPECT_TRUE(eventually([&] {
    std::lock_guard lock(mutex);
    return atClient.size() == 2;
  }));
  std::lock_guard lock(mutex);
  EXPECT_EQ(atServer, (std::vector<std::string>{"hello", "two\\tparts"}));
  EXPECT_EQ(atClient, (std::vector<std::string>{"echo hello", "echo two\\tparts"}));
}

// A port in use is tried again until it's free
TEST(LoopTest, AListenerWaitsForItsPort) {
  std::string error;
  Network::Socket holding = Network::Socket::listenTcp(0, error);
  ASSERT_TRUE(holding.valid()) << error;
  const std::uint16_t port = holding.port();
  Network::LineService lines("lines", {.port = port}, {});
  Network::Loop loop;
  ASSERT_TRUE(loop.start(error)) << error;
  loop.attach(&lines);
  const auto state = [&] {
    const auto states = loop.states();
    return states.empty() ? std::string() : states[0].state;
  };
  EXPECT_TRUE(eventually([&] { return state().find(std::to_string(port)) != std::string::npos; }))
      << state(); // (why not)
  holding.close();
  EXPECT_TRUE(eventually([&] { return state() == "listening"; }, Network::Loop::kRetry + 2s))
      << state();
  EXPECT_TRUE(Network::Socket::connectTcp("127.0.0.1", port, error).valid()) << error;
}

// A line whose end never comes isn't kept for ever: its connection is closed
// once there's more of it than any real line has, and the others go on
TEST(LoopTest, ALineTooLongClosesItsConnection) {
  std::mutex mutex;
  std::vector<std::size_t> lengths;
  Network::LineService lines("lines", {.port = 0},
                             {.onLine = [&](std::uint32_t, const std::string &line) {
                               std::lock_guard lock(mutex);
                               lengths.push_back(line.size());
                             }});
  Network::Loop loop;
  std::string error;
  ASSERT_TRUE(loop.start(error)) << error;
  loop.attach(&lines);
  const std::uint16_t port = portOf(loop, "lines");
  ASSERT_NE(port, 0);
  Network::Socket endless = Network::Socket::connectTcp("127.0.0.1", port, error);
  Network::Socket other = Network::Socket::connectTcp("127.0.0.1", port, error);
  ASSERT_TRUE(endless.valid() && other.valid()) << error;

  // One as long as a line may be arrives whole
  constexpr std::size_t kLongest = Network::LineService::kLongestLine;
  ASSERT_TRUE(sendAll(endless, std::string(kLongest, 'x') + "\n"));
  EXPECT_TRUE(eventually([&] {
    std::lock_guard lock(mutex);
    return lengths == std::vector<std::size_t>{kLongest};
  }));

  sendAll(endless, std::string(2 * kLongest, 'x')); // (no newline)
  char chunk[16];
  EXPECT_TRUE(eventually([&] {
    return endless.receive(chunk) == 0 || !Network::Socket::wouldBlock();
  })) << "still connected";
  ASSERT_TRUE(sendAll(other, "hello\n"));
  EXPECT_TRUE(eventually([&] {
    std::lock_guard lock(mutex);
    return lengths == std::vector<std::size_t>{kLongest, 5};
  }));
}

// A connection being closed takes no more, though it stays open while the
// last things for it wait to be sent (here, to someone not reading them)
TEST(LoopTest, NothingMoreComesFromAConnectionBeingClosed) {
  std::mutex mutex;
  std::vector<std::string> got;
  Network::LineService lines("lines", {.port = 0},
                             {.onLine = [&](std::uint32_t, const std::string &line) {
                               std::lock_guard lock(mutex);
                               got.push_back(line);
                             }});
  Network::Loop loop;
  std::string error;
  ASSERT_TRUE(loop.start(error)) << error;
  loop.attach(&lines);
  Network::Socket other = Network::Socket::connectTcp("127.0.0.1", portOf(loop, "lines"), error);
  ASSERT_TRUE(other.valid()) << error;
  ASSERT_TRUE(eventually([&] { return lines.hasConnections(); }));
  lines.send(std::string(3 << 20, 'x')); // (more than the system takes to send)
  sendAll(other, std::string(Network::LineService::kLongestLine + 8192, 'x'));
  sendAll(other, "\nafter\n");
  std::this_thread::sleep_for(200ms);
  std::lock_guard lock(mutex);
  EXPECT_TRUE(got.empty()) << got.size() << " lines, the last " << got.back().size() << " long";
}

// A line for everyone is for those connected then: with one of them gone
// before it was sent to them, and the rest sent it, it's done with, not kept
// for whoever connects next
TEST(LoopTest, ALineForThoseWhoLeftReachesNoOneLater) {
  std::promise<void> held, letGo;
  Network::LineService *service = nullptr;
  Network::LineService lines("lines", {.port = 0},
                             {.onLine = [&](std::uint32_t, const std::string &line) {
                               if (line == "hold") {
                                 held.set_value();
                                 letGo.get_future().wait();
                               } else {
                                 service->send("news");
                               }
                             }});
  service = &lines;
  Network::Loop loop;
  std::string error;
  ASSERT_TRUE(loop.start(error)) << error;
  loop.attach(&lines);
  const std::uint16_t port = portOf(loop, "lines");
  ASSERT_NE(port, 0);
  const auto connections = [&](unsigned count) {
    return eventually([&] { return loop.states().at(0).connections == count; });
  };
  Network::Socket first = Network::Socket::connectTcp("127.0.0.1", port, error);
  ASSERT_TRUE(connections(1)) << error;
  Network::Socket second = Network::Socket::connectTcp("127.0.0.1", port, error);
  ASSERT_TRUE(connections(2)) << error;

  // While the loop's held, the first has it tell everyone and the second
  // leaves: it then finds both at once, the first's before the second's
  ASSERT_TRUE(sendAll(first, "hold\n"));
  held.get_future().wait();
  ASSERT_TRUE(sendAll(first, "tell everyone\n"));
  second.close();
  std::this_thread::sleep_for(100ms);
  letGo.set_value();
  EXPECT_EQ(readFor(first, 300ms), "news\n");
  ASSERT_TRUE(connections(1));

  Network::Socket third = Network::Socket::connectTcp("127.0.0.1", port, error);
  ASSERT_TRUE(connections(2)) << error;
  EXPECT_EQ(readFor(third, 300ms), "");
}

// A service has so many connections at once and no more, however many
// connect; when one goes, there's room for another
TEST(LoopTest, OnlySoManyConnectionsAtOnce) {
  Network::LineService lines("lines", {.port = 0}, {});
  Network::Loop loop;
  std::string error;
  ASSERT_TRUE(loop.start(error)) << error;
  loop.attach(&lines);
  const std::uint16_t port = portOf(loop, "lines");
  ASSERT_NE(port, 0);
  constexpr std::size_t kMost = Network::Service::kMostConnections;
  const auto connections = [&](std::size_t count) {
    return eventually([&] { return loop.states().at(0).connections == count; });
  };
  std::vector<Network::Socket> all;
  for (std::size_t i = 0; i < kMost; ++i) {
    all.push_back(Network::Socket::connectTcp("127.0.0.1", port, error));
    ASSERT_TRUE(all.back().valid()) << error;
    ASSERT_TRUE(connections(i + 1)); // (each taken before the next: few may wait at once)
  }
  for (int i = 0; i < 8; ++i) { // (closed as it's made, or a moment after)
    const Network::Socket more = Network::Socket::connectTcp("127.0.0.1", port, error);
    char chunk[16];
    EXPECT_TRUE(
        !more.valid() ||
        eventually([&] { return more.receive(chunk) == 0 || !Network::Socket::wouldBlock(); }, 1s))
        << i;
  }
  EXPECT_TRUE(connections(kMost)) << loop.states().at(0).connections;

  all.erase(all.begin());
  EXPECT_TRUE(connections(kMost - 1));
  const Network::Socket next = Network::Socket::connectTcp("127.0.0.1", port, error);
  EXPECT_TRUE(connections(kMost)) << error;
}

// Without a wake socket (a device where one can't be made), the loop still
// serves: it looks for work every kWithoutWaker instead of being woken
TEST(LoopTest, StreamsWithoutAWakeSocket) {
  Text log;
  log.append("one\n");
  Network::StreamService stream("log", 0, [&](std::uint64_t &p) { return log.from(p); });
  Network::Loop loop(/*wakeSocket=*/false);
  std::string error;
  ASSERT_TRUE(loop.start(error)) << error;
  EXPECT_FALSE(loop.wakerProblem().empty());
  loop.attach(&stream);
  const std::uint16_t port = portOf(loop, "log");
  ASSERT_NE(port, 0);
  Network::Socket reader = Network::Socket::connectTcp("127.0.0.1", port, error);
  ASSERT_TRUE(reader.valid()) << error;
  EXPECT_EQ(readFor(reader, 300ms), "one\n");
  log.append("two\n");
  stream.wake(); // (nothing to poke: found on the next look)
  EXPECT_EQ(readFor(reader, 300ms), "two\n");
}

// Both ends of a connection send each small write at once, not held back
// by Nagle's algorithm (a move and the dealer's draw after it)
TEST(LoopTest, ConnectionsSendSmallWritesAtOnce) {
  std::string error;
  const Network::Socket listening = Network::Socket::listenTcp(0, error);
  ASSERT_TRUE(listening.valid()) << error;
  const Network::Socket made = Network::Socket::connectTcp("127.0.0.1", listening.port(), error);
  ASSERT_TRUE(made.valid()) << error;
  Network::Socket accepted;
  ASSERT_TRUE(eventually([&] {
    accepted = listening.accept();
    return accepted.valid();
  }));
  EXPECT_TRUE(made.sendsAtOnce());
  EXPECT_TRUE(accepted.sendsAtOnce());
  EXPECT_FALSE(listening.sendsAtOnce()); // (a listening socket sends nothing)
}
