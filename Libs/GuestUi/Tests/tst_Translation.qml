// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest

TestCase {
    name: "Translation"

    // The strings live in the screens that show them, so the tests name those screens.
    function test_one_copy_and_two_copies_read_right() {
        compare(qsTranslate("PrintBlock", "%n Kopien · Druck in %1 s", "", 1).arg(4), "1 Kopie · Druck in 4 s");
        compare(qsTranslate("PrintBlock", "%n Kopien · Druck in %1 s", "", 2).arg(4), "2 Kopien · Druck in 4 s");
    }

    function test_copies_on_their_way_read_right() {
        compare(qsTranslate("PrintBlock", "%n Kopien werden gedruckt …", "", 1), "1 Kopie wird gedruckt …");
        compare(qsTranslate("PrintBlock", "%n Kopien werden gedruckt …", "", 2), "2 Kopien werden gedruckt …");
    }

    function test_seconds_read_right() {
        compare(qsTranslate("NextRoundNote", "Nächste Runde in %n s", "", 1), "Nächste Runde in 1 s");
        compare(qsTranslate("NextRoundNote", "Nächste Runde in %n s", "", 20), "Nächste Runde in 20 s");
    }
}
