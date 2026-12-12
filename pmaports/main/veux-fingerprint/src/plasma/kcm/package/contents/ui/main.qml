// SPDX-License-Identifier: BSD-2-Clause
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCMUtils

Kirigami.ScrollablePage {
    id: page
    title: "Fingerprint"

    KCMUtils.ConfigModule.buttons: KCMUtils.ConfigModule.NoAdditionalButton

    function openRename(finger) {
        renameDialog.finger = finger;
        renameField.text = kcm.fingerAlias(finger) !== "" ? kcm.fingerAlias(finger)
                                                          : kcm.fingerLabel(finger);
        renameDialog.open();
    }

    ColumnLayout {
        width: page.width
        spacing: Kirigami.Units.largeSpacing

        Kirigami.Heading {
            Layout.fillWidth: true
            text: "Fingerprint"
            level: 1
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: kcm.deviceAvailable
                  ? "Fingerprint authentication via fprintd on " + kcm.deviceName + "."
                  : "Fingerprint authentication via fprintd."
            wrapMode: Text.WordWrap
        }

        Item {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.gridUnit * 9
            Layout.preferredHeight: Kirigami.Units.gridUnit * 9

            Rectangle {
                id: scanner
                anchors.fill: parent
                radius: width / 2
                color: Kirigami.Theme.alternateBackgroundColor
                border.width: 2
                border.color: kcm.busy ? Kirigami.Theme.highlightColor
                                       : Kirigami.Theme.disabledTextColor

                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: parent.width * 0.46
                    height: width
                    source: "fingerprint"
                }

                Rectangle {
                    id: scanLine
                    width: parent.width * 0.76
                    height: 3
                    radius: 1.5
                    color: Kirigami.Theme.highlightColor
                    x: (parent.width - width) / 2
                    y: parent.height * 0.2
                    opacity: kcm.busy ? 0.95 : 0

                    SequentialAnimation on y {
                        running: kcm.busy
                        loops: Animation.Infinite
                        NumberAnimation {
                            from: scanner.height * 0.2
                            to: scanner.height * 0.78
                            duration: 850
                            easing.type: Easing.InOutQuad
                        }
                        NumberAnimation {
                            from: scanner.height * 0.78
                            to: scanner.height * 0.2
                            duration: 850
                            easing.type: Easing.InOutQuad
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            visible: kcm.busy && kcm.activeFingerLabel.length > 0
            radius: height / 2
            color: Kirigami.Theme.highlightColor
            implicitWidth: scanBadgeLabel.implicitWidth + Kirigami.Units.largeSpacing * 2
            implicitHeight: scanBadgeLabel.implicitHeight + Kirigami.Units.smallSpacing

            QQC2.Label {
                id: scanBadgeLabel
                anchors.centerIn: parent
                text: "Scanning: " + kcm.activeFingerLabel
                color: Kirigami.Theme.highlightedTextColor
                font.bold: true
            }
        }

        QQC2.ProgressBar {
            Layout.fillWidth: true
            from: 0
            to: 100
            value: kcm.progress
            indeterminate: kcm.busy && kcm.mode === "verify"
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: kcm.statusText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            font.bold: true
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: kcm.instruction
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: kcm.detail
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            opacity: 0.8
        }

        QQC2.Label {
            Layout.fillWidth: true
            visible: kcm.fingerPresent && kcm.busy
            text: "Finger detected on the reader"
            horizontalAlignment: Text.AlignHCenter
            opacity: 0.8
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Kirigami.Theme.disabledTextColor
            opacity: 0.35
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: kcm.enrolledFingers.length === 0
                  ? "No fingerprints enrolled for " + kcm.username
                  : "Enrolled fingerprints for " + kcm.username
            font.bold: true
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: kcm.enrolledFingers

            delegate: QQC2.ItemDelegate {
                Layout.fillWidth: true
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing

                    Kirigami.Icon {
                        source: "fingerprint"
                        implicitWidth: Kirigami.Units.iconSizes.small
                        implicitHeight: Kirigami.Units.iconSizes.small
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        QQC2.Label {
                            Layout.fillWidth: true
                            text: kcm.fingerLabel(modelData)
                            font.bold: true
                        }

                        QQC2.Label {
                            Layout.fillWidth: true
                            text: modelData
                            opacity: 0.65
                        }
                    }

                    QQC2.ToolButton {
                        text: "Rename"
                        enabled: !kcm.busy
                        onClicked: page.openRename(modelData)
                    }

                    QQC2.ToolButton {
                        text: "Delete"
                        enabled: !kcm.busy
                        onClicked: {
                            deleteDialog.finger = modelData;
                            deleteDialog.open();
                        }
                    }
                }
            }
        }

        QQC2.Button {
            Layout.fillWidth: true
            visible: kcm.enrolledFingers.length > 0 && !kcm.busy
            text: "Delete all fingerprints"
            onClicked: deleteAllDialog.open()
        }

        QQC2.Label {
            Layout.fillWidth: true
            visible: kcm.enrolledFingers.length > 0 && !kcm.busy
            text: "This reader supports one enrolled fingerprint per user. "
                  + "Delete it first if you want to enroll the finger again."
            wrapMode: Text.WordWrap
            opacity: 0.75
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            QQC2.Button {
                Layout.fillWidth: true
                text: "Add fingerprint"
                enabled: !kcm.busy && kcm.deviceAvailable
                         && kcm.enrolledFingers.length === 0
                onClicked: kcm.enroll()
            }

            QQC2.Button {
                Layout.fillWidth: true
                text: "Verify fingerprint"
                enabled: !kcm.busy && kcm.deviceAvailable
                         && kcm.enrolledFingers.length > 0
                onClicked: kcm.verify()
            }

            QQC2.Button {
                Layout.fillWidth: true
                visible: kcm.busy
                text: "Cancel"
                onClicked: kcm.cancel()
            }
        }

        RowLayout {
            Layout.fillWidth: true

            QQC2.Button {
                Layout.fillWidth: true
                visible: !kcm.busy
                text: "Refresh"
                onClicked: kcm.refresh()
            }

            QQC2.Button {
                Layout.fillWidth: true
                visible: !kcm.busy
                text: "Release reader"
                onClicked: kcm.resetReader()
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: "This page uses the standard fprintd service. "
                  + "Fingerprint templates stay in fprintd's root-only store; "
                  + "this page never reads them. The veux FPC1542 driver is the "
                  + "hardware backend below fprintd."
            wrapMode: Text.WordWrap
            opacity: 0.75
        }

        Item {
            Layout.fillHeight: true
        }
    }

    QQC2.Dialog {
        id: renameDialog
        title: "Rename fingerprint"
        modal: true
        width: Math.min(page.width * 0.9, Kirigami.Units.gridUnit * 24)
        property string finger

        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            QQC2.Label {
                Layout.fillWidth: true
                text: "Display name for " + kcm.fingerLabel(renameDialog.finger)
                wrapMode: Text.WordWrap
            }

            QQC2.TextField {
                id: renameField
                Layout.fillWidth: true
                placeholderText: "For example: Right index"
                selectByMouse: true
            }

            QQC2.Label {
                Layout.fillWidth: true
                text: "This changes the name shown here only. fprintd still "
                      + "records the fingerprint as " + renameDialog.finger + "."
                wrapMode: Text.WordWrap
                opacity: 0.7
            }
        }

        standardButtons: QQC2.Dialog.Ok | QQC2.Dialog.Cancel
        onAccepted: kcm.setFingerAlias(renameDialog.finger, renameField.text)
    }

    QQC2.Dialog {
        id: deleteDialog
        title: "Delete fingerprint?"
        modal: true
        width: Math.min(page.width * 0.9, Kirigami.Units.gridUnit * 24)
        property string finger

        contentItem: QQC2.Label {
            text: "Remove " + kcm.fingerLabel(deleteDialog.finger)
                  + " from fprintd for " + kcm.username + "?"
            wrapMode: Text.WordWrap
        }

        standardButtons: QQC2.Dialog.Ok | QQC2.Dialog.Cancel
        onAccepted: kcm.deleteFinger(deleteDialog.finger)
    }

    QQC2.Dialog {
        id: deleteAllDialog
        title: "Delete all fingerprints?"
        modal: true
        width: Math.min(page.width * 0.9, Kirigami.Units.gridUnit * 24)

        contentItem: QQC2.Label {
            text: "Remove every enrolled fingerprint for " + kcm.username
                  + "? The Linux password will still work."
            wrapMode: Text.WordWrap
        }

        standardButtons: QQC2.Dialog.Ok | QQC2.Dialog.Cancel
        onAccepted: kcm.deleteAllFingers()
    }
}
