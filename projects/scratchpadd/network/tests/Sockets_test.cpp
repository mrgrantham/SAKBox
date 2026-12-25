// The address a device shows others nearby (nearbyAddress, deviceAddress's
// choice): the Wi-Fi's or LAN's, the one its broadcasts go out on, even
// when a VPN takes the route to the outside
#include <ScratchPadd/Network/Sockets.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

using namespace ScratchPadd::Network;

namespace {

constexpr std::uint32_t address(std::uint32_t a, std::uint32_t b, std::uint32_t c,
                                std::uint32_t d) {
  return a << 24 | b << 16 | c << 8 | d;
}

// A Mac's (as one was found): its Wi-Fi, a virtual machines' network, and a
// VPN's tunnel, which has no broadcast address
const LocalNetwork kWiFi{.address = address(192, 168, 4, 76),
                         .netmask = address(255, 255, 252, 0),
                         .broadcast = address(192, 168, 7, 255)};
const LocalNetwork kVirtualMachines{.address = address(10, 211, 55, 2),
                                    .netmask = address(255, 255, 255, 0),
                                    .broadcast = address(10, 211, 55, 255)};
const LocalNetwork kVpn{.address = address(10, 5, 0, 2), .netmask = address(255, 255, 0, 0)};

} // namespace

TEST(SocketsTest, TheRoutesAddressWhenItsOnANetworkThatBroadcasts) {
  const std::vector<LocalNetwork> networks{kWiFi, kVirtualMachines};
  EXPECT_EQ(nearbyAddress(kWiFi.address, networks), "192.168.4.76");
  EXPECT_EQ(nearbyAddress(kVirtualMachines.address, networks), "10.211.55.2");
}

// The lobby showed 10.5.0.2, a VPN's, while joiners heard 192.168.4.76
TEST(SocketsTest, NotAVpnsAddress) {
  EXPECT_EQ(nearbyAddress(kVpn.address, {kVpn, kWiFi, kVirtualMachines}), "192.168.4.76");
  EXPECT_EQ(nearbyAddress(kVpn.address, {kVirtualMachines, kVpn, kWiFi}), "10.211.55.2");
}

TEST(SocketsTest, FallingBack) {
  // (no route outside: the first network that broadcasts)
  EXPECT_EQ(nearbyAddress(std::nullopt, {kVpn, kWiFi}), "192.168.4.76");
  // (none broadcasts, or none is listed, as on Windows: the route's)
  EXPECT_EQ(nearbyAddress(kVpn.address, {kVpn}), "10.5.0.2");
  EXPECT_EQ(nearbyAddress(kWiFi.address, {}), "192.168.4.76");
  // (nothing at all)
  EXPECT_EQ(nearbyAddress(std::nullopt, {}), "127.0.0.1");
  // (a network with no netmask isn't taken to hold every address)
  const LocalNetwork noMask{.address = address(192, 168, 1, 2),
                            .broadcast = address(192, 168, 1, 255)};
  EXPECT_EQ(nearbyAddress(kVpn.address, {noMask}), "192.168.1.2");
}

// This computer's: the loopback, or one of its networks' (where they're
// listed: not on Windows)
TEST(SocketsTest, ThisDevicesAddressIsOneOfItsOwn) {
  const std::string mine = deviceAddress();
  const std::vector<std::string> networks = describeNetworks();
  if (mine == "127.0.0.1" || networks.empty())
    return;
  EXPECT_TRUE(std::ranges::any_of(networks, [&](const std::string &network) {
    return network.starts_with(mine + ",");
  })) << mine;
}

TEST(SocketsTest, NamesAreLookedUpAndAddressesAreAsTheyAre) {
  EXPECT_TRUE(isAddress("192.168.4.25"));
  EXPECT_FALSE(isAddress("localhost"));
  EXPECT_FALSE(isAddress("192.168.4"));
  EXPECT_FALSE(isAddress(""));
  std::string error;
  EXPECT_EQ(lookUp("192.168.4.25", error), "192.168.4.25");
  EXPECT_EQ(lookUp("localhost", error), "127.0.0.1") << error;
}
