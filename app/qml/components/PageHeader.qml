// SPDX-License-Identifier: GPL-3.0-or-later
// The title row of a sub-page, like the stock Sensus sub-menus: back arrow, title, thin line.
import QtQuick 2.0
import "../js/theme.js" as Theme

Item {
    id: header
    property string title: ""
    signal back()
    height: 88
    z: 1
    // Qt 5.1 Flickable clip can paint the first line under this bar; keep it opaque and above the page.
    Rectangle { anchors.fill: parent; color: Theme.bg }

    Rectangle {
        id: backButton
        width: 88; height: parent.height
        color: backArea.pressed ? Theme.bgPressed : "transparent"
        Text {
            anchors.centerIn: parent
            text: "\u2039"
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: 64
        }
        MouseArea { id: backArea; objectName: "back"; anchors.fill: parent; onClicked: header.back() }
    }
    Text {
        anchors.left: backButton.right
        anchors.right: parent.right
        anchors.rightMargin: Theme.pad
        anchors.verticalCenter: parent.verticalCenter
        text: header.title
        elide: Text.ElideRight
        color: Theme.text
        font.family: Theme.font
        font.pixelSize: Theme.sizeTitle
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
}
