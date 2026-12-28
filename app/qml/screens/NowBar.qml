// SPDX-License-Identifier: GPL-3.0-or-later
// Channel, programme now, and the controls the steering-wheel keys also drive.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Rectangle {
    id: bar
    property string number: ""
    property string channelName: ""
    property string programme: ""
    property bool paused: false
    property bool favorite: false
    property bool compact: false            // the widget on the home screen
    property bool testBadge: false          // the test override is on: shown here too, as the unit draws its video over the page
    signal previous()
    signal next()
    signal playPause()
    signal toggleFavorite()
    signal expand()
    height: 96
    color: Theme.bgRaised

    Text {
        id: num
        x: Theme.pad
        anchors.verticalCenter: parent.verticalCenter
        width: 56
        text: bar.number
        color: Theme.accent
        font.family: Theme.font
        font.pixelSize: Theme.sizeLarge
    }
    Column {
        anchors.left: num.right
        anchors.right: controls.left
        anchors.rightMargin: Theme.gap
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            text: bar.channelName !== "" ? bar.channelName : "Нет канала"
            elide: Text.ElideRight
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.sizeBody
        }
        Text {
            width: parent.width
            visible: bar.testBadge
            text: "ТЕСТ: видео без учёта движения"
            elide: Text.ElideRight
            color: "#ff5fd2"
            font.family: Theme.font
            font.pixelSize: Theme.sizeTiny
        }
        Text {
            width: parent.width
            text: bar.programme
            visible: text !== "" && !bar.testBadge
            elide: Text.ElideRight
            color: Theme.textDim
            font.family: Theme.font
            font.pixelSize: Theme.sizeTiny
        }
    }
    Row {
        id: controls
        anchors.right: parent.right
        anchors.rightMargin: Theme.gap
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        SensusButton { visible: !bar.compact; width: 80; flat: true; glyph: bar.favorite ? "\u2605" : "\u2606"; pixels: 30; onTapped: bar.toggleFavorite() }
        SensusButton { objectName: "prev"; width: 88; glyph: "\u23ee"; pixels: 30; onTapped: bar.previous() }
        SensusButton { objectName: "playPause"; width: 88; glyph: bar.paused ? "\u25b6" : "\u23f8"; pixels: 30; onTapped: bar.playPause() }
        SensusButton { objectName: "next"; width: 88; glyph: "\u23ed"; pixels: 30; onTapped: bar.next() }
        SensusButton { objectName: "expand"; visible: bar.compact; width: 88; glyph: "\u2922"; pixels: 30; onTapped: bar.expand() }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
}
