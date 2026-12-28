// SPDX-License-Identifier: GPL-3.0-or-later
// Add a playlist from a phone: the QR code opens the project's page with a one-time channel name
// and key in the URL fragment; the page encrypts the playlist (AES-GCM) and sends it through a
// Piping Server, where the car is waiting. The relay only ever sees ciphertext.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Rectangle {
    id: page
    property var relay: ({ state: "idle" })     // {state: idle|waiting|received|error, link, error}
    property var candidate: null
    signal back()
    signal add()
    signal retry()
    color: Theme.bg
    clip: true

    PageHeader { id: header; width: parent.width; title: "Плейлист с телефона"; onBack: page.back() }

    Column {
        anchors.top: header.bottom
        anchors.topMargin: 20
        x: Theme.pad
        width: parent.width - 2 * Theme.pad
        spacing: 16

        QrView {
            id: qr
            objectName: "qr"
            anchors.horizontalCenter: parent.horizontalCenter
            width: 400; height: 400
            visible: page.relay.state === "waiting" && !!page.relay.link
            payload: page.relay.link || ""
        }
        Text {
            width: parent.width
            visible: qr.visible
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: "Наведите камеру телефона на код, откройте страницу и вставьте адрес плейлиста или выберите файл M3U."
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
        Text {
            width: parent.width
            visible: qr.visible
            horizontalAlignment: Text.AlignHCenter
            text: "Жду телефон\u2026"
            color: Theme.accent
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
        Text {
            width: parent.width
            visible: page.relay.state === "error" || page.relay.state === "idle"
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: page.relay.state === "error" ? "Не удалось связаться с телефоном: " + (page.relay.error || "") : "Готовлю код\u2026"
            color: page.relay.state === "error" ? Theme.bad : Theme.textDim
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
        ResultCard { id: result; width: parent.width; candidate: page.candidate }
        Row {
            spacing: 16
            visible: page.relay.state === "received" || page.relay.state === "error"
            SensusButton {
                width: (page.width - 2 * Theme.pad - 16) / 2
                label: "Новый код"
                onTapped: page.retry()
            }
            SensusButton {
                objectName: "phoneAdd"
                width: (page.width - 2 * Theme.pad - 16) / 2
                primary: true
                label: "Добавить"
                live: result.ready
                onTapped: page.add()
            }
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Ретранслятор: " + (page.relay.base || "") + ". Он видит только зашифрованные данные."
            color: Theme.textFaint
            font.family: Theme.font
            font.pixelSize: Theme.sizeTiny
        }
    }
}
