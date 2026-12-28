// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    id: button
    property string label: ""
    property string sublabel: ""
    property string glyph: ""
    property int pixels: Theme.sizeBody
    // The unit's "Sans" font has no media-control or star glyphs: they drew as empty boxes.
    // ASCII marks are in every font the IHU ships.
    readonly property string mark: glyph === "\u23ee" ? "|<" : glyph === "\u23ed" ? ">|" :
        glyph === "\u23f8" ? "||" : glyph === "\u25b6" ? ">" :
        glyph === "\u2605" || glyph === "\u2606" ? "*" :
        glyph === "\u2328" ? "Aa" : glyph === "\u21e9" ? "USB" :
        glyph === "\u25a6" ? "QR" : glyph === "\u2715" ? "x" :
        glyph === "\u2922" ? "[]" : glyph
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
            text: button.mark
            horizontalAlignment: Text.AlignHCenter
            color: Theme.text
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
