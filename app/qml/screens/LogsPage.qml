// SPDX-License-Identifier: GPL-3.0-or-later
// Send this run's log and the previous one. The car shows the short code; the page of the receiver
// is where both files are downloaded. The bytes are not changed.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Rectangle {
    id: page
    property var send: ({ state: "idle" })
    signal back()
    signal again()
    color: Theme.bg
    clip: true

    PageHeader { id: header; width: parent.width; title: "Отправить логи"; onBack: page.back() }

    Column {
        anchors.top: header.bottom
        anchors.topMargin: 20
        x: Theme.pad
        width: parent.width - 2 * Theme.pad
        spacing: 16

        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Остановите просмотр. Уходят view.log и view.1.log как есть, без флешки."
            color: Theme.textDim
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
        Text {
            objectName: "logSendState"
            width: parent.width
            wrapMode: Text.WordWrap
            text: page.send.state === "sending" ? "Отправляю…"
                : page.send.state === "sent" ? "Код для страницы приёмника"
                : page.send.state === "error" ? ("Не отправилось: " + (page.send.error || ""))
                : "Готовлю отправку…"
            color: page.send.state === "error" ? Theme.bad : Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.sizeBody
        }
        Text {
            objectName: "logSendCode"
            width: parent.width
            visible: page.send.state === "sent" && !!page.send.code
            horizontalAlignment: Text.AlignHCenter
            text: page.send.code || ""
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: 64
        }
        Text {
            width: parent.width
            visible: page.send.state === "sent"
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: page.send.page ? ("Откройте " + page.send.page + " и введите код. Скачайте оба файла.")
                                  : "Откройте страницу приёмника и введите код."
            color: Theme.textDim
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
        Text {
            width: parent.width
            visible: page.send.state === "sent"
            wrapMode: Text.WordWrap
            text: "view.log: " + (page.send.now || 0) + " байт. view.1.log: " + (page.send.before || 0) + " байт."
            color: Theme.textFaint
            font.family: Theme.font
            font.pixelSize: Theme.sizeTiny
        }
        SensusButton {
            objectName: "logSendAgain"
            visible: page.send.state === "error" || page.send.state === "sent"
            width: 460
            label: "Отправить ещё раз"
            onTapped: page.again()
        }
    }
}
