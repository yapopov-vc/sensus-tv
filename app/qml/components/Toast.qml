// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    id: toast
    function show(message) {
        label.text = message;
        opacity = 1;
        hide.restart();
    }
    width: label.width + 56
    height: 64
    radius: 32
    color: "#ee2a2a2a"
    border.width: 1
    border.color: Theme.lineStrong
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 250 } }
    Text {
        id: label
        objectName: "toast"
        anchors.centerIn: parent
        color: Theme.text
        font.family: Theme.font
        font.pixelSize: Theme.sizeSmall
    }
    Timer { id: hide; interval: 2500; onTriggered: toast.opacity = 0 }
}
