// FrameService.hpp - binary frames both ways: listening on a port (a
// bridge's host) or connecting to one (a bridge joining it). Each frame goes
// as its length (4 bytes, little-endian) and then its bytes, so a frame can
// hold anything; one received whole is handed to `onFrame` on the network
// loop's thread. send() queues a frame from any thread: to one connection,
// to every connection, or to every connection but one (a host passing a
// frame on from the device that sent it). sendThenClose() sends one
// connection a last frame (a bridge refusing a device: why) and closes it.
//
// A heartbeat, if asked for: an empty frame sent on a connection that's sent
// nothing for a while, so the other side hears it's still there (a console
// out of Wi-Fi range, or out of power, closes nothing: TCP alone wouldn't
// notice for minutes); and a connection that's heard nothing for longer is
// quiet (onQuiet), until it's heard again. Empty frames are the heartbeat's
// own: never handed to onFrame.
//
// Admission, if asked for: anyone on the network can connect to a port, so
// a listening service can hold each connection at the door until its owner
// calls admit(), once it knows who's there (a bridge: the join code came).
// Until then only the first frame is handed on, no longer than it need be,
// and there's so long to be let in: strangers can't fill memory, hold on to
// connections, or try one code after another on one.
#pragma once

#include <ScratchPadd/Network/Service.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ScratchPadd::Network {

// A FrameService's heartbeat: an empty frame after `every` without sending;
// quiet after `quietAfter` without hearing anything (zero: neither)
struct Heartbeat {
  std::chrono::milliseconds every{0}, quietAfter{0};
};

// What a connection gets until it's admitted: `within` to be, or it's closed,
// and one frame, of `longestFrame` bytes at most (zero: all are in from the start)
struct Admission {
  std::chrono::milliseconds within{0};
  std::uint32_t longestFrame = 0;
};

class FrameService final : public Service {
public:
  struct Handlers {
    // (listening) its port is open (no problem), or why it can't be yet
    std::function<void(ListenProblem why, std::string error)> onListening;
    std::function<void(std::uint32_t connection, std::string frame)> onFrame;
    std::function<void(std::uint32_t connection)> onConnected;
    std::function<void(std::uint32_t connection)> onDisconnected;
    // (with a heartbeat) the connection's gone quiet, or is heard again
    std::function<void(std::uint32_t connection, bool quiet)> onQuiet;
  };
  static constexpr std::uint32_t kNone = 0;
  // A longer frame means the other side isn't speaking frames: it's dropped
  static constexpr std::uint32_t kLongestFrame = 1 << 20;

  FrameService(std::string name, Endpoint endpoint, Handlers handlers, Heartbeat heartbeat = {},
               Admission admission = {})
      : name_(std::move(name)), endpoint_(std::move(endpoint)), handlers_(std::move(handlers)),
        heartbeat_(heartbeat), admission_(admission) {}

  std::string name() const override { return name_; }
  Endpoint endpoint() const override { return endpoint_; }

  // From any thread: `frame` to `to` (kNone: every connection), but not to
  // `except`. Dropped if there's no one to send it to.
  void send(std::string_view frame, std::uint32_t to = kNone, std::uint32_t except = kNone) {
    queue(frame, to, except, false);
  }
  // From any thread: `frame` to `to` only, which is then closed (once it's sent)
  void sendThenClose(std::string_view frame, std::uint32_t to) { queue(frame, to, kNone, true); }
  // From any thread: `connection` is let in. Before anything's sent that it
  // would answer, or its answer is dropped
  void admit(std::uint32_t connection) {
    std::lock_guard lock(mutex_);
    if (std::ranges::find(connections_, connection) != connections_.end())
      admitted_.push_back(connection);
  }
  std::size_t connections() const {
    std::lock_guard lock(mutex_);
    return connections_.size();
  }

