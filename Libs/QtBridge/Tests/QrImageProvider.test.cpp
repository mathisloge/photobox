// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QImage>
#include <QSize>
#include <QString>
#include <Pbox/Core/QrCode.hpp>
#include <Pbox/Ui/QrImageProvider.hpp>
#include <catch2/catch_test_macros.hpp>

using Pbox::Ui::QrImageProvider;

namespace
{
// The id is what follows "image://qr/" in the source.
QString idOf(const QString &source)
{
    return source.mid(QStringLiteral("image://qr/").size());
}
} // namespace

TEST_CASE("a code is drawn with its border", "[qt][qr]")
{
    QrImageProvider provider;
    QSize size;
    const auto image = provider.requestImage(idOf(QrImageProvider::source(QStringLiteral("HELLO"))), &size, {});
    REQUIRE(image.size() == QSize{29, 29});
    REQUIRE(size == QSize{29, 29});
    // The border is light, the finder's corner dark, and its separator light again.
    REQUIRE(qGray(image.pixel(0, 0)) == 255);
    REQUIRE(qGray(image.pixel(4, 4)) == 0);
    REQUIRE(qGray(image.pixel(11, 11)) == 255);
}

TEST_CASE("the source carries the text to the code", "[qt][qr]")
{
    QrImageProvider provider;
    const QString text = QStringLiteral(R"(WIFI:T:WPA;S:a\;b;P:x;;)");
    const auto image = provider.requestImage(idOf(QrImageProvider::source(text)), nullptr, {});
    const auto code = Pbox::encodeQr(text.toStdString());
    REQUIRE(code.has_value());
    REQUIRE(image.width() == code->size + 8);
    for (int y = 0; y < code->size; ++y)
    {
        for (int x = 0; x < code->size; ++x)
        {
            REQUIRE((qGray(image.pixel(x + 4, y + 4)) == 0) == code->dark(x, y));
        }
    }
}

TEST_CASE("any Wi-Fi name reaches the code byte for byte", "[qt][qr]")
{
    QrImageProvider provider;
    const QString text = QStringLiteral("WIFI:T:nopass;S:Café 📷;;");
    const auto image = provider.requestImage(idOf(QrImageProvider::source(text)), nullptr, {});
    const auto code = Pbox::encodeQr(text.toStdString());
    REQUIRE(code.has_value());
    REQUIRE(image.width() == code->size + 8);
    for (int y = 0; y < code->size; ++y)
    {
        for (int x = 0; x < code->size; ++x)
        {
            REQUIRE((qGray(image.pixel(x + 4, y + 4)) == 0) == code->dark(x, y));
        }
    }
}

// Qt writes the address of an image it does not get into the log, and this address holds the Wi-Fi password.
TEST_CASE("a text too long for a code still gives an image", "[qt][qr]")
{
    QrImageProvider provider;
    const auto image = provider.requestImage(idOf(QrImageProvider::source(QString(3000, u'x'))), nullptr, {});
    REQUIRE_FALSE(image.isNull());
}
