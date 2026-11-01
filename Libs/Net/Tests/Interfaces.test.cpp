// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <vector>
#include <Pbox/Net/Interfaces.hpp>
#include <catch2/catch_test_macros.hpp>

using Pbox::NetworkAddress;

TEST_CASE("loopback is left out", "[net][interfaces]")
{
    const std::vector<NetworkAddress> all{{.interface = "wlan0", .ipv4 = "10.42.0.1"},
                                          {.interface = "lo", .ipv4 = "127.0.0.1"},
                                          {.interface = "eth0", .ipv4 = "192.168.4.1"}};
    REQUIRE(Pbox::ipv4AddressesFrom(all) == std::vector<NetworkAddress>{{.interface = "eth0", .ipv4 = "192.168.4.1"},
                                                                        {.interface = "wlan0", .ipv4 = "10.42.0.1"}});
}

TEST_CASE("a box with only loopback offers nothing", "[net][interfaces]")
{
    const std::vector<NetworkAddress> all{{.interface = "lo", .ipv4 = "127.0.0.1"},
                                          {.interface = "lo", .ipv4 = "127.0.1.1"}};
    REQUIRE(Pbox::ipv4AddressesFrom(all).empty());
}

TEST_CASE("the real list never holds loopback", "[net][interfaces]")
{
    for (const auto &address : Pbox::ipv4Addresses())
    {
        REQUIRE_FALSE(address.ipv4.starts_with("127."));
    }
}
