// SPDX-License-Identifier: GPL-3.0-or-later
// The 16:9 video area. On the unit the native player (OMX H.264) draws into this rectangle and the
// page only reports where it is; the desktop preview loads a QtMultimedia backend instead.
// When the car restricts the driver the picture is covered and only the sound plays.
import QtQuick 2.0
import "../js/theme.js" as Theme
import "../components"

Rectangle {
    id: area
    property string backendUrl: ""
    property bool pictureAllowed: false
    property string motionBadge: ""
    property string overrideBadge: ""
    property string channelName: ""
    property string programme: ""
    property string hostState: "idle"           // from the host when there is no QML backend
    property string quality: ""
    property string playerDetail: ""
    property bool filmMode: false
    property string refuseText: ""
    property bool opening: false
    property bool covered: false               // a page lies over the area: the unit's native picture must not be drawn
    readonly property var backend: loader.item
    readonly property string state_: backend ? backend.playerState : hostState
    signal tapped()
    signal wantsPlay(string url)
    signal wantsStop()
    signal wantsPause(bool paused)
    signal wantsSeek(int ms)
    property string hostClock: ""               // "time span seekable" from the unit
    signal placed(int x, int y, int w, int h, bool picture)
    signal retry()

    color: "#000000"
    clip: true

    function play(url) {
        if (backend)
            backend.play(url);
        else
            wantsPlay(url);
    }
    function stop() {
        if (backend)
            backend.stop();
        else
            wantsStop();
    }
    function togglePause() {
        var paused = state_ !== "paused";
        if (backend)
            backend.setPaused(paused);
        else
            wantsPause(paused);
    }
    function clockParts() {
        var p = (hostClock || "").split(" ");
        return { time: parseInt(p[0] || "0", 10), span: parseInt(p[1] || "0", 10), seek: p[2] === "1" };
    }
    function canSeek() {
        if (backend && backend.canSeek)
            return backend.canSeek();
        return clockParts().seek;
    }
    function positionMs() {
        if (backend && backend.positionMs)
            return backend.positionMs();
        return clockParts().time;
    }
    function durationMs() {
        if (backend && backend.durationMs)
            return backend.durationMs();
        return clockParts().span;
    }
    function seekMs(ms) {
        if (!canSeek())
            return;
        if (backend && backend.seekMs)
            backend.seekMs(ms);
        else
            wantsSeek(ms);
    }
    function seekBy(delta) {
        var span = durationMs();
        var next = positionMs() + delta;
        if (next < 0) next = 0;
        if (span > 0 && next > span) next = span;
        seekMs(next);
    }
    function report() {
        var p = mapToItem(null, 0, 0);
        placed(Math.round(p.x), Math.round(p.y), Math.round(width), Math.round(height), pictureAllowed && visible && !covered);
    }
    onWidthChanged: report()
    onHeightChanged: report()
    onPictureAllowedChanged: report()
    onCoveredChanged: report()
    onXChanged: report()
    onYChanged: report()
    onVisibleChanged: report()

    Loader {
        id: loader
        anchors.fill: parent
        source: area.backendUrl
        onLoaded: item.showPicture = Qt.binding(function () { return area.pictureAllowed; })
    }

    // Sound only: covers the picture completely.
    Rectangle {
        id: audioOnly
        objectName: "audioOnly"
        anchors.fill: parent
        visible: !area.pictureAllowed
        gradient: Gradient {
            GradientStop { position: 0; color: "#1b2430" }
            GradientStop { position: 1; color: "#0b0d10" }
        }
        Column {
            anchors.centerIn: parent
            width: parent.width - 2 * Theme.pad
            spacing: 14
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: "\u266a"
                color: Theme.accent
                font.pixelSize: 72
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: area.channelName
                elide: Text.ElideRight
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.sizeTitle
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: area.programme
                visible: text !== ""
                elide: Text.ElideRight
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: "Изображение покажется, когда машина разрешит видео"
                color: Theme.textFaint
                font.family: Theme.font
                font.pixelSize: Theme.sizeTiny
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: area.refuseText !== "" || area.opening || (area.pictureAllowed && (area.state_ === "loading" || area.state_ === "error" || area.state_ === "idle" || area.state_ === "noplayer"))
        width: parent.width - 2 * Theme.pad
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: area.refuseText !== "" ? area.refuseText :
              (area.opening || area.state_ === "loading") ? "Подключаюсь\u2026" :
              area.state_ === "error" ? (area.filmMode ? "Этот файл сейчас не играет" : "Канал недоступен") :
              area.state_ === "noplayer" ? "Видео здесь будет показываться.\nПлеера в этой тестовой сборке ещё нет." : (area.filmMode ? "Выберите фильм" : "Выберите канал")
        color: area.state_ === "error" ? Theme.bad : area.state_ === "noplayer" ? Theme.good : Theme.textDim
        font.family: Theme.font
        font.pixelSize: Theme.sizeBody
    }
    Text {
        anchors.centerIn: parent
        visible: area.pictureAllowed && area.state_ === "paused" && !area.opening
        text: "Пауза"
        color: "#ccffffff"
        font.family: Theme.font
        font.pixelSize: Theme.sizeLarge
    }
    MouseArea { anchors.fill: parent; onClicked: area.tapped() }

    SensusButton {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.pad
        width: 220
        visible: area.state_ === "error" || area.refuseText !== ""
        primary: true
        z: 1
        label: "Повторить"
        onTapped: area.retry()
    }

    Column {
        x: Theme.pad + 8; y: Theme.pad + 8
        width: parent.width - 2 * (Theme.pad + 8)
        spacing: 8
        z: 1
        clip: true
        Badge {
            objectName: "overrideBadge"
            label: area.overrideBadge
            tint: "#ff5fd2"
        }
        Badge {
            objectName: "motionBadge"
            label: area.motionBadge
        }
    }
    Badge {
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        label: !area.filmMode && area.state_ === "playing" ? "\u25cf LIVE" + (area.quality ? "  " + area.quality : "") : ""
        tint: Theme.bad
    }
}
