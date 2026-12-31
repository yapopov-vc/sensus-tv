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

    // The shown rows are rebuilt once when the channel list or the filter changes.
    // A JavaScript array of about 11000 indexes used directly as a ListView model
    // faulted the Qt 5.1 engine when the watch screen closed onto this list.
    property var shown: []
    property var groups: ["", "\u2605"]
    function rebuildShown() {
        var seen = {}, nextGroups = ["", "\u2605"], nextShown = [];
        for (var i = 0; i < channels.length; i++) {
            var c = channels[i];
            var g = c.group;
            if (g && !seen[g]) {
                seen[g] = true;
                nextGroups.push(g);
            }
            if (filter === "" || (filter === "\u2605" && c.favorite) || c.group === filter)
                nextShown.push(i);
        }
        groups = nextGroups;
        shown = nextShown;
    }
    function currentRow() {
        for (var i = 0; i < shown.length; i++)
            if (channels[shown[i]] && channels[shown[i]].key === currentKey)
                return i;
        return -1;
    }
    onChannelsChanged: rebuildShown()
    onFilterChanged: rebuildShown()
    onCurrentKeyChanged: placeTimer.restart()
    Component.onCompleted: rebuildShown()
    Timer {
        id: placeTimer
        interval: 0
        onTriggered: {
            var r = view.currentRow();
            if (r >= 0) list.positionViewAtIndex(r, ListView.Contain);
        }
    }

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
        model: view.groups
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
        model: view.shown.length
        delegate: Rectangle {
            property int channelIndex: view.shown[index]
            property var ch: view.channels[channelIndex]
            property bool current: ch && ch.key === view.currentKey
            width: list.width
            height: 96
            color: rowArea.pressed ? Theme.bgPressed : current ? "#14263a" : "transparent"
            Rectangle { visible: parent.current; width: 6; height: parent.height; color: Theme.accent }
            Text {
                id: num
                x: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                width: 56
                text: channelIndex + 1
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
                    text: ch ? ch.name : ""
                    elide: Text.ElideRight
                    color: current ? Theme.accent : Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeBody
                }
                Text {
                    width: parent.width
                    text: !ch ? "" : (ch.now ? ch.now : (ch.group ? ch.group + " \u00b7 " : "") + ch.sourceName)
                    elide: Text.ElideRight
                    color: Theme.textDim
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeTiny
                }
            }
            MouseArea { id: rowArea; anchors.fill: parent; onClicked: view.picked(channelIndex) }
            Rectangle {
                id: star
                anchors.right: parent.right
                anchors.rightMargin: 8
                width: 112; height: parent.height
                color: starArea.pressed ? Theme.bgPressed : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "Избр."
                    color: ch && ch.favorite ? Theme.warn : Theme.textFaint
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeSmall
                }
                MouseArea { id: starArea; anchors.fill: parent; onClicked: view.favoriteToggled(channelIndex) }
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
