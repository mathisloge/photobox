// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/CollagePreviewProvider.hpp"
#include <Pbox/Imaging/Jpeg.hpp>

namespace Pbox::Ui
{
CollagePreviewProvider::CollagePreviewProvider()
    : QQuickImageProvider{QQuickImageProvider::Image}
{}

void CollagePreviewProvider::store(const EncodedImage &preview)
{
    const auto bytes = preview.bytes();
    const auto pixels = decodeJpegScaled(bytes, readJpegSize(bytes));
    const auto view = pixels.view();
    // A deep copy, because the pixels go with this function.
    QImage image{view.rgba.data(),
                 view.size.width,
                 view.size.height,
                 static_cast<qsizetype>(view.size.width) * 4,
                 QImage::Format_RGBA8888};
    auto owned = image.copy();
    const std::scoped_lock lock{mutex_};
    image_ = std::move(owned);
    ++number_;
}

QString CollagePreviewProvider::source() const
{
    const std::scoped_lock lock{mutex_};
    return QStringLiteral("image://%1/%2").arg(QLatin1StringView{kProviderId}).arg(number_);
}

QImage CollagePreviewProvider::requestImage(const QString & /*id*/, QSize *size, const QSize & /*requested_size*/)
{
    const std::scoped_lock lock{mutex_};
    if (size != nullptr)
    {
        *size = image_.size();
    }
    return image_;
}
} // namespace Pbox::Ui
