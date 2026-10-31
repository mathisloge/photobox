// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QImage>
#include <QQuickImageProvider>
#include <cstdint>
#include <map>
#include <mutex>
#include <Pbox/Imaging/Image.hpp>

namespace Pbox::Ui
{
/**
 * Serves capture previews to QML as image://pbox-preview/<id>.
 *
 * It keeps only the two newest previews, which covers the one on screen and
 * the one fading in. Qt may ask for images from a loader thread, so access is
 * locked.
 */
class PreviewImageProvider : public QQuickImageProvider
{
  public:
    static constexpr auto kProviderId = "pbox-preview";

    PreviewImageProvider();

    /// Takes ownership of the pixels without copying them.
    void store(std::uint64_t id, PixelBuffer image);

    QImage requestImage(const QString &id, QSize *size, const QSize &requested_size) override;

  private:
    std::mutex mutex_;
    std::map<std::uint64_t, QImage> images_;
};
} // namespace Pbox::Ui
