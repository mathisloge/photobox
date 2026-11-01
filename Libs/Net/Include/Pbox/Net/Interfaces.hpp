// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <span>
#include <string>
#include <vector>

namespace Pbox
{
/// One IPv4 address of the box, with the network interface it belongs to.
struct NetworkAddress
{
    std::string interface;
    std::string ipv4;
    bool operator==(const NetworkAddress &) const = default;
};

/**
 * The box's IPv4 addresses that guests could reach, for the download QR code.
 *
 * Loopback is left out, because no phone reaches it. Sorted by interface,
 * so the admin sees the same order each time.
 */
std::vector<NetworkAddress> ipv4Addresses();

/// What ipv4Addresses() keeps of a full list. Split out so it can be checked without the box's network.
std::vector<NetworkAddress> ipv4AddressesFrom(std::span<const NetworkAddress> all);
} // namespace Pbox
