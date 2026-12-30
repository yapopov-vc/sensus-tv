// SPDX-License-Identifier: GPL-3.0-or-later
// The outcome of "check": shown before anything is saved.
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    id: card
    property var candidate: null        // {busy, error, summary: {channels, groups, withGuide, kind}, entry}
    readonly property bool ready: !!candidate && !candidate.busy && !candidate.error && !!candidate.summary && (candidate.summary.channels > 0 || candidate.summary.films > 0 || candidate.summary.series > 0 || candidate.summary.kind === "sources")
    visible: !!candidate
    height: visible ? content.height + 20 : 0
    radius: Theme.radius
    color: Theme.bgRaised
    border.width: 1
    border.color: !candidate ? Theme.line : candidate.error ? Theme.bad : ready ? Theme.good : Theme.lineStrong

    function headline() {
        if (!candidate) return "";
        if (candidate.busy) return "Проверяю\u2026";
        if (candidate.error) return candidate.error;
        var s = candidate.summary;
        if (!s || (s.channels === 0 && !(s.films > 0) && !(s.series > 0))) return "Каналы не найдены";
        var parts = [];
        if (s.channels > 0) parts.push(s.channels + " " + plural(s.channels, "канал", "канала", "каналов"));
        if (s.films > 0) parts.push(s.films + " " + plural(s.films, "фильм", "фильма", "фильмов"));
        if (s.series > 0) parts.push(s.series + " " + plural(s.series, "серия", "серии", "серий"));
        return "Найдено " + parts.join(", ");
    }
    function detail() {
        if (!ready) return "";
        var s = candidate.summary;
        var bits = [];
        if (s.untimed > 0) bits.push(s.untimed + " без длительности оставлены в каналах");
        if (s.files > 0) bits.push("Плеер в машине откроет не все файлы");
        if (s.withGuide > 0) bits.push(s.withGuide + " с программой передач");
        else if (s.channels > 0) bits.push("Без программы передач");
        return bits.join(". ");
    }
    function plural(n, one, few, many) {
        var m10 = n % 10, m100 = n % 100;
        if (m10 === 1 && m100 !== 11) return one;
        if (m10 >= 2 && m10 <= 4 && (m100 < 12 || m100 > 14)) return few;
        return many;
    }

    Column {
        id: content
        x: 20; y: 10
        width: parent.width - 40
        spacing: 6
        Text {
            objectName: "resultHeadline"
            width: parent.width
            wrapMode: Text.WordWrap
            text: card.headline()
            color: card.candidate && card.candidate.error ? Theme.bad : Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.sizeBody
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: card.detail()
            color: Theme.textDim
            font.family: Theme.font
            font.pixelSize: Theme.sizeSmall
        }
    }
}
