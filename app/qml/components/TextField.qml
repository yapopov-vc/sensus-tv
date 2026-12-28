// SPDX-License-Identifier: GPL-3.0-or-later
// A field filled by our own Keyboard, not by the system input method.
import QtQuick 2.0
import "../js/theme.js" as Theme

Item {
    id: field
    property string label: ""
    property string value: ""
    property string placeholder: ""
    property bool active: false
    signal activated()
    height: 76

    Text {
        id: caption
        text: field.label
        color: field.active ? Theme.accent : Theme.textDim
        font.family: Theme.font
        font.pixelSize: Theme.sizeTiny
    }
    Rectangle {
        anchors.top: caption.bottom
        anchors.topMargin: 4
        width: parent.width
        height: 48
        radius: Theme.radius
        color: Theme.bgRaised
        border.width: field.active ? 2 : 1
        border.color: field.active ? Theme.accent : Theme.lineStrong
        clip: true
        Text {
            id: shown
            anchors.verticalCenter: parent.verticalCenter
            x: 16
            width: parent.width - 32
            text: field.value !== "" ? field.value : field.placeholder
            elide: Text.ElideLeft
            color: field.value !== "" ? Theme.text : Theme.textFaint
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall + 1
        }
        Rectangle {
            visible: field.active
            x: field.value === "" ? 16 : shown.x + Math.min(shown.paintedWidth, shown.width) + 2
            anchors.verticalCenter: parent.verticalCenter
            width: 2; height: 32
            color: Theme.accent
            SequentialAnimation on opacity {
                running: field.active
                loops: Animation.Infinite
                NumberAnimation { from: 1; to: 0; duration: 500 }
                NumberAnimation { from: 0; to: 1; duration: 500 }
            }
        }
        MouseArea { anchors.fill: parent; onClicked: field.activated() }
    }
}
