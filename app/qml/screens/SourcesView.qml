// SPDX-License-Identifier: GPL-3.0-or-later
// The user's sources and the packs that are one tap away.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Item {
    id: view
    clip: true
    property var rows: []       // [{sid, title, detail, kind: "source"|"pack", removable, packId, section}]
    onRowsChanged: {
        rowModel.clear();
        for (var i = 0; i < rows.length; i++)
            rowModel.append(rows[i]);
    }
    ListModel { id: rowModel }
    signal addTapped()
    signal packTapped(string packId)
    signal removeTapped(string sourceId)
    // Opening the tab must show the installed sources, not a leftover scroll position.
    onVisibleChanged: if (visible) list.positionViewAtBeginning()

    SensusButton {
        id: addSource
        objectName: "addSource"
        x: Theme.pad
        y: 16
        width: parent.width - 2 * Theme.pad
        height: Theme.touch
        primary: true
        label: "+  Добавить свой плейлист"
        onTapped: view.addTapped()
    }
    ListView {
        id: list
        objectName: "sourceList"
        x: 0
        y: 104
        width: parent.width
        height: parent.height - 104
        clip: true
        model: rowModel
        section.property: "section"
        section.delegate: Item {
            width: list.width
            height: 48
            Text {
                x: Theme.pad
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                text: section
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeTiny
                font.capitalization: Font.AllUppercase
            }
        }
        delegate: Rectangle {
            width: list.width
            height: (model.title.length > 22 || model.detail.length > 28) ? 196 : Theme.row
            color: "transparent"
            Column {
                anchors.left: parent.left
                anchors.leftMargin: Theme.pad
                anchors.right: action.left
                anchors.rightMargin: Theme.gap
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Text {
                    width: parent.width
                    text: model.title
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeBody
                }
                Text {
                    width: parent.width
                    text: model.detail
                    wrapMode: Text.WordWrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    color: Theme.textDim
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeTiny
                }
            }
            SensusButton {
                id: action
                objectName: model.kind === "pack" ? "pack-" + model.packId : "remove-" + model.sid
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                width: model.kind === "pack" ? 190 : 120
                visible: model.kind === "pack" || model.removable
                primary: model.kind === "pack"
                label: model.kind === "pack" ? "Добавить" : "Убрать"
                glyph: ""
                pixels: model.kind === "pack" ? Theme.sizeSmall : 24
                onTapped: model.kind === "pack" ? view.packTapped(model.packId) : view.removeTapped(model.sid)
            }
            Text {
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                visible: model.kind === "source" && !model.removable
                text: "включён"
                color: Theme.good
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            Rectangle { anchors.bottom: parent.bottom; x: Theme.pad; width: parent.width - 2 * Theme.pad; height: 1; color: Theme.line }
        }
    }
}
