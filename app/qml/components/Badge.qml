// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    property string label: ""
    property color tint: Theme.warn
    visible: label !== ""
    width: badgeText.width + 28
    height: 40
    radius: 20
    color: "#cc000000"
    border.width: 1
    border.color: tint
    Text {
        id: badgeText
        anchors.centerIn: parent
        text: parent.label
        color: parent.tint
        font.family: Theme.font
        font.pixelSize: Theme.sizeTiny
    }
}
