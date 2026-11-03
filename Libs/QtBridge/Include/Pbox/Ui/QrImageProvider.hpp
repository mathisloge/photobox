// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QImage>
#include <QQuickImageProvider>
#include <QString>

namespace Pbox::Ui
{
/**
 * Draws QR codes for QML as `image://qr/<id>`.
 *
 * The id is the code's text as base64url, so any text fits in the image's
 * address. The core makes the code, and this only draws it: one pixel per
 * module with a light border of four modules, which QML scales up without
 * smoothing. It keeps nothing, so Qt's loader threads may call it at once.
 *
 * The id holds the text in a readable form, such as the Wi-Fi password, so a
 * source must never be logged.
 */
class QrImageProvider : public QQuickImageProvider
{
  public:
    static constexpr auto kProviderId = "qr";

    QrImageProvider();

    /// The image address QML shows the text's code under.
    static QString source(const QString &text);

    /// A null image for a text too long for any code.
    QImage requestImage(const QString &id, QSize *size, const QSize &requested_size) override;
};
} // namespace Pbox::Ui
