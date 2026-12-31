// SPDX-License-Identifier: GPL-3.0-or-later
// Desktop stand-in for the unit's native player (OMX H.264 on an IHU 3.2): QtMultimedia/GStreamer.
// When the car restricts video, the picture is hidden and the sound keeps playing.
import QtQuick 2.0
import QtMultimedia 5.0

Item {
    id: backend
    property bool showPicture: false
    readonly property string playerState: {
        if (player.error !== MediaPlayer.NoError || player.status === MediaPlayer.InvalidMedia)
            return "error";
        if (player.source.toString() === "")
            return "idle";
        if (player.playbackState === MediaPlayer.PausedState)
            return "paused";
        if (player.playbackState === MediaPlayer.PlayingState) {
            if (player.status === MediaPlayer.LoadingMedia || player.status === MediaPlayer.BufferingMedia || player.status === MediaPlayer.StalledMedia)
                return "loading";
            // A remote MP4 reports Playing before the index is read. Duration and position stay 0.
            if (player.duration <= 0 && !player.seekable && player.position <= 0)
                return "loading";
            return "playing";
        }
        return "loading";
    }

    function play(url) {
        player.stop();
        // The local reader asks Archive.org for several ranges at once. One connection
        // left His Girl Friday on "Подключаюсь" for about a minute while its 4.8 MB index arrived.
        if (url.indexOf(".mp4") >= 0 && (url.indexOf("https://") === 0 || url.indexOf("http://") === 0))
            player.source = "http://127.0.0.1:8766/play?u=" + encodeURIComponent(url);
        else
            player.source = url;
        player.play();
    }
    function stop() {
        player.stop();
        player.source = "";
    }
    function setPaused(paused) {
        if (paused) player.pause(); else player.play();
    }
    function seekMs(ms) {
        if (player.seekable) player.seek(ms);
    }
    function positionMs() { return player.position; }
    function durationMs() { return player.duration; }
    function canSeek() { return player.seekable; }

    MediaPlayer {
        id: player
        autoPlay: false
        onErrorStringChanged: if (errorString !== "") bridge.log("[player] error: " + errorString)
    }
    VideoOutput {
        anchors.fill: parent
        source: player
        visible: backend.showPicture && backend.playerState !== "error"
        fillMode: VideoOutput.PreserveAspectFit
    }
}
