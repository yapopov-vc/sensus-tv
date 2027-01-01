// SPDX-License-Identifier: GPL-3.0-or-later
// Settings. The test override is hidden until a long press on the version line.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Flickable {
    id: view
    property string version: ""
    property bool revealed: false
    property bool testOverride: false
    signal revealTest()
    signal testOverrideToggled()
    signal diagnosticsTapped()
    signal sendLogsTapped()

    contentHeight: column.height
    clip: true

    Column {
        id: column
        width: view.width

        Rectangle {
            objectName: "diagnostics"
            width: parent.width
            height: 80
            color: diagArea.pressed ? Theme.bgPressed : "transparent"
            Column {
                anchors.left: parent.left
                anchors.leftMargin: Theme.pad
                anchors.right: chevron.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text { width: parent.width; text: "Диагностика"; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.sizeBody }
                Text { width: parent.width; text: "Сигнал движения машины и решение «видео / звук»"; elide: Text.ElideRight; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.sizeTiny }
            }
            Text {
                id: chevron
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                text: "\u203a"
                color: Theme.textDim
                font.pixelSize: 48
            }
            MouseArea { id: diagArea; anchors.fill: parent; onClicked: view.diagnosticsTapped() }
            Rectangle { anchors.bottom: parent.bottom; x: Theme.pad; width: parent.width - 2 * Theme.pad; height: 1; color: Theme.line }
        }

        Rectangle {
            objectName: "sendLogs"
            width: parent.width
            height: 80
            color: logsArea.pressed ? Theme.bgPressed : "transparent"
            Column {
                anchors.left: parent.left
                anchors.leftMargin: Theme.pad
                anchors.right: logsChevron.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text { width: parent.width; text: "Отправить логи"; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.sizeBody }
                Text { width: parent.width; text: "view.log и view.1.log, на стоянке и без просмотра"; elide: Text.ElideRight; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.sizeTiny }
            }
            Text {
                id: logsChevron
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                text: "\u203a"
                color: Theme.textDim
                font.pixelSize: 48
            }
            MouseArea { id: logsArea; anchors.fill: parent; onClicked: view.sendLogsTapped() }
            Rectangle { anchors.bottom: parent.bottom; x: Theme.pad; width: parent.width - 2 * Theme.pad; height: 1; color: Theme.line }
        }

        Rectangle {
            objectName: "testOverrideRow"
            visible: view.revealed
            width: parent.width
            height: visible ? 104 : 0
            color: "#1f1420"
            Rectangle { width: 6; height: parent.height; color: "#ff5fd2" }
            Column {
                anchors.left: parent.left
                anchors.leftMargin: Theme.pad
                anchors.right: toggle.left
                anchors.rightMargin: Theme.gap
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text { width: parent.width; text: "Тест: видео без учёта движения"; elide: Text.ElideRight; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.sizeBody }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: "Только для проверки в машине. Видео идёт при любом сигнале машины и до первого сигнала."
                    color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.sizeTiny
                }
            }
            Switch {
                id: toggle
                objectName: "testOverrideSwitch"
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                checked: view.testOverride
                onToggled: view.testOverrideToggled()
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
        }

        Item {
            objectName: "version"
            width: parent.width
            height: 72
            Text {
                x: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                text: "Sensus TV " + view.version + " \u00b7 GPL-3.0-or-later"
                color: versionArea.pressed ? Theme.text : Theme.textFaint
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            MouseArea {
                id: versionArea
                anchors.fill: parent
                onPressAndHold: view.revealTest()
            }
        }
    }
}
