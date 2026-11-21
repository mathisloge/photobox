// SPDX-FileCopyrightText: 2026 Mathis Logemann <mathis.opensource@tuta.io>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Qt.labs.StyleKit
import QtQuick.Layouts

// One storage target: how to reach it, whom to log in as and how many photos wait for it.
ColumnLayout {
    id: row

    required property var admin
    required property int index
    required property var model
    required property string targetId
    required property string url
    required property string user
    required property string password
    required property string caFile
    required property bool saved
    // The page's section tells which fields hold an unsaved edit, by the row's place.
    property var changedFields: []
    // Empty for a target that does not run, such as one that is new or could not be built.
    readonly property var waiting: row.admin.status.targetWaiting[row.targetId]
    property string copyProblem: ""

    signal removeAsked(int row, bool saved)

    function isChanged(field) {
        return row.changedFields.includes("storage[" + row.index + "]" + field);
    }

    function problem(field) {
        return row.admin.fieldProblems["storage[" + row.index + "]" + field] ?? "";
    }

    RowLayout {
        // The upload queue names a target by its id, so a saved one keeps it.
        ColumnLayout {
            Layout.preferredWidth: 160
            FieldLabel {
                objectName: "idLabel"
                text: qsTr("Name")
                changed: row.isChanged(".id")
            }
            TextField {
                objectName: "targetId"
                Layout.fillWidth: true
                text: row.targetId
                readOnly: row.saved
                onTextEdited: row.model.targetId = text
                // The model refuses an id that is empty or taken, so the field goes back to what it holds.
                onEditingFinished: text = Qt.binding(() => row.targetId)
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            FieldLabel {
                objectName: "urlLabel"
                text: qsTr("Adresse")
                changed: row.isChanged(".webdav.url")
            }
            TextField {
                objectName: "targetUrl"
                Layout.fillWidth: true
                placeholderText: "https://cloud.example.org/remote.php/dav/files/anna/Fotobox"
                text: row.url
                onTextEdited: row.model.url = text
            }
        }
        Button {
            objectName: "removeTarget"
            Layout.alignment: Qt.AlignBottom
            text: qsTr("Entfernen")
            StyleVariation.variations: ["danger"]
            onClicked: row.removeAsked(row.index, row.saved)
        }
    }
    FieldProblem {
        objectName: "idProblem"
        Layout.fillWidth: true
        text: row.problem(".id")
    }
    FieldProblem {
        objectName: "urlProblem"
        Layout.fillWidth: true
        text: row.problem(".webdav.url")
    }
    RowLayout {
        ColumnLayout {
            Layout.fillWidth: true
            FieldLabel {
                objectName: "userLabel"
                text: qsTr("Benutzer")
                changed: row.isChanged(".webdav.user")
            }
            TextField {
                objectName: "targetUser"
                Layout.fillWidth: true
                text: row.user
                onTextEdited: row.model.user = text
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            FieldLabel {
                objectName: "passwordLabel"
                text: qsTr("Passwort")
                changed: row.isChanged(".webdav.password")
            }
            TextField {
                objectName: "targetPassword"
                Layout.fillWidth: true
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                text: row.password
                onTextEdited: row.model.password = text
            }
        }
    }
    FieldProblem {
        objectName: "userProblem"
        Layout.fillWidth: true
        text: row.problem(".webdav.user")
    }
    FieldProblem {
        objectName: "passwordProblem"
        Layout.fillWidth: true
        text: row.problem(".webdav.password")
    }
    RowLayout {
        FilePickButton {
            objectName: "pickCertificate"
            admin: row.admin
            place: 1
            nameFilters: [qsTr("Zertifikate (*.pem *.crt)")]
            text: qsTr("Zertifikat wählen …")
            onClicked: row.copyProblem = ""
            onCopied: relativePath => row.model.caFile = relativePath
            onCopyFailed: message => row.copyProblem = message
        }
        // The name comes from a file on a stick, so it is never read as markup.
        FieldLabel {
            objectName: "certificate"
            Layout.fillWidth: true
            changed: row.isChanged(".webdav.ca_file")
            text: row.caFile !== "" ? row.caFile : qsTr("Zertifikate des Systems")
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
        }
        Button {
            objectName: "clearCertificate"
            text: qsTr("Zurücksetzen")
            visible: row.caFile !== ""
            onClicked: row.model.caFile = ""
        }
    }
    FieldProblem {
        objectName: "copyProblem"
        Layout.fillWidth: true
        text: row.copyProblem
    }
    FieldProblem {
        objectName: "certificateProblem"
        Layout.fillWidth: true
        text: row.problem(".webdav.ca_file")
    }
    RowLayout {
        Label {
            objectName: "waiting"
            Layout.fillWidth: true
            text: row.waiting !== undefined ? qsTr("%1 Fotos warten").arg(row.waiting) : qsTr("Dieses Ziel arbeitet nicht, der Status sagt warum")
            visible: row.saved
        }
        Button {
            objectName: "resend"
            text: qsTr("Erneut senden")
            // A target that does not run has no queue to add to.
            enabled: row.saved && row.waiting !== undefined
            onClicked: row.admin.box.storage.resend(row.index)
        }
    }
}
