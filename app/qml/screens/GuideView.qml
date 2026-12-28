// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick 2.0
import "../js/theme.js" as Theme

Item {
    id: view
    property string channelName: ""
    property var programmes: []         // [{start, stop, title}] of the current channel, from now on
    property real now: 0
    property bool hasGuide: false

    function hhmm(t) {
        var d = new Date(t);
        return (d.getHours() < 10 ? "0" : "") + d.getHours() + ":" + (d.getMinutes() < 10 ? "0" : "") + d.getMinutes();
    }

    ListView {
        id: list
        objectName: "guideList"
        anchors.fill: parent
        clip: true
        model: view.programmes
        header: Item {
            width: list.width
            height: 56
            Text {
                x: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                text: view.channelName !== "" ? "Программа: " + view.channelName : "Программа"
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
        }
        delegate: Rectangle {
            property bool live: modelData.start <= view.now && modelData.stop > view.now
            width: list.width
            height: 84
            color: live ? "#14263a" : "transparent"
            Rectangle { visible: parent.live; width: 6; height: parent.height; color: Theme.accent }
            Text {
                id: time
                x: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                width: 110
                text: view.hhmm(modelData.start)
                color: live ? Theme.accent : Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeBody
            }
            Column {
                anchors.left: time.right
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                Text {
                    width: parent.width
                    text: modelData.title
                    elide: Text.ElideRight
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeBody
                }
                Rectangle {
                    visible: live
                    width: parent.width
                    height: 4
                    color: Theme.line
                    Rectangle {
                        height: parent.height
                        color: Theme.accent
                        width: parent.width * Math.max(0, Math.min(1, (view.now - modelData.start) / Math.max(1, modelData.stop - modelData.start)))
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; x: Theme.pad; width: parent.width - 2 * Theme.pad; height: 1; color: Theme.line }
        }
    }
    Text {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.pad
        visible: view.programmes.length === 0
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: view.hasGuide ? "Нет программы для этого канала на ближайшее время." :
            "Для этого источника нет программы передач. Укажите адрес XMLTV при добавлении своего плейлиста."
        color: Theme.textDim
        font.family: Theme.font
        font.pixelSize: Theme.sizeSmall
    }
}
