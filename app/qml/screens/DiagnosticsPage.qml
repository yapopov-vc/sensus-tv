// SPDX-License-Identifier: GPL-3.0-or-later
// The raw car motion signal and what the app decided to play, for in-car tests and bug reports.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../js/motion.js" as Motion
import "../components"

Rectangle {
    id: page
    property int restricted: -1
    property int speedLevel: -1
    property int reports: 0
    property var events: []
    property var decision: ({ picture: false, sound: true, reason: "" })
    property bool testOverride: false
    property string playerState: ""
    property string quality: ""
    property int chosenBandwidth: 0
    property int frameWidth: 748
    property int frameHeight: 421
    property string carSource: ""
    property string playerDetail: ""
    property string unitInfo: ""
    property string version: ""
    property string channelName: ""
    signal back()
    color: Theme.bg
    clip: true
    onVisibleChanged: if (visible) flick.contentY = 0

    function hms(t) {
        var d = new Date(t);
        function two(n) { return (n < 10 ? "0" : "") + n; }
        return two(d.getHours()) + ":" + two(d.getMinutes()) + ":" + two(d.getSeconds());
    }
    function stateText() {
        var s = page.playerState;
        if (s === "playing") s = "играет";
        else if (s === "paused") s = "пауза";
        else if (s === "loading") s = "подключается";
        else if (s === "error") s = "ошибка";
        else if (s === "idle" || s === "") s = "остановлен";
        else if (s === "noplayer") s = "нет плеера";
        return s + (page.quality ? " \u00b7 " + page.quality : "");
    }

    PageHeader { id: header; width: parent.width; title: "Диагностика"; onBack: page.back() }

    Flickable {
        id: flick
        x: 0
        y: header.height
        width: parent.width
        height: parent.height - header.height
        contentHeight: column.height + Theme.pad
        clip: true

        Column {
            id: column
            x: Theme.pad
            width: parent.width - 2 * Theme.pad
            spacing: 4

            SectionTitle { text: "Сигнал машины (QVICIFHUInfo)" }
            InfoRow { objectName: "rawRestricted"; label: "restricted"; value: Motion.describeRestricted(page.restricted) }
            InfoRow { label: "speed level"; value: page.speedLevel < 0 ? "—" : String(page.speedLevel) }
            InfoRow { label: "Сообщений с запуска"; value: String(page.reports) }
            InfoRow { objectName: "carSource"; label: "Источник сигнала"; value: page.carSource }

            SectionTitle { text: "Решение" }
            InfoRow {
                objectName: "decisionPicture"
                label: "Изображение"
                value: page.decision.picture ? "показывается" : "скрыто"
                tint: page.decision.picture ? Theme.good : Theme.warn
            }
            InfoRow { label: "Звук"; value: page.decision.sound ? "играет" : "выключен"; tint: Theme.good }
            InfoRow {
                label: "Тестовый режим"
                value: page.testOverride ? "ВКЛЮЧЁН" : "выключен"
                tint: page.testOverride ? "#ff5fd2" : Theme.text
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: page.decision.reason
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }

            SectionTitle { text: "Плеер" }
            InfoRow { label: "Канал"; value: page.channelName !== "" ? page.channelName : "—" }
            InfoRow { label: "Состояние"; value: page.stateText() }
            InfoRow { label: "Кадр"; value: page.frameWidth + "×" + page.frameHeight }
            InfoRow { label: "Выбранный поток"; value: page.quality !== "" ? page.quality + (page.chosenBandwidth ? " · " + Math.round(page.chosenBandwidth / 1000) + " кбит/с" : "") : "—" }
            Text {
                width: parent.width
                visible: page.playerDetail !== ""
                wrapMode: Text.WordWrap
                text: page.playerDetail
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeTiny
            }

            SectionTitle { text: "Сборка" }
            InfoRow { label: "Версия"; value: page.version }
            InfoRow { label: "Блок"; value: page.unitInfo !== "" ? page.unitInfo : "—" }

            SectionTitle { text: "Последние сигналы" }
            Text {
                visible: page.events.length === 0
                width: parent.width
                wrapMode: Text.WordWrap
                text: "Пока ни одного: машина присылает только изменения. Проедьте несколько метров с пассажиром — тогда должны появиться restricted и speed level."
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            Repeater {
                model: page.events
                Text {
                    width: column.width
                    text: page.hms(modelData.time) + "   speed level " + modelData.speedLevel + ", restricted " + modelData.restricted
                    color: index === 0 ? Theme.text : Theme.textDim
                    font.family: "Monospace"
                    font.pixelSize: Theme.sizeTiny
                }
            }
        }
    }
}
