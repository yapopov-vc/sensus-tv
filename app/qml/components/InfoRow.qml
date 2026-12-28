// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme

Item {
    property string label: ""
    property string value: ""
    property color tint: Theme.text
    width: parent ? parent.width : 0
    height: 48
    Text {
        anchors.verticalCenter: parent.verticalCenter
        text: parent.label
        color: Theme.textDim
        font.family: Theme.font
        font.pixelSize: Theme.sizeSmall
    }
    Text {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        text: parent.value
        color: parent.tint
        font.family: Theme.font
        font.pixelSize: Theme.sizeSmall
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
}
