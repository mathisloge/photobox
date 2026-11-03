// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QImage>
#include <QQuickImageProvider>
#include <QString>
#include <cstdint>
#include <mutex>
#include <Pbox/Imaging/Image.hpp>

namespace Pbox::Ui
{
/**
 * Serves the admin's collage preview to QML as `image://collage-preview/<n>`.
 *
 * It keeps only the newest preview. The number changes with each one, so
 * QML loads it anew. Qt may ask from a loader thread, so access is locked.
 */
class CollagePreviewProvider : public QQuickImageProvider
{
  public:
    static constexpr auto kProviderId = "collage-preview";

    CollagePreviewProvider();

    /// Throws ImagingError for a broken JPEG.
    void store(const EncodedImage &preview);
    /// The address QML shows the newest preview under.
    QString source() const;

    QImage requestImage(const QString &id, QSize *size, const QSize &requested_size) override;

  private:
    mutable std::mutex mutex_;
    QImage image_;
    std::uint64_t number_{0};
};
} // namespace Pbox::Ui
