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
    property int maxHeight: 720
    property var maxHeights: [480, 576, 720, 1080]
    signal revealTest()
    signal maxHeightPicked(int picked)
    signal testOverrideToggled()
    signal diagnosticsTapped()

    contentHeight: column.height
    clip: true

    Column {
        id: column
        width: view.width

        Rectangle {
            objectName: "diagnostics"
            width: parent.width
            height: 88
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

        Item {
            objectName: "maxHeight"
            width: parent.width
            height: 132
            Column {
                x: Theme.pad
                y: 12
                width: parent.width - 2 * Theme.pad
                spacing: 2
                Text { text: "Максимальное разрешение"; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.sizeBody }
                Text {
                    width: parent.width
                    text: "Экран показывает видео в 748×421. 1080p пока не проверено в машине."
                    elide: Text.ElideRight
                    color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.sizeTiny
                }
            }
            Row {
                x: Theme.pad
                y: 72
                width: parent.width - 2 * Theme.pad
                spacing: 8
                Repeater {
                    model: view.maxHeights
                    Rectangle {
                        objectName: "maxHeight" + modelData
                        width: (parent.width - 3 * 8) / 4
                        height: 48
                        radius: 24
                        color: modelData === view.maxHeight ? Theme.accent : (pickArea.pressed ? Theme.bgPressed : Theme.surface)
                        Text {
                            anchors.centerIn: parent
                            text: modelData + "p"
                            color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.sizeSmall
                        }
                        MouseArea { id: pickArea; anchors.fill: parent; onClicked: view.maxHeightPicked(modelData) }
                    }
                }
            }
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
            height: 76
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
