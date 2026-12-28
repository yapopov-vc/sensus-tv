// SPDX-License-Identifier: GPL-3.0-or-later
// The user's sources and the packs that are one tap away.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Item {
    id: view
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

    ListView {
        id: list
        objectName: "sourceList"
        anchors.fill: parent
        clip: true
        model: rowModel
        header: Item {
            width: list.width
            height: 104
            SensusButton {
                objectName: "addSource"
                x: Theme.pad
                y: 16
                width: parent.width - 2 * Theme.pad
                height: Theme.touch
                primary: true
                label: "+  Добавить свой плейлист"
                onTapped: view.addTapped()
            }
        }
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
            height: Theme.row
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
                    elide: Text.ElideRight
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeBody
                }
                Text {
                    width: parent.width
                    text: model.detail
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
                width: model.kind === "pack" ? 190 : 88
                visible: model.kind === "pack" || model.removable
                primary: model.kind === "pack"
                label: model.kind === "pack" ? "Добавить" : ""
                glyph: model.kind === "pack" ? "" : "\u2715"
                pixels: model.kind === "pack" ? Theme.sizeSmall : 24
                onTapped: model.kind === "pack" ? view.packTapped(model.packId) : view.removeTapped(model.sid)
            }
            Text {
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                visible: model.kind === "source" && !model.removable
                text: "\u2713 включён"
                color: Theme.good
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            Rectangle { anchors.bottom: parent.bottom; x: Theme.pad; width: parent.width - 2 * Theme.pad; height: 1; color: Theme.line }
        }
    }
}