  void listening(ListenProblem why, const std::string &error) override {
    if (handlers_.onListening)
      handlers_.onListening(why, error);
  }
  void connected(Connection &connection) override {
    {
      std::lock_guard lock(mutex_);
      connections_.push_back(connection.id());
    }
    const auto now = Clock::now();
    links_[connection.id()] = Link{.since = now, .lastSent = now, .lastHeard = now};
    if (handlers_.onConnected)
      handlers_.onConnected(connection.id());
  }
  void received(Connection &connection, std::string_view bytes) override {
    Link &link = links_[connection.id()];
    link.lastHeard = Clock::now();
    if (link.quiet) {
      link.quiet = false;
      if (handlers_.onQuiet)
        handlers_.onQuiet(connection.id(), false);
    }
    const bool in = admitted(connection.id());
    const std::uint32_t longest = in ? kLongestFrame : admission_.longestFrame;
    std::string &partial = link.partial;
    partial.append(bytes);
    while (partial.size() >= 4) {
      std::uint32_t length = 0;
      for (int i = 0; i < 4; ++i)
        length |= static_cast<std::uint32_t>(
                      static_cast<unsigned char>(partial[static_cast<std::size_t>(i)]))
                  << (8 * i);
      if (length > longest) {
        connection.close(); // (not frames, or a stranger's: let it go)
        partial.clear();
        return;
      }
      if (partial.size() < 4 + length)
        return; // (the rest still to come)
      std::string frame = partial.substr(4, length);
      partial.erase(0, 4 + length);
      if (frame.empty()) // (a heartbeat)
        continue;
      if (!in && std::exchange(link.spoke, true))
        continue; // (it's had its one)
      if (handlers_.onFrame)
        handlers_.onFrame(connection.id(), std::move(frame));
    }
  }
  void pump(Connection &connection) override {
    Link &link = links_[connection.id()];
    const auto now = Clock::now();
    if (now - link.since >= admission_.within && !admitted(connection.id()))
      connection.close();
    if (sendQueued(connection))
      link.lastSent = now;
    if (heartbeat_.every.count() > 0 && now - link.lastSent >= heartbeat_.every) {
      connection.send(std::string(4, '\0')); // (an empty frame)
      link.lastSent = now;
    }
    if (heartbeat_.quietAfter.count() > 0 && !link.quiet &&
        now - link.lastHeard >= heartbeat_.quietAfter) {
      link.quiet = true;
      if (handlers_.onQuiet)
        handlers_.onQuiet(connection.id(), true);
    }
  }
  void disconnected(Connection &connection) override {
    {
      std::lock_guard lock(mutex_);
      std::erase(connections_, connection.id());
      std::erase(admitted_, connection.id());
      std::erase_if(queued_, [&](const Queued &queued) { return done(queued); });
    }
    links_.erase(connection.id());
    if (handlers_.onDisconnected)
      handlers_.onDisconnected(connection.id());
  }

private:
  using Clock = std::chrono::steady_clock;
  // A connection, on the loop's thread: a frame still arriving, since when
  // it's been connected, the heartbeat's times, and whether it's had the one
  // frame it gets before it's admitted
  struct Link {
    std::string partial;
    Clock::time_point since, lastSent, lastHeard;
    bool quiet = false, spoke = false;
  };
  struct Queued {
    std::uint32_t to, except;
    std::string bytes;
    std::vector<std::uint32_t> sentTo;
    bool thenClose = false;
  };
  bool admitted(std::uint32_t connection) const {
    if (admission_.within.count() == 0)
      return true;
    std::lock_guard lock(mutex_);
    return std::ranges::find(admitted_, connection) != admitted_.end();
  }
  // What's queued for this connection, queued on it: whether there was any
  bool sendQueued(Connection &connection) {
    std::lock_guard lock(mutex_);
    bool sent = false;
    std::vector<Queued> kept;
    for (Queued &queued : queued_) {
      const std::uint32_t id = connection.id();
      const bool forThis = queued.to == id || (queued.to == kNone && queued.except != id);
      const bool sentAlready = std::ranges::find(queued.sentTo, id) != queued.sentTo.end();
      if (forThis && !sentAlready) {
        connection.send(queued.bytes);
        queued.sentTo.push_back(id);
        sent = true;
        if (queued.thenClose)
          connection.close(); // (after what's queued, this frame too)
      }
      if (!done(queued))
        kept.push_back(std::move(queued));
    }
    queued_ = std::move(kept);
    return sent;
  }
  void queue(std::string_view frame, std::uint32_t to, std::uint32_t except, bool thenClose) {
    {
      std::lock_guard lock(mutex_);
      if (to == kNone && connections_.size() <= (except == kNone ? 0u : 1u))
        return;
      std::string bytes(4, '\0');
      const auto length = static_cast<std::uint32_t>(frame.size());
      for (int i = 0; i < 4; ++i)
        bytes[static_cast<std::size_t>(i)] = static_cast<char>((length >> (8 * i)) & 0xff);
      bytes.append(frame);
      queued_.push_back({to, except, std::move(bytes), {}, thenClose});
    }
    wake();
  }
  // Whether every connection it's for has it (under the lock)
  bool done(const Queued &queued) const {
    if (queued.to != kNone)
      return std::ranges::find(queued.sentTo, queued.to) != queued.sentTo.end() ||
             std::ranges::find(connections_, queued.to) == connections_.end();
    return std::ranges::all_of(connections_, [&](std::uint32_t id) {
      return id == queued.except || std::ranges::find(queued.sentTo, id) != queued.sentTo.end();
    });
  }

  std::string name_;
  Endpoint endpoint_;
  Handlers handlers_;
  Heartbeat heartbeat_;
  Admission admission_;
  mutable std::mutex mutex_; // the queue and the connections
  std::vector<Queued> queued_;
  std::vector<std::uint32_t> connections_, admitted_;
  std::unordered_map<std::uint32_t, Link> links_; // (the loop's thread)
};

} // namespace ScratchPadd::Network
