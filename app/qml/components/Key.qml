// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    id: key
    property string label: ""
    property int pixels: Theme.sizeBody
    property color tint: Theme.text
    signal tapped()
    height: 62
    radius: 4
    color: area.pressed ? Theme.accentDim : Theme.surface
    border.width: 1
    border.color: Theme.line
    Text {
        anchors.centerIn: parent
        text: key.label
        color: key.tint
        font.family: Theme.font
        font.pixelSize: key.pixels
    }
    MouseArea { id: area; anchors.fill: parent; onClicked: key.tapped() }
}
