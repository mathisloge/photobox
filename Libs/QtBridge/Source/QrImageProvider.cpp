// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Pbox/Ui/QrImageProvider.hpp"
#include <QByteArray>
#include <string_view>
#include <Pbox/Core/QrCode.hpp>

namespace Pbox::Ui
{
namespace
{
// The standard asks for a light border of four modules, or phones may not find the code.
constexpr int kQuietZone = 4;
constexpr auto kEncoding = QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;
} // namespace

QrImageProvider::QrImageProvider()
    : QQuickImageProvider{QQuickImageProvider::Image}
{}

QString QrImageProvider::source(const QString &text)
{
    return QStringLiteral("image://%1/%2")
        .arg(QLatin1StringView{kProviderId}, QString::fromLatin1(text.toUtf8().toBase64(kEncoding)));
}

QImage QrImageProvider::requestImage(const QString &id, QSize *size, const QSize & /*requested_size*/)
{
    const auto text = QByteArray::fromBase64(id.toLatin1(), kEncoding);
    const auto code = encodeQr(std::string_view{text.constData(), static_cast<std::size_t>(text.size())});
    // Qt writes the address of an image it does not get into the log, and this address may hold
    // the Wi-Fi password. So a code that cannot be drawn is an empty white image instead.
    if (not code.has_value())
    {
        QImage empty{1, 1, QImage::Format_Grayscale8};
        empty.fill(255);
        if (size != nullptr)
        {
            *size = empty.size();
        }
        return empty;
    }
    const int side = code->size + 2 * kQuietZone;
    QImage image{side, side, QImage::Format_Grayscale8};
    image.fill(255);
    for (int y = 0; y < code->size; ++y)
    {
        auto *line = image.scanLine(y + kQuietZone);
        for (int x = 0; x < code->size; ++x)
        {
            if (code->dark(x, y))
            {
                line[x + kQuietZone] = 0;
            }
        }
    }
    if (size != nullptr)
    {
        *size = image.size();
    }
    return image;
}
} // namespace Pbox::Ui
