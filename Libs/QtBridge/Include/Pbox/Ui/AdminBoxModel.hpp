// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QObject>
#include <QString>
#include <QVariantList>
#include <Pbox/Settings/Settings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Pbox::Ui
{
/**
 * A copy of the box layer for the admin's device pages to edit.
 *
 * Nothing here is saved. AdminViewModel::apply() hands draft() to the
 * controller, and reset() brings back what was saved. A switched off Wi-Fi
 * or download keeps its fields, so switching it on again brings them back.
 * Lives on the GUI thread.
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
    /// The box's IPv4 addresses, each a map of interface and ipv4, read by refreshAddresses().
    Q_PROPERTY(QVariantList addresses READ addresses NOTIFY addressesChanged FINAL)

  public:
    explicit AdminBoxModel(QObject *parent = nullptr);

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

    /// Reads the box's addresses again, such as after a cable was plugged in.
    Q_INVOKABLE void refreshAddresses();
    /// Points the download QR code at one of the addresses, with the port the box listens on.
    Q_INVOKABLE void useAddress(const QString &ipv4);

    /// The box layer as edited, with the PIN the box has now.
    BoxSettings draft() const;
    /// Brings back what was saved.
    void reset(const BoxSettings &saved);
    /// Whether anything but the PIN differs from what was saved. The PIN has its own way in.
    bool changed(const BoxSettings &saved) const;
    /// Keeps the draft's PIN in step after the PIN alone was saved, so the other edits stay.
    void setPin(const std::string &pin);

  Q_SIGNALS:
    void draftChanged();
    void addressesChanged();

  private:
    BoxSettings draft_;
    // Kept apart from the draft, so a switched off block keeps its fields.
    bool wifi_enabled_{false};
    WifiSettings wifi_;
    bool download_enabled_{false};
    PhoneDownloadSettings download_;
    QVariantList addresses_;
};
} // namespace Pbox::Ui
