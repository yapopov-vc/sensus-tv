// SPDX-License-Identifier: GPL-3.0-or-later
// Playlists on a USB stick: the root and the SensusTV folder are searched for *.m3u, *.m3u8,
// *.xml, *.xml.gz and sources.json. The chosen file is copied into the car (limit 20 MB).
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Rectangle {
    id: page
    property var usb: ({ present: false, files: [] })
    property var candidate: null
    property string chosen: ""
    signal back()
    signal open(string path, string name)
    signal add()
    color: Theme.bg
    clip: true

    PageHeader { id: header; width: parent.width; title: "Плейлист с флешки"; onBack: page.back() }

    Text {
        anchors.top: header.bottom
        anchors.topMargin: 60
        x: Theme.pad
        width: parent.width - 2 * Theme.pad
        visible: !page.usb.present
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: "Вставьте флешку. Положите файлы *.m3u, *.m3u8 или sources.json в корень или в папку SensusTV."
        color: Theme.textDim
        font.family: Theme.font
        font.pixelSize: Theme.sizeBody
    }

    ListView {
        id: list
        objectName: "usbList"
        x: 0
        y: header.height
        width: parent.width
        height: parent.height - header.height - footer.height
        visible: page.usb.present
        clip: true
        model: page.usb.files
        header: Item {
            width: list.width
            height: 56
            Text {
                x: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                text: page.usb.files.length > 0 ? "Найдено на флешке: " + page.usb.files.length : "На флешке нет подходящих файлов"
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
        }
        delegate: Rectangle {
            width: list.width
            height: Theme.row
            color: area.pressed ? Theme.bgPressed : modelData.path === page.chosen ? "#14263a" : "transparent"
            Rectangle { visible: modelData.path === page.chosen; width: 6; height: parent.height; color: Theme.accent }
            Column {
                x: Theme.pad
                width: parent.width - 2 * Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Text { width: parent.width; text: modelData.name; elide: Text.ElideMiddle; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.sizeBody }
                Text {
                    width: parent.width
                    text: modelData.folder + " \u00b7 " + (modelData.size < 1024 ? modelData.size + " Б" : Math.round(modelData.size / 1024) + " КБ")
                    elide: Text.ElideRight
                    color: Theme.textDim
                    font.family: Theme.font
                    font.pixelSize: Theme.sizeTiny
                }
            }
            MouseArea {
                id: area
                anchors.fill: parent
                onClicked: { page.chosen = modelData.path; page.open(modelData.path, modelData.name); }
            }
            Rectangle { anchors.bottom: parent.bottom; x: Theme.pad; width: parent.width - 2 * Theme.pad; height: 1; color: Theme.line }
        }
    }

    Column {
        id: footer
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.pad
        x: Theme.pad
        width: parent.width - 2 * Theme.pad
        spacing: 16
        visible: page.usb.present
        ResultCard { id: result; width: parent.width; candidate: page.candidate }
        Text {
            width: parent.width
            visible: !!page.candidate && !!page.candidate.hasPasswords
            wrapMode: Text.WordWrap
            text: "В файле есть пароли. После импорта удалите файл с флешки."
            color: Theme.warn
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
        SensusButton {
            objectName: "usbAdd"
            width: parent.width
            primary: true
            label: "Скопировать в машину"
            live: result.ready
            onTapped: page.add()
        }
    }
}
