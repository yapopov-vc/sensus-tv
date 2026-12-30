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
    property bool compact: false
    property bool testBadge: false
    property bool film: false
    signal previous()
    signal next()
    signal playPause()
    signal toggleFavorite()
    signal expand()
    height: bar.testBadge && bar.programme === "Переход не удался" ? 120 : 96
    color: Theme.bgRaised

    SensusButton {
        id: expandBtn
        objectName: "expand"
        visible: bar.compact
        x: Theme.gap
        anchors.verticalCenter: parent.verticalCenter
        width: 110
        label: "Экран"
        pixels: Theme.sizeSmall
        onTapped: bar.expand()
    }
    Text {
        id: num
        x: bar.compact ? expandBtn.x + expandBtn.width + Theme.gap : Theme.pad
        anchors.verticalCenter: parent.verticalCenter
        width: bar.film ? 0 : 56
        visible: !bar.film
        text: bar.number
        color: Theme.accent
        font.family: Theme.font
        font.pixelSize: Theme.sizeLarge
    }
    Column {
        anchors.left: num.right
        anchors.leftMargin: bar.film ? (bar.compact ? expandBtn.x + expandBtn.width + Theme.gap : Theme.pad) : 0
        anchors.right: controls.left
        anchors.rightMargin: Theme.gap
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            text: bar.channelName !== "" ? bar.channelName : (bar.film ? "Нет фильма" : "Нет канала")
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.sizeBody
        }
        Text {
            width: parent.width
            visible: bar.testBadge
            text: "ТЕСТ: видео без учёта движения"
            wrapMode: Text.Wrap
            color: "#ff5fd2"
            font.family: Theme.font
            font.pixelSize: Theme.sizeTiny
        }
        Text {
            width: parent.width
            text: bar.programme
            visible: text !== "" && (!bar.testBadge || bar.programme === "Переход не удался")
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
        SensusButton { visible: !bar.compact; width: 88; flat: true; label: "Избр."; pixels: Theme.sizeTiny; onTapped: bar.toggleFavorite() }
        SensusButton { objectName: "prev"; visible: !bar.film; width: 88; label: "Пред."; pixels: Theme.sizeTiny; onTapped: bar.previous() }
        SensusButton { objectName: "playPause"; width: bar.paused ? 168 : 96; label: bar.paused ? "Продолжить" : "Пауза"; pixels: Theme.sizeTiny; onTapped: bar.playPause() }
        SensusButton { objectName: "next"; visible: !bar.film; width: 88; label: "След."; pixels: Theme.sizeTiny; onTapped: bar.next() }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
}
