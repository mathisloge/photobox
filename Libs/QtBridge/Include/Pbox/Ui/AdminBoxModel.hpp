// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <optional>
#include <Pbox/Box/AdminRequests.hpp>
#include <Pbox/Box/DeviceStatusBoard.hpp>
#include <Pbox/Settings/Settings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>
#include "AdminSection.hpp"
#include "BoxPartSection.hpp"
#include "EspHomeModel.hpp"
#include "GuiTasks.hpp"
#include "StorageTargetModel.hpp"

namespace Pbox::Ui
{
/**
 * A copy of the box layer for the admin's device pages to edit.
 *
 * Nothing here is saved. A page's section saves its own part of draft(),
 * AdminViewModel::apply() still hands the whole draft to the controller, and
 * reset() brings back what was saved. A switched off Wi-Fi
 * or download keeps its fields, so switching it on again brings them back.
 * The printer lists come from the box and arrive later. Lives on the
 * GUI thread. The controller must be shut down before this model is
 * destroyed, because the lists it still waits for complete then.
 */
class AdminBoxModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminViewModel")
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled WRITE setWifiEnabled NOTIFY draftChanged FINAL)
    Q_PROPERTY(QString wifiSsid READ wifiSsid WRITE setWifiSsid NOTIFY draftChanged FINAL)
    /// Shown in plain text, because guests see it in the join code anyway.
    Q_PROPERTY(QString wifiPassword READ wifiPassword WRITE setWifiPassword NOTIFY draftChanged FINAL)
    Q_PROPERTY(bool downloadEnabled READ downloadEnabled WRITE setDownloadEnabled NOTIFY draftChanged FINAL)
    /// What the download QR code points at, such as "http://192.168.4.1:8080".
    Q_PROPERTY(QString downloadAddress READ downloadAddress WRITE setDownloadAddress NOTIFY draftChanged FINAL)
    Q_PROPERTY(int downloadPort READ downloadPort WRITE setDownloadPort NOTIFY draftChanged FINAL)
    /// Whether the camera keeps the photos on its card after loading them.
    Q_PROPERTY(bool keepPhotosOnCamera READ keepPhotosOnCamera WRITE setKeepPhotosOnCamera NOTIFY draftChanged FINAL)
    /// The box's IPv4 addresses, each a map of interface and ipv4, read by refreshAddresses().
    Q_PROPERTY(QVariantList addresses READ addresses NOTIFY addressesChanged FINAL)
    Q_PROPERTY(bool printerEnabled READ printerEnabled WRITE setPrinterEnabled NOTIFY draftChanged FINAL)
    /// A CUPS queue name, or an IPP address typed in for a printer CUPS does not know.
    Q_PROPERTY(QString printerDestination READ printerDestination WRITE setPrinterDestination NOTIFY draftChanged FINAL)
    /// The CUPS queues, each a map of name, description and isDefault, read by refreshPrinters().
    Q_PROPERTY(QVariantList printerQueues READ printerQueues NOTIFY printersChanged FINAL)
    /// The chosen printer's paper sizes, each a map of media, label and borderless. The first leaves it to the printer.
    Q_PROPERTY(QVariantList paperSizes READ paperSizes NOTIFY printersChanged FINAL)
    /// The media of the chosen paper size, or empty when the printer picks.
    Q_PROPERTY(QString paperSize READ paperSize NOTIFY paperSizeChanged FINAL)
    /// Why the paper sizes could not be read, or empty.
    Q_PROPERTY(QString printerProblem READ printerProblem NOTIFY printersChanged FINAL)
    /// The buzzers and the light ring as edited.
    Q_PROPERTY(Pbox::Ui::EspHomeModel *esphome READ esphome CONSTANT FINAL)
    /// The storage targets as edited.
    Q_PROPERTY(Pbox::Ui::StorageTargetModel *storage READ storage CONSTANT FINAL)
    /// The ids of the buzzers as edited, which sessions pick from.
    Q_PROPERTY(QStringList buzzerIds READ buzzerIds NOTIFY buzzerIdsChanged FINAL)
    /// What the printer page saves and discards: printing on or off, the printer and its paper.
    Q_PROPERTY(Pbox::Ui::AdminSection *printerSection READ printerSection CONSTANT FINAL)
    /// What the storage page saves and discards: the storage targets.
    Q_PROPERTY(Pbox::Ui::AdminSection *storageSection READ storageSection CONSTANT FINAL)
    /// What the Wi-Fi and download page saves and discards.
    /// What the buzzer page saves and discards: the ESPHome devices. The sessions' picks are not part of it.
    Q_PROPERTY(Pbox::Ui::AdminSection *buzzerSection READ buzzerSection CONSTANT FINAL)
    Q_PROPERTY(Pbox::Ui::AdminSection *networkSection READ networkSection CONSTANT FINAL)
    /// What the Box page saves and discards: keeping the photos on the camera.
    Q_PROPERTY(Pbox::Ui::AdminSection *boxSection READ boxSection CONSTANT FINAL)

  public:
    /**
     * @param requests Where the printer lists come from.
     * @param status The devices' health, which the storage targets show.
     * @param host The menu that saves the sections. It may still be under construction.
     * @param parent The usual QObject parent.
     */
    AdminBoxModel(AdminRequests &requests, DeviceStatusBoard &status, SectionHost &host, QObject *parent = nullptr);
    AdminBoxModel(const AdminBoxModel &) = delete;
    AdminBoxModel &operator=(const AdminBoxModel &) = delete;
    AdminBoxModel(AdminBoxModel &&) = delete;
    AdminBoxModel &operator=(AdminBoxModel &&) = delete;

    bool keepPhotosOnCamera() const;
    void setKeepPhotosOnCamera(bool keep);
    bool wifiEnabled() const;
    void setWifiEnabled(bool enabled);
    QString wifiSsid() const;
    void setWifiSsid(const QString &ssid);
    QString wifiPassword() const;
    void setWifiPassword(const QString &password);
    bool downloadEnabled() const;
    void setDownloadEnabled(bool enabled);
    QString downloadAddress() const;
    void setDownloadAddress(const QString &address);
    int downloadPort() const;
    void setDownloadPort(int port);
    QVariantList addresses() const;
    bool printerEnabled() const;
    void setPrinterEnabled(bool enabled);
    QString printerDestination() const;
    /// Also asks the new printer for its paper sizes.
    void setPrinterDestination(const QString &destination);
    QVariantList printerQueues() const;
    QVariantList paperSizes() const;
    QString paperSize() const;
    QString printerProblem() const;
    EspHomeModel *esphome();
    StorageTargetModel *storage();
    QStringList buzzerIds() const;
    AdminSection *printerSection();
    AdminSection *storageSection();
    AdminSection *buzzerSection();
    AdminSection *networkSection();
    AdminSection *boxSection();

    /// Reads the box's addresses again, such as after a cable was plugged in.
    Q_INVOKABLE void refreshAddresses();
    /// Points the download QR code at one of the addresses, with the port the box listens on.
    Q_INVOKABLE void useAddress(const QString &ipv4);
    /// Asks the box for the CUPS queues and the chosen printer for its paper sizes.
    Q_INVOKABLE void refreshPrinters();
    /// Prints on one of the paper sizes from now on. Its options replace the printer's. Empty leaves it to the printer.
    Q_INVOKABLE void choosePaper(const QString &media);

    /// The box layer as edited, with the PIN the box has now.
    BoxSettings draft() const;
    /// Brings back what was saved, every part of it.
    void reset(const BoxSettings &saved);
    /// Brings back the saved printer and leaves the rest of the draft alone.
    void resetPrinter(const BoxSettings &saved);
    /// Brings back the saved storage targets and leaves the rest of the draft alone.
    void resetStorage(const BoxSettings &saved);
    /// Brings back the saved ESPHome devices and leaves the rest of the draft alone.
    void resetBuzzers(const BoxSettings &saved);
    /// Brings back the saved Wi-Fi and download and leaves the rest of the draft alone.
    void resetNetwork(const BoxSettings &saved);
    /// Brings back whether the camera keeps the photos and leaves the rest of the draft alone.
    void resetKeepPhotos(const BoxSettings &saved);
    /// Whether anything but the PIN differs from what was saved. The PIN has its own way in.
    bool changed(const BoxSettings &saved) const;
    /// Takes the PIN that was just saved on its own, so the draft's other edits stay.
    void adoptSavedPin(const std::string &pin);
    /// Takes the event the box now names and its PIN, so the draft's other edits stay and are not seen as a change.
    void adoptSavedEvent(const BoxSettings &saved);

  Q_SIGNALS:
    void draftChanged();
    void addressesChanged();
    void printersChanged();
    void paperSizeChanged();
    void buzzerIdsChanged();

  private:
    void followBuzzers();
    void refreshPaper();
    /// Asks CUPS for its printers and shows them, or why they could not be read.
    GuiTask<void> askForQueues();
    /// Asks one printer for its paper sizes. An answer for a printer that is no longer chosen is dropped.
    GuiTask<void> askForPaper(std::string destination);
    void setQueues(std::vector<PrinterQueue> queues);
    void setPaper(std::vector<PaperSize> paper, QString problem);

    AdminRequests &requests_;
    EspHomeModel esphome_;
    StorageTargetModel storage_;
    // Compared on every edit, so an edited address does not rebuild the buttons that pick buzzers.
    QStringList buzzer_ids_;
    BoxSettings draft_;
    // Kept apart from the draft, so a switched off block keeps its fields.
    bool wifi_enabled_{false};
    WifiSettings wifi_;
    bool download_enabled_{false};
    PhoneDownloadSettings download_;
    QVariantList addresses_;
    bool printer_enabled_{false};
    PrinterSettings printer_;
    std::string paper_media_;
    std::vector<PrinterQueue> queues_;
    std::vector<PaperSize> paper_;
    // Built once per change, because QML reads them on every binding update.
    QVariantList queue_list_;
    QVariantList paper_list_;
    // At most one listing of each kind waits on CUPS, so tapping refresh again queues nothing more.
    bool queues_asked_{false};
    std::optional<std::string> paper_asked_for_;
    // Set once the printer page asked for the sizes, so a reset reads them again for the saved printer.
    bool paper_wanted_{false};
    QString printer_problem_;
    // After the draft it reads.
    BoxPartSection printer_section_;
    BoxPartSection storage_section_;
    BoxPartSection buzzer_section_;
    BoxPartSection network_section_;
    BoxPartSection box_section_;
    // Last, so its flows end before anything they touch goes.
    GuiTasks tasks_;
};
} // namespace Pbox::Ui
