// SPDX-License-Identifier: GPL-3.0-or-later
// Films and series from the user's playlists. Resume is offered only for an MP4 with a saved place.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../js/vod.js" as Vod
import "../components"

Item {
    id: view
    clip: true
    property var films: []
    property string mode: "films"
    property var rows: Vod.only(Vod.library(films), mode === "series" ? "series" : "film")
    property var openSeries: null
    property var card: null
    property var playingFilm: null
    signal watch(var film)
    signal resume(var film)
    signal addPlaylist()
    signal channelsWanted()
    function closeBrowse() {
        card = null;
        openSeries = null;
    }
    property var places: ({})
    function resumeMs(key) {
        return places && places[key] ? places[key] : 0;
    }

    function showCard(film) {
        card = film;
    }

    // Next episode changes the film that is playing. The card left behind must be that film,
    // not the episode that was opened first. Leaving playback returns to the list.
    onPlayingFilmChanged: {
        if (!playingFilm) {
            card = null;
            return;
        }
        var series = !!Vod.seriesOf(playingFilm);
        if ((mode === "series") !== series)
            return;
        card = playingFilm;
        if (series && !openSeries) {
            var list = rows;
            for (var i = 0; i < list.length; i++) {
                if (list[i].kind === "series" && list[i].title === Vod.seriesOf(playingFilm).title)
                    openSeries = list[i];
            }
        }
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
                    text: view.mode === "series" ? "Сериалов пока нет. Серия попадает сюда, когда в названии есть сезон или серия." : "Фильмов пока нет. Добавьте свой плейлист или библиотеку своего сервера."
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
                onTapped: {
                    view.openSeries = null;
                    if (view.mode === "series")
                        view.channelsWanted();
                }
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
                onClicked: {
                    if (Vod.refusal(modelData.film.url) !== "")
                        view.showCard(modelData.film);
                    else
                        view.watch(modelData.film);
                }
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
                label: "Продолжить"
                visible: view.card && Vod.fileFilm(view.card.url) && view.resumeMs(view.card.key) > 0
                onTapped: if (view.card) view.resume(view.card)
            }
            SensusButton {
                label: "К списку"
                onTapped: {
                    view.card = null;
                    if (view.mode === "series")
                        view.channelsWanted();
                }
            }
        }
    }
}
