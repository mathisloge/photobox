// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <Pbox/Ui/AdminBoxModel.hpp>
#include <Pbox/Ui/AdminViewModel.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AdminRig.hpp"

using namespace std::chrono_literals;
using Pbox::Testing::AdminRig;

TEST_CASE("Wi-Fi edits apply with the next Apply", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    box.setWifiPassword(QStringLiteral("geheim12"));
    f.admin.apply();
    f.settle();
    const auto saved = f.rig.controller.snapshot().box;
    REQUIRE(saved.wifi.has_value());
    REQUIRE(saved.wifi->ssid == "Photobox");
    REQUIRE(saved.wifi->password == "geheim12");
    // The devices were built again, because the Wi-Fi join code is theirs.
    REQUIRE(f.rig.fakes.built.size() == 2);
}

TEST_CASE("an event change alone rebuilds no device", "[admin][box]")
{
    AdminRig f;
    f.admin.setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
    REQUIRE(f.rig.fakes.built.size() == 1);
}

TEST_CASE("a box change that is refused leaves the event unsaved", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setDownloadEnabled(true);
    box.setDownloadPort(80);
    box.setDownloadAddress(QStringLiteral("ftp://x"));
    f.admin.setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("phone_download.address")).isEmpty());
    REQUIRE(f.rig.controller.snapshot().event.countdown == 3s);
    // Both drafts stay, so the admin can fix the address and apply again.
    REQUIRE(f.admin.countdown() == 5);
    REQUIRE(box.downloadAddress() == QStringLiteral("ftp://x"));
}

TEST_CASE("a saved box keeps the event's edits when the event is refused", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.setCountdown(99);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().box.wifi.has_value());
    REQUIRE(f.rig.controller.snapshot().event.countdown == 3s);
    // The event's draft stays for fixing, next to its problem.
    REQUIRE(f.admin.countdown() == 99);
    REQUIRE_FALSE(f.admin.problemFor(QStringLiteral("countdown")).isEmpty());
    REQUIRE_FALSE(box.changed(f.rig.controller.snapshot().box));
}

TEST_CASE("a box change and an event change apply together", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.setCountdown(5);
    f.admin.apply();
    f.settle();
    REQUIRE(f.rig.controller.snapshot().box.wifi.has_value());
    REQUIRE(f.rig.controller.snapshot().event.countdown == 5s);
    REQUIRE_FALSE(f.admin.busy());
}

TEST_CASE("a new PIN keeps unsaved Wi-Fi edits", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    REQUIRE(f.admin.pinSet());
    REQUIRE(box.wifiSsid() == QStringLiteral("Photobox"));
    // The PIN went alone, so the Wi-Fi is still only a draft.
    REQUIRE_FALSE(f.rig.controller.snapshot().box.wifi.has_value());
}

TEST_CASE("the PIN alone is no box change", "[admin][box]")
{
    AdminRig f;
    f.admin.setPin(QStringLiteral("1357"), false);
    f.settle();
    REQUIRE_FALSE(f.admin.box()->changed(f.rig.controller.snapshot().box));
}

TEST_CASE("discard resets the box draft", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    f.admin.discard();
    REQUIRE_FALSE(box.wifiEnabled());
    REQUIRE(box.wifiSsid().isEmpty());
}

TEST_CASE("a switched off block keeps its fields", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setWifiEnabled(true);
    box.setWifiSsid(QStringLiteral("Photobox"));
    box.setWifiEnabled(false);
    REQUIRE_FALSE(box.draft().wifi.has_value());
    box.setWifiEnabled(true);
    REQUIRE(box.draft().wifi->ssid == "Photobox");
}

TEST_CASE("an address from the list becomes the download address", "[admin][box]")
{
    AdminRig f;
    auto &box = *f.admin.box();
    box.setDownloadEnabled(true);
    box.useAddress(QStringLiteral("192.168.4.1"));
    REQUIRE(box.downloadAddress() == QStringLiteral("http://192.168.4.1:8080"));
}
