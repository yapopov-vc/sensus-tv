// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    id: button
    property string label: ""
    property string sublabel: ""
    property string glyph: ""
    property int pixels: Theme.sizeBody
    property bool primary: false
    property bool live: true
    property bool flat: false
    signal tapped()

    width: 200
    height: Theme.touch
    radius: Theme.radius
    color: area.pressed && live ? (primary ? Theme.accentDim : Theme.bgPressed) : (flat ? "transparent" : primary ? Theme.accent : Theme.surface)
    border.width: flat || primary ? 0 : 1
    border.color: Theme.lineStrong
    opacity: live ? 1 : 0.4

    Column {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.gap
        spacing: 4
        Text {
            width: parent.width
            visible: button.glyph !== ""
            text: button.glyph
            horizontalAlignment: Text.AlignHCenter
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: button.label === "" ? button.pixels + 8 : Theme.sizeLarge + 8
        }
        Text {
            width: parent.width
            visible: button.label !== ""
            text: button.label
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: button.pixels
        }
        Text {
            width: parent.width
            visible: button.sublabel !== ""
            text: button.sublabel
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: Theme.textDim
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
    }
    MouseArea { id: area; anchors.fill: parent; onClicked: if (button.live) button.tapped() }
}
