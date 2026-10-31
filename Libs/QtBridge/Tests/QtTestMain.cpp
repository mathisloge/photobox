// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QGuiApplication>
#include <catch2/catch_session.hpp>

int main(int argc, char *argv[])
{
    // Tests run without a display, including when CTest lists them.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    const QGuiApplication app{argc, argv};
    return Catch::Session().run(argc, argv);
}
