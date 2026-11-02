// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QAbstractListModel>
#include <QStringList>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include <Pbox/Settings/Settings.hpp>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Pbox::Ui
{
/**
 * The ESPHome devices the admin edits, as a copy of the box's.
 *
 * Sessions name their buzzers by id, so a saved device keeps its id. A new
 * one may still be renamed until it is applied. Nothing here is saved until
 * the admin applies the box.
 */
class EspHomeModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by AdminBoxModel")
    /// Whether the draft has a light ring. The box only uses one, so the page offers no second.
    Q_PROPERTY(bool hasLight READ hasLight NOTIFY hasLightChanged FINAL)

  public:
    enum Role
    {
        DeviceIdRole = Qt::UserRole + 1,
        /// 0 a buzzer, 1 the light ring around the camera.
        KindRole,
        UrlRole,
        /// Whether the box has the device saved, so its id can no longer change.
        SavedRole,
    };

    using QAbstractListModel::QAbstractListModel;

    /// Takes the saved devices, which all keep their ids from now on.
    void setDevices(std::vector<EspHomeSettings> devices);
    const std::vector<EspHomeSettings> &devices() const noexcept;
    /// The ids of the buzzers, in the order the admin sees them.
    QStringList buzzerIds() const;
    bool hasLight() const;

    /**
     * A new device with the first free id, "buzzer-<n>" for a buzzer or "licht" for the light ring.
     *
     * An id that was saved stays taken until the next apply, so a device added
     * in the same draft never looks saved. After that it is free again.
     * A second light ring is refused.
     */
    Q_INVOKABLE void add(int kind);
    Q_INVOKABLE void remove(int row);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    /// Refuses a new id for a saved device, an id that is taken, an empty id and an empty URL.
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

  Q_SIGNALS:
    /// A device left the draft. Sessions drop it from their buzzers.
    void removed(const std::string &id);
    /// A device that was not saved yet got another id. Sessions follow it.
    void renamed(const std::string &from, const std::string &to);
    void hasLightChanged();

  private:
    bool taken(std::string_view id) const;
    void followLight();

    bool has_light_{false};
    std::vector<EspHomeSettings> devices_;
    std::set<std::string, std::less<>> saved_ids_;
};
} // namespace Pbox::Ui
