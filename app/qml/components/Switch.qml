// SPDX-License-Identifier: GPL-3.0-or-later
// An on/off switch like the stock Sensus settings.
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    id: sw
    property bool checked: false
    signal toggled()
    width: 104
    height: 56
    radius: 28
    color: checked ? Theme.accent : Theme.bgPressed
    border.width: 1
    border.color: checked ? Theme.accent : Theme.lineStrong
    Rectangle {
        width: 44; height: 44; radius: 22
        y: 6
        x: sw.checked ? sw.width - width - 6 : 6
        color: "#ffffff"
        Behavior on x { NumberAnimation { duration: 150 } }
    }
    MouseArea { anchors.fill: parent; onClicked: sw.toggled() }
}
