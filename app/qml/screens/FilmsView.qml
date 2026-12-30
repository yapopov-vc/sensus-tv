// SPDX-License-Identifier: GPL-3.0-or-later
// Films and series from the user's playlists. The list does not promise seek or MP4 playback.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../js/vod.js" as Vod
import "../components"

Item {
    id: view
    clip: true
    property var films: []
    property var rows: Vod.library(films)
    property var openSeries: null
    property var card: null
    signal watch(var film)
    signal addPlaylist()

    function showCard(film) {
        card = film;
    }

    ListView {
        id: list
        anchors.fill: parent
        visible: !view.card && !view.openSeries
        clip: true
        model: view.rows
        header: Item {
            width: list.width
            height: view.rows.length === 0 ? 220 : 8
            Column {
                visible: view.rows.length === 0
                x: Theme.pad
                y: 36
                width: parent.width - 2 * Theme.pad
                spacing: 18
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: "Фильмов пока нет. Добавьте свой плейлист или библиотеку своего сервера."
                    color: Theme.textDim
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeBody
                }
                SensusButton {
                    label: "Добавить плейлист"
                    primary: true
                    onTapped: view.addPlaylist()
                }
            }
        }
        delegate: Rectangle {
            width: list.width
            height: 96
            color: rowArea.pressed ? Theme.bgPressed : "transparent"
            Column {
                anchors.left: parent.left
                anchors.leftMargin: Theme.pad
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Text {
                    width: parent.width
                    text: modelData.title
                    elide: Text.ElideRight
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeBody
                }
                Text {
                    width: parent.width
                    text: modelData.detail + (modelData.group ? "  " + modelData.group : "")
                    elide: Text.ElideRight
                    color: Theme.textDim
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeSmall
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
            MouseArea {
                id: rowArea
                anchors.fill: parent
                onClicked: {
                    if (modelData.kind === "series")
                        view.openSeries = modelData;
                    else
                        view.showCard(modelData.film);
                }
            }
        }
    }

    ListView {
        id: episodes
        anchors.fill: parent
        visible: !!view.openSeries && !view.card
        clip: true
        model: view.openSeries ? view.openSeries.episodes : []
        header: Rectangle {
            width: episodes.width
            height: 72
            color: Theme.bg
            SensusButton {
                x: Theme.pad
                y: 8
                width: 180
                label: "К списку"
                onTapped: view.openSeries = null
            }
            Text {
                anchors.left: parent.left
                anchors.leftMargin: 210
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                text: view.openSeries ? view.openSeries.title : ""
                elide: Text.ElideRight
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.sizeBody
            }
        }
        delegate: Rectangle {
            width: episodes.width
            height: 96
            color: epArea.pressed ? Theme.bgPressed : "transparent"
            Text {
                x: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 2 * Theme.pad
                text: modelData.title + (modelData.detail ? "\n" + modelData.detail : "")
                elide: Text.ElideRight
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.sizeBody
            }
            MouseArea {
                id: epArea
                anchors.fill: parent
                onClicked: view.showCard(modelData.film)
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: !!view.card
        color: Theme.bg
        Column {
            x: Theme.pad
            y: 28
            width: parent.width - 2 * Theme.pad
            spacing: 16
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: view.card ? view.card.name : ""
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.sizeLarge
            }
            Text {
                width: parent.width
                text: view.card ? Vod.durationText(view.card.duration) : ""
                visible: text !== ""
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeBody
            }
            Text {
                width: parent.width
                text: view.card ? (view.card.sourceName || "") : ""
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                visible: view.card && Vod.refusal(view.card.url) !== ""
                text: view.card ? Vod.refusal(view.card.url) : ""
                color: Theme.warn
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            SensusButton {
                label: "Смотреть"
                primary: true
                onTapped: if (view.card) view.watch(view.card)
            }
            SensusButton {
                label: "К списку"
                onTapped: view.card = null
            }
        }
    }
}
