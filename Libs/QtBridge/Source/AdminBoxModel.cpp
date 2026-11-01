// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminBoxModel.hpp"
#include <QVariantMap>
#include <format>
#include <utility>
#include <Pbox/Net/Interfaces.hpp>

namespace Pbox::Ui
{
AdminBoxModel::AdminBoxModel(QObject *parent)
    : QObject{parent}
{}

bool AdminBoxModel::wifiEnabled() const
{
    return wifi_enabled_;
}

void AdminBoxModel::setWifiEnabled(bool enabled)
{
    if (std::exchange(wifi_enabled_, enabled) != enabled)
    {
        Q_EMIT draftChanged();
    }
}

QString AdminBoxModel::wifiSsid() const
{
    return QString::fromStdString(wifi_.ssid);
}

void AdminBoxModel::setWifiSsid(const QString &ssid)
{
    wifi_.ssid = ssid.toStdString();
    Q_EMIT draftChanged();
}

QString AdminBoxModel::wifiPassword() const
{
    return QString::fromStdString(wifi_.password);
}

void AdminBoxModel::setWifiPassword(const QString &password)
{
    wifi_.password = password.toStdString();
    Q_EMIT draftChanged();
}

bool AdminBoxModel::downloadEnabled() const
{
    return download_enabled_;
}

void AdminBoxModel::setDownloadEnabled(bool enabled)
{
    if (std::exchange(download_enabled_, enabled) != enabled)
    {
        Q_EMIT draftChanged();
    }
}

QString AdminBoxModel::downloadAddress() const
{
    return QString::fromStdString(download_.address);
}

void AdminBoxModel::setDownloadAddress(const QString &address)
{
    download_.address = address.toStdString();
    Q_EMIT draftChanged();
}

int AdminBoxModel::downloadPort() const
{
    return download_.port;
}

void AdminBoxModel::setDownloadPort(int port)
{
    if (std::exchange(download_.port, port) != port)
    {
        Q_EMIT draftChanged();
    }
}

QVariantList AdminBoxModel::addresses() const
{
    return addresses_;
}

void AdminBoxModel::refreshAddresses()
{
    QVariantList found;
    for (const auto &address : ipv4Addresses())
    {
        found.append(QVariantMap{{QStringLiteral("interface"), QString::fromStdString(address.interface)},
                                 {QStringLiteral("ipv4"), QString::fromStdString(address.ipv4)}});
    }
    if (found != addresses_)
    {
        addresses_ = std::move(found);
        Q_EMIT addressesChanged();
    }
}

void AdminBoxModel::useAddress(const QString &ipv4)
{
    setDownloadAddress(QString::fromStdString(std::format("http://{}:{}", ipv4.toStdString(), download_.port)));
}

BoxSettings AdminBoxModel::draft() const
{
    auto box = draft_;
    box.wifi = wifi_enabled_ ? std::optional{wifi_} : std::nullopt;
    box.phone_download = download_enabled_ ? std::optional{download_} : std::nullopt;
    return box;
}

void AdminBoxModel::reset(const BoxSettings &saved)
{
    draft_ = saved;
    wifi_enabled_ = saved.wifi.has_value();
    wifi_ = saved.wifi.value_or(WifiSettings{});
    download_enabled_ = saved.phone_download.has_value();
    download_ = saved.phone_download.value_or(PhoneDownloadSettings{});
    Q_EMIT draftChanged();
}

bool AdminBoxModel::changed(const BoxSettings &saved) const
{
    auto edited = draft();
    edited.admin_pin = saved.admin_pin;
    return edited != saved;
}

void AdminBoxModel::setPin(const std::string &pin)
{
    draft_.admin_pin = pin;
}
} // namespace Pbox::Ui
