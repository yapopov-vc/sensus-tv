// SPDX-License-Identifier: GPL-3.0-or-later
// Add a playlist by URL on the car's screen. Typing is offered only when the car allows video.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../js/url.js" as Url
import "../components"

Rectangle {
    id: page
    property bool typingAllowed: false
    property var candidate: null
    property int activeField: 0
    property alias url: urlField.value
    property alias epg: epgField.value
    property alias name: nameField.value
    signal back()
    signal check(string url, string epg, string name)
    signal add()
    color: Theme.bg
    clip: true

    function edit(f, op, s) {
        var fields = [urlField, epgField, nameField];
        var field = fields[activeField];
        if (op === "type")
            field.value = field.value + s;
        else
            field.value = field.value.substring(0, field.value.length - 1);
    }

    PageHeader { id: header; width: parent.width; title: "По адресу"; onBack: page.back() }
    Row {
        z: 2
        anchors.right: parent.right
        anchors.rightMargin: Theme.pad
        y: 10
        spacing: 12
        SensusButton {
            objectName: "check"
            width: 200; height: 68
            label: "Проверить"
            live: Url.looksLikeUrl(urlField.value) && !(page.candidate && page.candidate.busy)
            onTapped: page.check(urlField.value, epgField.value, nameField.value)
        }
        SensusButton {
            objectName: "add"
            width: 200; height: 68
            primary: true
            label: "Добавить"
            live: result.ready
            onTapped: page.add()
        }
    }

    Column {
        id: form
        anchors.top: header.bottom
        anchors.topMargin: 8
        x: Theme.pad
        width: parent.width - 2 * Theme.pad
        spacing: 2
        TextField {
            id: urlField
            objectName: "urlField"
            width: parent.width
            label: "Адрес плейлиста (M3U, M3U8)"
            placeholder: "https://"
            active: page.activeField === 0
            onActivated: page.activeField = 0
        }
        TextField {
            id: epgField
            width: parent.width
            label: "Программа передач XMLTV (необязательно)"
            placeholder: "https://\u2026/epg.xml"
            active: page.activeField === 1
            onActivated: page.activeField = 1
        }
        TextField {
            id: nameField
            width: parent.width
            label: "Название (необязательно)"
            placeholder: "Мой плейлист"
            active: page.activeField === 2
            onActivated: page.activeField = 2
        }
        Item { width: 1; height: 6 }
        ResultCard { id: result; width: parent.width; candidate: page.candidate }
    }

    Keyboard {
        id: keyboard
        objectName: "keyboard"
        visible: page.typingAllowed
        anchors.bottom: parent.bottom
        width: parent.width
        onTyped: page.edit(page.activeField, "type", text)
        onErased: page.edit(page.activeField, "erase", "")
    }
    Rectangle {
        visible: !page.typingAllowed
        anchors.bottom: parent.bottom
        width: parent.width
        height: 200
        color: Theme.bgRaised
        Text {
            anchors.centerIn: parent
            width: parent.width - 2 * Theme.pad
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: "Ввод доступен, когда машина разрешает видео (обычно на стоянке). Удобнее добавить плейлист с флешки или с телефона."
            color: Theme.textDim
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
    }
}
