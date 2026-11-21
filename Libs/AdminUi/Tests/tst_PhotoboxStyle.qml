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

    // Declared up front, because a variation did not reach a button the test created later.
    Column {
        y: 300
        spacing: 8

        Button {
            id: primaryOn
            text: "Übernehmen"
            StyleVariation.variations: ["primary"]
        }
        Button {
            id: primaryOff
            text: "Übernehmen"
            enabled: false
            StyleVariation.variations: ["primary"]
        }
        Button {
            id: dangerOn
            text: "Entfernen"
            StyleVariation.variations: ["danger"]
        }
        Button {
            id: dangerOff
            text: "Entfernen"
            enabled: false
            StyleVariation.variations: ["danger"]
        }
    }

    // Delegates and loaded items are made after the style, as the save bar's and the session cards' buttons are.
    Row {
        y: 560
        spacing: 8

        Repeater {
            id: madeLater
            model: ["primary", "danger"]
            delegate: Button {
                required property string modelData
                text: modelData
                StyleVariation.variations: [modelData]
            }
        }
    }

    StyleReader {
        id: spinBoxStyle
        controlType: StyleReader.SpinBox
    }

    StyleReader {
        id: comboBoxStyle
        controlType: StyleReader.ComboBox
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

    // The arrows are ink on the button, never on a filled square of the accent.
    function test_the_arrows_of_spin_and_combo_boxes_are_ink_on_nothing() {
        for (const reader of [spinBoxStyle, comboBoxStyle]) {
            compare(reader.indicator.foreground.color.a, 0, `${reader.controlType} fills its arrow`);
            verify(Qt.colorEqual(reader.indicator.foreground.image.color, look.ink), `${reader.controlType} arrow colour`);
            verify(reader.indicator.foreground.width >= 18 && reader.indicator.foreground.width <= 24);
        }
    }

    // A main action or a removal that cannot be taken now must look so.
    function test_a_disabled_primary_or_danger_button_looks_disabled() {
        tryVerify(() => dangerOff.width > 0);
        // One grab of the whole test, because a button's own grab is taken at its place in its parent.
        const shot = grabImage(testCase);
        // The border, and for primary the background, sit on the button's left edge.
        const colourAt = (button, x) => {
            const point = button.mapToItem(testCase, x, button.height / 2);
            return shot.pixel(point.x, point.y);
        };
        for (const [variation, enabled, disabled] of [["primary", primaryOn, primaryOff], ["danger", dangerOn, dangerOff]]) {
            const sameEdge = Qt.colorEqual(colourAt(enabled, 1), colourAt(disabled, 1));
            const sameFill = Qt.colorEqual(colourAt(enabled, 10), colourAt(disabled, 10));
            verify(!(sameEdge && sameFill), `${variation} looks the same when disabled`);
        }
    }

    // A button made by a delegate or a loader looks like one written into the page.
    function test_a_button_made_later_takes_its_variation() {
        tryVerify(() => madeLater.count === 2 && madeLater.itemAt(1).width > 0);
        const shot = grabImage(testCase);
        const colourAt = (button, x) => {
            const point = button.mapToItem(testCase, x, button.height / 2);
            return shot.pixel(point.x, point.y);
        };
        verify(Qt.colorEqual(colourAt(madeLater.itemAt(0), 10), colourAt(primaryOn, 10)), "primary fill");
        verify(Qt.colorEqual(colourAt(madeLater.itemAt(1), 1), colourAt(dangerOn, 1)), "danger border");
        verify(Qt.colorEqual(madeLater.itemAt(1).contentItem.color, dangerOn.contentItem.color), "danger text");
    }
}
