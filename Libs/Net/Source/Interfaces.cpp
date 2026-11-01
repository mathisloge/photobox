// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Net/Interfaces.hpp"
#include <algorithm>
#include <memory>
#include <boost/asio/ip/address_v4.hpp>
#include <ifaddrs.h>
#include <netinet/in.h>

namespace Pbox
{
std::vector<NetworkAddress> ipv4AddressesFrom(std::span<const NetworkAddress> all)
{
    std::vector<NetworkAddress> kept;
    for (const auto &address : all)
    {
        boost::system::error_code error;
        const auto parsed = boost::asio::ip::make_address_v4(address.ipv4, error);
        // asio knows the whole 127.0.0.0/8 block as loopback, not only 127.0.0.1.
        if (not error and not parsed.is_loopback())
        {
            kept.push_back(address);
        }
    }
    std::ranges::stable_sort(kept, {}, &NetworkAddress::interface);
    return kept;
}

std::vector<NetworkAddress> ipv4Addresses()
{
    // Neither asio nor Beast can list the network interfaces, so this asks the system. It is one quick kernel call,
    // and asio turns each address into text.
    ifaddrs *list{nullptr};
    // A box whose interfaces cannot be listed simply offers none, and the admin types the address.
    if (getifaddrs(&list) != 0)
    {
        return {};
    }
    const std::unique_ptr<ifaddrs, decltype(&freeifaddrs)> owner{list, &freeifaddrs};
    std::vector<NetworkAddress> all;
    for (const auto *entry = list; entry != nullptr; entry = entry->ifa_next)
    {
        if (entry->ifa_addr == nullptr or entry->ifa_addr->sa_family != AF_INET)
        {
            continue;
        }
        const auto *ipv4 = reinterpret_cast<const sockaddr_in *>(entry->ifa_addr);
        const boost::asio::ip::address_v4 address{ntohl(ipv4->sin_addr.s_addr)};
        all.push_back({.interface = entry->ifa_name, .ipv4 = address.to_string()});
    }
    return ipv4AddressesFrom(all);
}
} // namespace Pbox
