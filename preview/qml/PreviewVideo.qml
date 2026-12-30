// SPDX-License-Identifier: GPL-3.0-or-later
// Desktop stand-in for the unit's native player (OMX H.264 on an IHU 3.2): QtMultimedia/GStreamer.
// When the car restricts video, the picture is hidden and the sound keeps playing.
import QtQuick 2.0
import QtMultimedia 5.0

Item {
    id: backend
    property bool showPicture: false
    readonly property string playerState: {
        if (player.error !== MediaPlayer.NoError) return "error";
        if (player.playbackState === MediaPlayer.PausedState) return "paused";
        if (player.playbackState === MediaPlayer.PlayingState)
            return player.status === MediaPlayer.Buffered || player.status === MediaPlayer.EndOfMedia ? "playing" : "loading";
        return player.source.toString() === "" ? "idle" : "loading";
    }

    function play(url) {
        player.stop();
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
        visible: backend.showPicture
        fillMode: VideoOutput.PreserveAspectFit
    }
}
