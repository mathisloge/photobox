// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Qt.labs.StyleKit
import Photobox.Admin

TestCase {
    id: testCase
    StyleKit.style: PhotoboxStyle { id: look }
    name: "PhotoboxStyle"
    when: windowShown
    visible: true
    width: 600
    height: 600

    Component {
        id: buttonComponent
        Button {}
    }

    Component {
        id: textFieldComponent
        TextField {}
    }

    Component {
        id: comboBoxComponent
        ComboBox {}
    }

    Component {
        id: spinBoxComponent
        SpinBox {}
    }

    Component {
        id: switchComponent
        Switch {}
    }

    Component {
        id: checkBoxComponent
        CheckBox {}
    }

    Component {
        id: sliderComponent
        Slider {}
    }

    Component {
        id: delegateComponent
        ItemDelegate {}
    }

    Component {
        id: labelComponent
        Label {}
    }

    Component {
        id: plainComponent
        PlainButton {}
    }

    // The style lays the indicators and handles out after the control is shown, so they are polled for.
    function test_controls_are_big_enough() {
        for (const component of [buttonComponent, textFieldComponent, comboBoxComponent, spinBoxComponent]) {
            const control = createTemporaryObject(component, testCase);
            verify(control.implicitHeight >= 56, `${control} is ${control.implicitHeight} high`);
        }
        const spin = createTemporaryObject(spinBoxComponent, testCase);
        tryVerify(() => spin.up.indicator.width >= 56);
        for (const component of [switchComponent, checkBoxComponent]) {
            const control = createTemporaryObject(component, testCase);
            tryVerify(() => control.indicator.height >= 40);
        }
        const slider = createTemporaryObject(sliderComponent, testCase);
        tryVerify(() => slider.handle.height >= 40);
        const delegate = createTemporaryObject(delegateComponent, testCase);
        compare(delegate.implicitHeight, 52);
    }

    function test_a_plain_import_stays_unstyled() {
        const plain = createTemporaryObject(plainComponent, testCase);
        verify(plain.implicitHeight < 56);
    }

    function test_labels_get_no_control_padding() {
        const label = createTemporaryObject(labelComponent, testCase);
        compare(label.topPadding, 0);
        compare(label.bottomPadding, 0);
        compare(label.leftPadding, 0);
        compare(label.rightPadding, 0);
    }

    function test_the_box_colours() {
        verify(Qt.colorEqual(look.paper, "#F2E9DC"));
        verify(Qt.colorEqual(look.ink, "#2B1D17"));
        verify(Qt.colorEqual(look.accent, "#C2185B"));
        verify(Qt.colorEqual(look.alarm, "#C62828"));
    }
}
