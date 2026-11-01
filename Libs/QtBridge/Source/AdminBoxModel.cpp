// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminBoxModel.hpp"
#include <QVariantMap>
#include <algorithm>
#include <exception>
#include <format>
#include <utility>
#include <Pbox/Net/Interfaces.hpp>
#include <stdexec/execution.hpp>

namespace Pbox::Ui
{
AdminBoxModel::AdminBoxModel(BoxController &controller, QObject *parent)
    : QObject{parent}
    , controller_{controller}
    , dispatcher_{this}
{}

AdminBoxModel::~AdminBoxModel()
{
    // The controller completes every list it still had once it shut down.
    stdexec::sync_wait(scope_.on_empty());
}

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

bool AdminBoxModel::printerEnabled() const
{
    return printer_enabled_;
}

void AdminBoxModel::setPrinterEnabled(bool enabled)
{
    if (std::exchange(printer_enabled_, enabled) != enabled)
    {
        Q_EMIT draftChanged();
    }
}

QString AdminBoxModel::printerDestination() const
{
    return QString::fromStdString(printer_.destination);
}

void AdminBoxModel::setPrinterDestination(const QString &destination)
{
    const auto wanted = destination.toStdString();
    if (wanted == printer_.destination)
    {
        return;
    }
    printer_.destination = wanted;
    // The options were the old printer's, and another printer may not know them.
    printer_.options.clear();
    paper_media_.clear();
    Q_EMIT draftChanged();
    refreshPaper();
}

QVariantList AdminBoxModel::printerQueues() const
{
    QVariantList queues;
    for (const auto &queue : queues_)
    {
        queues.append(QVariantMap{{QStringLiteral("name"), QString::fromStdString(queue.name)},
                                  {QStringLiteral("description"), QString::fromStdString(queue.description)},
                                  {QStringLiteral("isDefault"), queue.is_default}});
    }
    return queues;
}

QVariantList AdminBoxModel::paperSizes() const
{
    QVariantList sizes;
    for (const auto &paper : paper_)
    {
        sizes.append(QVariantMap{{QStringLiteral("media"), QString::fromStdString(paper.media)},
                                 {QStringLiteral("label"), QString::fromStdString(paper.label)},
                                 {QStringLiteral("borderless"), paper.borderless}});
    }
    return sizes;
}

QString AdminBoxModel::paperSize() const
{
    if (not paper_media_.empty())
    {
        return QString::fromStdString(paper_media_);
    }
    // A borderless size may be saved as media-col only, so it is found again by its options.
    const auto saved = std::ranges::find(paper_, printer_.options, &PaperSize::options);
    if (saved == paper_.end() or printer_.options.empty())
    {
        return {};
    }
    return QString::fromStdString(saved->media);
}

QString AdminBoxModel::printerProblem() const
{
    return printer_problem_;
}

void AdminBoxModel::refreshPrinters()
{
    scope_.spawn(controller_.printerQueues() |
                 stdexec::then([dispatcher = dispatcher_, this](std::vector<PrinterQueue> queues) noexcept {
                     dispatcher.post([this, queues = std::move(queues)]() mutable {
                         queues_ = std::move(queues);
                         Q_EMIT printersChanged();
                     });
                 }) |
                 stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
    refreshPaper();
}

void AdminBoxModel::refreshPaper()
{
    const auto destination = printer_.destination;
    if (destination.empty())
    {
        paper_.clear();
        printer_problem_.clear();
        Q_EMIT printersChanged();
        return;
    }
    scope_.spawn(controller_.paperSizes(destination) |
                 stdexec::then([dispatcher = dispatcher_, this, destination](
                                   std::expected<std::vector<PaperSize>, std::string> sizes) noexcept {
                     dispatcher.post([this, destination, sizes = std::move(sizes)]() mutable {
                         // An answer for a printer that is no longer chosen would show the wrong sizes.
                         if (destination != printer_.destination)
                         {
                             return;
                         }
                         if (sizes)
                         {
                             paper_ = std::move(*sizes);
                             printer_problem_.clear();
                         }
                         else
                         {
                             paper_.clear();
                             printer_problem_ = QString::fromStdString(sizes.error());
                         }
                         Q_EMIT printersChanged();
                     });
                 }) |
                 stdexec::upon_error([](std::exception_ptr) noexcept {}) | stdexec::upon_stopped([]() noexcept {}));
}

void AdminBoxModel::choosePaper(const QString &media)
{
    const auto wanted = media.toStdString();
    const auto paper = std::ranges::find(paper_, wanted, &PaperSize::media);
    if (paper == paper_.end())
    {
        return;
    }
    printer_.options = paper->options;
    paper_media_ = wanted;
    Q_EMIT draftChanged();
}

BoxSettings AdminBoxModel::draft() const
{
    auto box = draft_;
    box.wifi = wifi_enabled_ ? std::optional{wifi_} : std::nullopt;
    box.phone_download = download_enabled_ ? std::optional{download_} : std::nullopt;
    box.printer = printer_enabled_ ? std::optional{printer_} : std::nullopt;
    return box;
}

void AdminBoxModel::reset(const BoxSettings &saved)
{
    draft_ = saved;
    wifi_enabled_ = saved.wifi.has_value();
    wifi_ = saved.wifi.value_or(WifiSettings{});
    download_enabled_ = saved.phone_download.has_value();
    download_ = saved.phone_download.value_or(PhoneDownloadSettings{});
    printer_enabled_ = saved.printer.has_value();
    printer_ = saved.printer.value_or(PrinterSettings{});
    // A paper size that was saved names its media, and the lists are read again when the page shows.
    const auto media = printer_.options.find("media");
    paper_media_ = media != printer_.options.end() ? media->second : std::string{};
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
