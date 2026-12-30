// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    id: tabs
    property var labels: []
    property int current: 0
    signal picked(int index)
    height: 72
    color: Theme.bg

    Row {
        anchors.fill: parent
        Repeater {
            model: tabs.labels
            Rectangle {
                objectName: "tab" + index
                width: tabs.width / tabs.labels.length
                height: tabs.height
                color: area.pressed ? Theme.bgPressed : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: modelData
                    color: index === tabs.current ? Theme.text : Theme.textDim
                    font.family: Theme.font
                    font.pixelSize: tabs.labels.length > 4 ? Theme.sizeSmall : Theme.sizeBody
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 48
                    height: 4
                    radius: 2
                    color: Theme.accent
                    visible: index === tabs.current
                }
                MouseArea { id: area; anchors.fill: parent; onClicked: tabs.picked(index) }
            }
        }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
}
