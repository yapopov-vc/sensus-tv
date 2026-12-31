// SPDX-License-Identifier: GPL-3.0-or-later
// "Sources → Add": three ways to add an own playlist, and the packs that are one tap away.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Rectangle {
    id: page
    property var packs: []          // [{packId, title, detail}] not added yet
    signal back()
    signal byUrl()
    signal byUsb()
    signal byPhone()
    signal packTapped(string packId)
    color: Theme.bg
    clip: true

    PageHeader { id: header; width: parent.width; title: "Добавить плейлист"; onBack: page.back() }

    Flickable {
        x: 0
        y: header.height
        width: parent.width
        height: parent.height - header.height
        contentHeight: column.height + 2 * Theme.pad
        clip: true
        Column {
            id: column
            x: Theme.pad
            y: Theme.pad
            width: parent.width - 2 * Theme.pad
            spacing: 16

            Row {
                spacing: 16
                SensusButton {
                    objectName: "byUrl"
                    width: (column.width - 32) / 3; height: 210
                    glyph: "\u2328"; label: "Адрес"; sublabel: "M3U по ссылке"
                    onTapped: page.byUrl()
                }
                SensusButton {
                    objectName: "byUsb"
                    width: (column.width - 32) / 3; height: 210
                    glyph: "\u21e9"; label: "Флешка"; sublabel: "Файл M3U или sources.json"
                    onTapped: page.byUsb()
                }
                SensusButton {
                    objectName: "byPhone"
                    width: (column.width - 32) / 3; height: 210
                    glyph: "\u25a6"; label: "Телефон"; sublabel: "QR-код"
                    onTapped: page.byPhone()
                }
            }

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: "Вы сами отвечаете за плейлисты, которые добавляете. Добавляйте только легальные источники: эфир вещателей, свой медиасервер, плейлист своего провайдера."
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeTiny
            }

            Text {
                visible: page.packs.length > 0
                height: 48
                verticalAlignment: Text.AlignBottom
                text: "ПАКЕТЫ В ОДНО КАСАНИЕ"
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeTiny
            }
            Repeater {
                model: page.packs
                Rectangle {
                    width: column.width
                    height: (modelData.title.length > 22 || modelData.detail.length > 28) ? 196 : Theme.row + 8
                    radius: Theme.radius
                    color: Theme.bgRaised
                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: 20
                        anchors.right: addPack.left
                        anchors.rightMargin: Theme.gap
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4
                        Text { width: parent.width; text: modelData.title; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.sizeBody }
                        Text { width: parent.width; text: modelData.detail; wrapMode: Text.WordWrap; maximumLineCount: 4; elide: Text.ElideRight; color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.sizeTiny }
                    }
                    SensusButton {
                        id: addPack
                        objectName: "addPack-" + modelData.packId
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        width: 190
                        primary: true
                        label: "Добавить"
                        pixels: Theme.sizeSmall
                        onTapped: page.packTapped(modelData.packId)
                    }
                }
            }
        }
    }
}
