// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Item {
    id: view
    clip: true
    property var channels: []           // [{key, name, group, sourceName, favorite, now}]
    property string currentKey: ""
    property string filter: ""          // "" all, "\u2605" favorites, or a group
    property bool offerGuide: false
    signal picked(int index)
    signal favoriteToggled(int index)
    signal guideWanted()
    signal addPlaylist()

    function groupList() {
        var seen = {}, out = ["", "\u2605"];
        for (var i = 0; i < channels.length; i++) {
            var g = channels[i].group;
            if (g && !seen[g]) {
                seen[g] = true;
                out.push(g);
            }
        }
        return out;
    }
    function visibleIndexes() {
        var out = [];
        for (var i = 0; i < channels.length; i++) {
            var c = channels[i];
            if (filter === "" || (filter === "\u2605" && c.favorite) || c.group === filter)
                out.push(i);
        }
        return out;
    }
    function currentRow() {
        var rows = visibleIndexes();
        for (var i = 0; i < rows.length; i++)
            if (channels[rows[i]].key === currentKey)
                return i;
        return -1;
    }
    onCurrentKeyChanged: { var r = currentRow(); if (r >= 0) list.positionViewAtIndex(r, ListView.Contain); }

    SensusButton {
        visible: view.offerGuide
        x: Theme.pad
        y: 8
        width: 220
        label: "Программа"
        onTapped: view.guideWanted()
    }

    ListView {
        id: chips
        x: 0
        y: view.offerGuide ? 72 : 0
        width: parent.width
        height: 64
        z: 1
        orientation: ListView.Horizontal
        spacing: 10
        header: Item { width: Theme.pad - 10; height: 1 }
        footer: Item { width: Theme.pad - 10; height: 1 }
        clip: true
        model: view.groupList()
        delegate: Rectangle {
            height: 64
            y: 0
            width: Math.max(80, chipText.width + 36)
            radius: 24
            color: modelData === view.filter ? Theme.accent : (chipArea.pressed ? Theme.bgPressed : Theme.surface)
            Text {
                id: chipText
                anchors.centerIn: parent
                text: modelData === "" ? "Все" : modelData === "\u2605" ? "Избр." : modelData
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            MouseArea { id: chipArea; anchors.fill: parent; onClicked: view.filter = modelData }
        }
    }

    ListView {
        id: list
        objectName: "channelList"
        x: 0
        y: chips.y + chips.height
        width: parent.width
        height: parent.height - y
        clip: true
        model: view.visibleIndexes()
        delegate: Rectangle {
            property var ch: view.channels[modelData]
            property bool current: ch.key === view.currentKey
            width: list.width
            height: 96
            color: rowArea.pressed ? Theme.bgPressed : current ? "#14263a" : "transparent"
            Rectangle { visible: parent.current; width: 6; height: parent.height; color: Theme.accent }
            Text {
                id: num
                x: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                width: 56
                text: modelData + 1
                color: parent.current ? Theme.accent : Theme.textFaint
                font.family: Theme.font
                font.pixelSize: Theme.sizeBody
            }
            Column {
                anchors.left: num.right
                anchors.right: star.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text {
                    width: parent.width
                    text: ch.name
                    elide: Text.ElideRight
                    color: current ? Theme.accent : Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeBody
                }
                Text {
                    width: parent.width
                    text: ch.now ? ch.now : (ch.group ? ch.group + " \u00b7 " : "") + ch.sourceName
                    elide: Text.ElideRight
                    color: Theme.textDim
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeTiny
                }
            }
            MouseArea { id: rowArea; anchors.fill: parent; onClicked: view.picked(modelData) }
            Rectangle {
                id: star
                anchors.right: parent.right
                width: 88; height: parent.height
                color: starArea.pressed ? Theme.bgPressed : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "Избр."
                    color: ch.favorite ? Theme.warn : Theme.textFaint
                    font.pixelSize: 34
                }
                MouseArea { id: starArea; anchors.fill: parent; onClicked: view.favoriteToggled(modelData) }
            }
            Rectangle { anchors.bottom: parent.bottom; x: Theme.pad; width: parent.width - 2 * Theme.pad; height: 1; color: Theme.line }
        }
        Column {
            anchors.centerIn: parent
            width: parent.width - 2 * Theme.pad
            visible: list.count === 0
            spacing: 16
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: view.filter === "\u2605" ? "В избранном пусто. Нажмите «Избр.» у строки." : "Каналов нет."
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            SensusButton {
                visible: view.filter !== "\u2605"
                anchors.horizontalCenter: parent.horizontalCenter
                width: 280
                primary: true
                label: "Добавить плейлист"
                onTapped: view.addPlaylist()
            }
        }
    }
}
