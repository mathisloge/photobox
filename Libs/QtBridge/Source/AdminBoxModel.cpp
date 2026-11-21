// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/AdminBoxModel.hpp"
#include <QVariantMap>
#include <algorithm>
#include <exception>
#include <expected>
#include <format>
#include <optional>
#include <utility>
#include <Pbox/Net/Interfaces.hpp>
#include <boost/scope/scope_exit.hpp>

namespace Pbox::Ui
{
namespace
{
// Printing on or off is the field "printer". The paper is kept in the printer's options.
BoxPart printerPart()
{
    return {
        .waits_for_guests = true,
        .copy = [](const BoxSettings &draft, BoxSettings &into) { into.printer = draft.printer; },
        .differences =
            [](const BoxSettings &saved, const BoxSettings &draft) {
                QStringList fields;
                if (saved.printer.has_value() != draft.printer.has_value())
                {
                    fields.append(QStringLiteral("printer"));
                }
                // A printer switched off has no fields that could differ.
                if (not draft.printer.has_value())
                {
                    return fields;
                }
                const auto before = saved.printer.value_or(PrinterSettings{});
                if (before.destination != draft.printer->destination)
                {
                    fields.append(QStringLiteral("printer.destination"));
                }
                if (before.options != draft.printer->options)
                {
                    fields.append(QStringLiteral("printer.options"));
                }
                return fields;
            },
        .reset = &AdminBoxModel::resetPrinter,
    };
}

// The targets are told apart by their place, so a row's fields are named by it.
BoxPart storagePart()
{
    return {
        .waits_for_guests = true,
        .copy = [](const BoxSettings &draft, BoxSettings &into) { into.storage = draft.storage; },
        .differences =
            [](const BoxSettings &saved, const BoxSettings &draft) {
                QStringList fields;
                if (saved.storage.size() != draft.storage.size())
                {
                    fields.append(QStringLiteral("storage"));
                }
                const auto rows = std::min(saved.storage.size(), draft.storage.size());
                for (std::size_t row = 0; row < rows; ++row)
                {
                    const auto &before = saved.storage[row];
                    const auto &after = draft.storage[row];
                    const auto name = [row](const char *field) {
                        return QString::fromStdString(std::format("storage[{}]{}", row, field));
                    };
                    if (before.id != after.id)
                    {
                        fields.append(name(".id"));
                    }
                    if (before.webdav == after.webdav)
                    {
                        continue;
                    }
                    const auto old_dav = before.webdav.value_or(WebDavSettings{});
                    const auto new_dav = after.webdav.value_or(WebDavSettings{});
                    if (old_dav.url != new_dav.url)
                    {
                        fields.append(name(".webdav.url"));
                    }
                    if (old_dav.user != new_dav.user)
                    {
                        fields.append(name(".webdav.user"));
                    }
                    if (old_dav.password != new_dav.password)
                    {
                        fields.append(name(".webdav.password"));
                    }
                    if (old_dav.ca_file != new_dav.ca_file)
                    {
                        fields.append(name(".webdav.ca_file"));
                    }
                }
                return fields;
            },
        .reset = &AdminBoxModel::resetStorage,
    };
}

// The devices are told apart by their place, so a row's fields are named by it. Sessions keep their picks.
BoxPart buzzerPart()
{
    return {
        .waits_for_guests = true,
        .copy = [](const BoxSettings &draft, BoxSettings &into) { into.esphome = draft.esphome; },
        .differences =
            [](const BoxSettings &saved, const BoxSettings &draft) {
                QStringList fields;
                if (saved.esphome.size() != draft.esphome.size())
                {
                    fields.append(QStringLiteral("esphome"));
                }
                const auto rows = std::min(saved.esphome.size(), draft.esphome.size());
                for (std::size_t row = 0; row < rows; ++row)
                {
                    const auto &before = saved.esphome[row];
                    const auto &after = draft.esphome[row];
                    const auto name = [row](const char *field) {
                        return QString::fromStdString(std::format("esphome[{}]{}", row, field));
                    };
                    if (before.id != after.id)
                    {
                        fields.append(name(".id"));
                    }
                    if (before.kind != after.kind)
                    {
                        fields.append(name(".kind"));
                    }
                    if (before.url != after.url)
                    {
                        fields.append(name(".url"));
                    }
                }
                return fields;
            },
        .reset = &AdminBoxModel::resetBuzzers,
    };
}

BoxPart networkPart()
{
    return {
        .waits_for_guests = true,
        .copy =
            [](const BoxSettings &draft, BoxSettings &into) {
                into.wifi = draft.wifi;
                into.phone_download = draft.phone_download;
            },
        .differences =
            [](const BoxSettings &saved, const BoxSettings &draft) {
                QStringList fields;
                if (saved.wifi.has_value() != draft.wifi.has_value())
                {
                    fields.append(QStringLiteral("wifi"));
                }
                if (draft.wifi.has_value())
                {
                    const auto before = saved.wifi.value_or(WifiSettings{});
                    if (before.ssid != draft.wifi->ssid)
                    {
                        fields.append(QStringLiteral("wifi.ssid"));
                    }
                    if (before.password != draft.wifi->password)
                    {
                        fields.append(QStringLiteral("wifi.password"));
                    }
                }
                if (saved.phone_download.has_value() != draft.phone_download.has_value())
                {
                    fields.append(QStringLiteral("phone_download"));
                }
                if (draft.phone_download.has_value())
                {
                    const auto before = saved.phone_download.value_or(PhoneDownloadSettings{});
                    if (before.address != draft.phone_download->address)
                    {
                        fields.append(QStringLiteral("phone_download.address"));
                    }
                    if (before.port != draft.phone_download->port)
                    {
                        fields.append(QStringLiteral("phone_download.port"));
                    }
                }
                return fields;
            },
        .reset = &AdminBoxModel::resetNetwork,
    };
}

// The camera takes this setting alone, so a save does not rebuild the devices.
BoxPart boxPart()
{
    return {
        .waits_for_guests = false,
        .copy = [](const BoxSettings &draft,
                   BoxSettings &into) { into.keep_photos_on_camera = draft.keep_photos_on_camera; },
        .differences =
            [](const BoxSettings &saved, const BoxSettings &draft) {
                QStringList fields;
                if (saved.keep_photos_on_camera != draft.keep_photos_on_camera)
                {
                    fields.append(QStringLiteral("keep_photos_on_camera"));
                }
                return fields;
            },
        .reset = &AdminBoxModel::resetKeepPhotos,
    };
}
} // namespace

AdminBoxModel::AdminBoxModel(AdminRequests &requests, DeviceStatusBoard &status, SectionHost &host, QObject *parent)
    : QObject{parent}
    , requests_{requests}
    , esphome_{this}
    , storage_{status, this}
    , printer_section_{tr("Drucker"), printerPart(), *this, host, this}
    , storage_section_{tr("Speicher"), storagePart(), *this, host, this}
    , buzzer_section_{tr("Buzzer & Licht"), buzzerPart(), *this, host, this}
    , network_section_{tr("WLAN & Download"), networkPart(), *this, host, this}
    , box_section_{tr("Box"), boxPart(), *this, host, this}
{
    const auto edited = [this] {
        followBuzzers();
        Q_EMIT draftChanged();
    };
    connect(&esphome_, &QAbstractItemModel::rowsInserted, this, edited);
    connect(&esphome_, &QAbstractItemModel::rowsRemoved, this, edited);
    connect(&esphome_, &QAbstractItemModel::dataChanged, this, edited);
    connect(&esphome_, &QAbstractItemModel::modelReset, this, &AdminBoxModel::followBuzzers);
    const auto target_edited = [this] { Q_EMIT draftChanged(); };
    connect(&storage_, &QAbstractItemModel::rowsInserted, this, target_edited);
    connect(&storage_, &QAbstractItemModel::rowsRemoved, this, target_edited);
    connect(&storage_, &QAbstractItemModel::dataChanged, this, target_edited);
    // Problems point at rows by their place, so inserting or removing a row makes the save's problems wrong.
    const auto forget_target_problems = [this] {
        storage_section_.forgetProblemsWhere(
            [](const SettingsProblem &problem) { return problem.field.starts_with("storage["); });
    };
    connect(&storage_, &QAbstractItemModel::rowsInserted, this, forget_target_problems);
    connect(&storage_, &QAbstractItemModel::rowsRemoved, this, forget_target_problems);
    // The same holds for the devices' rows.
    const auto forget_buzzer_problems = [this] {
        buzzer_section_.forgetProblemsWhere(
            [](const SettingsProblem &problem) { return problem.field.starts_with("esphome["); });
    };
    connect(&esphome_, &QAbstractItemModel::rowsInserted, this, forget_buzzer_problems);
    connect(&esphome_, &QAbstractItemModel::rowsRemoved, this, forget_buzzer_problems);
}

bool AdminBoxModel::keepPhotosOnCamera() const
{
    return draft_.keep_photos_on_camera;
}

void AdminBoxModel::setKeepPhotosOnCamera(bool keep)
{
    if (std::exchange(draft_.keep_photos_on_camera, keep) != keep)
    {
        Q_EMIT draftChanged();
    }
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
    // Compared with the new value, because the order the two sides of != are read in is not fixed.
    const auto wanted = ssid.toStdString();
    if (std::exchange(wifi_.ssid, wanted) != wanted)
    {
        Q_EMIT draftChanged();
    }
}

QString AdminBoxModel::wifiPassword() const
{
    return QString::fromStdString(wifi_.password);
}

void AdminBoxModel::setWifiPassword(const QString &password)
{
    // Compared with the new value, because the order the two sides of != are read in is not fixed.
    const auto wanted = password.toStdString();
    if (std::exchange(wifi_.password, wanted) != wanted)
    {
        Q_EMIT draftChanged();
    }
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
    // Compared with the new value, because the order the two sides of != are read in is not fixed.
    const auto wanted = address.toStdString();
    if (std::exchange(download_.address, wanted) != wanted)
    {
        Q_EMIT draftChanged();
    }
}

int AdminBoxModel::downloadPort() const
{
    return download_.port;
}

void AdminBoxModel::setDownloadPort(int port)
{
    const int before = std::exchange(download_.port, port);
    if (before == port)
    {
        return;
    }
    // An address on the old port would lead phones to nothing once the server moves. One on another port was typed
    // on purpose, such as for something that forwards.
    const auto old_suffix = std::format(":{}", before);
    if (download_.address.ends_with(old_suffix))
    {
        download_.address.resize(download_.address.size() - old_suffix.size());
        download_.address += std::format(":{}", port);
    }
    Q_EMIT draftChanged();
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
    // The options and sizes were the old printer's, and another printer may not know them.
    printer_.options.clear();
    paper_media_.clear();
    // setPaper() says that the paper size changed.
    setPaper({}, {});
    Q_EMIT draftChanged();
    refreshPaper();
}

QVariantList AdminBoxModel::printerQueues() const
{
    return queue_list_;
}

QVariantList AdminBoxModel::paperSizes() const
{
    return paper_list_;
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
    paper_wanted_ = true;
    refreshPaper();
    if (std::exchange(queues_asked_, true))
    {
        return;
    }
    tasks_.run(askForQueues());
}

GuiTask<void> AdminBoxModel::askForQueues()
{
    std::optional<std::vector<PrinterQueue>> queues;
    {
        // The next refresh may ask again as soon as this one is answered, also when the box shut down first.
        const boost::scope::scope_exit answered{[this] { queues_asked_ = false; }};
        try
        {
            queues = co_await tasks_.answer(requests_.printerQueues());
        }
        catch (...)
        {
            // A failure leaves the answer empty.
        }
    }
    if (not queues.has_value())
    {
        printer_problem_ = tr("Die Drucker konnten nicht gelesen werden");
        Q_EMIT printersChanged();
        co_return;
    }
    setQueues(std::move(*queues));
}

GuiTask<void> AdminBoxModel::askForPaper(std::string destination)
{
    // Empty when the request failed. Otherwise the printer's sizes, or the printer's own reason for having none.
    std::optional<std::expected<std::vector<PaperSize>, std::string>> sizes;
    {
        // The same printer may be asked again once this answer is in, also when the box shut down first.
        const boost::scope::scope_exit answered{[this, &destination] {
            if (paper_asked_for_ == destination)
            {
                paper_asked_for_.reset();
            }
        }};
        try
        {
            sizes = co_await tasks_.answer(requests_.paperSizes(destination));
        }
        catch (...)
        {
            // A failure leaves the answer empty.
        }
    }
    // An answer for a printer that is no longer chosen would show the wrong sizes.
    if (destination != printer_.destination)
    {
        co_return;
    }
    if (not sizes.has_value())
    {
        setPaper({}, tr("Die Papiergrößen konnten nicht gelesen werden"));
        co_return;
    }
    auto &listing = *sizes;
    if (not listing.has_value())
    {
        setPaper({}, QString::fromStdString(listing.error()));
        co_return;
    }
    setPaper(std::move(*listing), {});
}

void AdminBoxModel::refreshPaper()
{
    const auto destination = printer_.destination;
    if (destination.empty())
    {
        setPaper({}, {});
        return;
    }
    // The same printer is asked once at a time. An answer for an earlier printer is dropped when it comes.
    if (paper_asked_for_ == destination)
    {
        return;
    }
    paper_asked_for_ = destination;
    tasks_.run(askForPaper(destination));
}

void AdminBoxModel::setQueues(std::vector<PrinterQueue> queues)
{
    queues_ = std::move(queues);
    queue_list_.clear();
    for (const auto &queue : queues_)
    {
        queue_list_.append(QVariantMap{{QStringLiteral("name"), QString::fromStdString(queue.name)},
                                       {QStringLiteral("description"), QString::fromStdString(queue.description)},
                                       {QStringLiteral("isDefault"), queue.is_default}});
    }
    Q_EMIT printersChanged();
}

void AdminBoxModel::setPaper(std::vector<PaperSize> paper, QString problem)
{
    paper_ = std::move(paper);
    printer_problem_ = std::move(problem);
    paper_list_.clear();
    // A chosen size can be taken back, so the printer picks again.
    if (not paper_.empty())
    {
        paper_list_.append(QVariantMap{{QStringLiteral("media"), QString{}},
                                       {QStringLiteral("label"), tr("Wie der Drucker es vorgibt")},
                                       {QStringLiteral("borderless"), false}});
    }
    for (const auto &size : paper_)
    {
        paper_list_.append(QVariantMap{{QStringLiteral("media"), QString::fromStdString(size.media)},
                                       {QStringLiteral("label"), QString::fromStdString(size.label)},
                                       {QStringLiteral("borderless"), size.borderless}});
    }
    Q_EMIT printersChanged();
    // A size saved by its options only is found in the new list.
    Q_EMIT paperSizeChanged();
}

void AdminBoxModel::choosePaper(const QString &media)
{
    const auto wanted = media.toStdString();
    if (wanted.empty())
    {
        printer_.options.clear();
        paper_media_.clear();
        Q_EMIT draftChanged();
        Q_EMIT paperSizeChanged();
        return;
    }
    const auto paper = std::ranges::find(paper_, wanted, &PaperSize::media);
    if (paper == paper_.end())
    {
        return;
    }
    printer_.options = paper->options;
    paper_media_ = wanted;
    Q_EMIT draftChanged();
    Q_EMIT paperSizeChanged();
}

EspHomeModel *AdminBoxModel::esphome()
{
    return &esphome_;
}

StorageTargetModel *AdminBoxModel::storage()
{
    return &storage_;
}

QStringList AdminBoxModel::buzzerIds() const
{
    return buzzer_ids_;
}

AdminSection *AdminBoxModel::printerSection()
{
    return &printer_section_;
}

AdminSection *AdminBoxModel::storageSection()
{
    return &storage_section_;
}

AdminSection *AdminBoxModel::buzzerSection()
{
    return &buzzer_section_;
}

AdminSection *AdminBoxModel::networkSection()
{
    return &network_section_;
}

AdminSection *AdminBoxModel::boxSection()
{
    return &box_section_;
}

void AdminBoxModel::followBuzzers()
{
    auto ids = esphome_.buzzerIds();
    if (ids != buzzer_ids_)
    {
        buzzer_ids_ = std::move(ids);
        Q_EMIT buzzerIdsChanged();
    }
}

BoxSettings AdminBoxModel::draft() const
{
    auto box = draft_;
    box.esphome = esphome_.devices();
    box.storage = storage_.targets();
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
    esphome_.setDevices(saved.esphome);
    storage_.setTargets(saved.storage);
    // It says that the draft changed, for all of it.
    resetPrinter(saved);
}

void AdminBoxModel::resetPrinter(const BoxSettings &saved)
{
    printer_enabled_ = saved.printer.has_value();
    printer_ = saved.printer.value_or(PrinterSettings{});
    // A paper size that was saved names its media, and the lists are read again when the page shows.
    const auto media = printer_.options.find("media");
    paper_media_ = media != printer_.options.end() ? media->second : std::string{};
    // The sizes were read for the printer as it was, so they are read again for the saved one.
    setPaper({}, {});
    Q_EMIT draftChanged();
    if (paper_wanted_)
    {
        refreshPaper();
    }
}

void AdminBoxModel::resetStorage(const BoxSettings &saved)
{
    storage_.setTargets(saved.storage);
    Q_EMIT draftChanged();
}

void AdminBoxModel::resetBuzzers(const BoxSettings &saved)
{
    esphome_.setDevices(saved.esphome);
    Q_EMIT draftChanged();
}

void AdminBoxModel::resetNetwork(const BoxSettings &saved)
{
    wifi_enabled_ = saved.wifi.has_value();
    wifi_ = saved.wifi.value_or(WifiSettings{});
    download_enabled_ = saved.phone_download.has_value();
    download_ = saved.phone_download.value_or(PhoneDownloadSettings{});
    Q_EMIT draftChanged();
}

void AdminBoxModel::resetKeepPhotos(const BoxSettings &saved)
{
    draft_.keep_photos_on_camera = saved.keep_photos_on_camera;
    Q_EMIT draftChanged();
}

bool AdminBoxModel::changed(const BoxSettings &saved) const
{
    auto edited = draft();
    edited.admin_pin = saved.admin_pin;
    return edited != saved;
}

void AdminBoxModel::adoptSavedPin(const std::string &pin)
{
    draft_.admin_pin = pin;
}

void AdminBoxModel::adoptSavedEvent(const BoxSettings &saved)
{
    draft_.current_event = saved.current_event;
    draft_.admin_pin = saved.admin_pin;
}
} // namespace Pbox::Ui
