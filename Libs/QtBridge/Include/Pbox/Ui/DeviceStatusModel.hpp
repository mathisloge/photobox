// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractListModel>
#include <QVariantList>
#include <QVariantMap>
#include <vector>
#include <Pbox/Box/DeviceStatus.hpp>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Pbox::Ui
{
/// The rows of the admin's status page, one per device.
class DeviceStatusModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminViewModel")
    /// The health of the buzzers and the light ring by id, as HealthRole gives it. Their ids are unique among them.
    Q_PROPERTY(QVariantMap peripheralHealth READ peripheralHealth NOTIFY peripheralHealthChanged FINAL)
    /// How many photos wait for each storage target that runs, by id.
    Q_PROPERTY(QVariantMap targetWaiting READ targetWaiting NOTIFY targetWaitingChanged FINAL)
    /// The DeviceKind numbers with a device in Error, each once and in the kind's order, so each page finds its own.
    Q_PROPERTY(QVariantList errorKinds READ errorKinds NOTIFY errorKindsChanged FINAL)

  public:
    enum Role
    {
        NameRole = Qt::UserRole + 1,
        /// The DeviceKind's number, which the page names.
        KindRole,
        /// 0 connecting, 1 ok, 2 error.
        HealthRole,
        DetailRole,
    };

    using QAbstractListModel::QAbstractListModel;

    /// Changes only what changed, so the page does not flicker on every report.
    void setRows(std::vector<DeviceStatus> rows);
    QVariantMap peripheralHealth() const;
    QVariantMap targetWaiting() const;
    QVariantList errorKinds() const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

  Q_SIGNALS:
    void peripheralHealthChanged();
    void targetWaitingChanged();
    void errorKindsChanged();

  private:
    void replaceRows(std::vector<DeviceStatus> rows);
    /// Builds errorKinds() from the rows and says so when it changed.
    void updateErrorKinds();

    std::vector<DeviceStatus> rows_;
    QVariantMap peripheral_health_;
    QVariantMap target_waiting_;
    QVariantList error_kinds_;
};
} // namespace Pbox::Ui
