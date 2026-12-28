// SPDX-License-Identifier: GPL-3.0-or-later
// The preview's stand-in for the Sensus screen: status bar, climate bar, home screen tiles, and the
// app's window on top, placed like the unit places it (full screen 10,56 748x856; widget 8,320
// 748x576 with a 179 px banner). Preview-only keys simulate the car and the steering wheel.
import QtQuick 2.0

Rectangle {
    id: shell
    width: 768
    height: 1024
    color: "#000000"
    focus: true
    signal smokeDone()

    property bool fullScreen: true
    property int restricted: -1
    property int steeringSerial: 0
    property var app: loader.item

    function placeApp() {
        if (!app) return;
        if (fullScreen) {
            app.placeX = 10; app.placeY = 56; app.placeWidth = 748; app.placeHeight = 856; app.banner = 0; app.full = 1;
        } else {
            app.placeX = 8; app.placeY = 499; app.placeWidth = 748; app.placeHeight = 397; app.banner = 179; app.full = 0;
        }
    }
    function setCar(r) {
        restricted = r;
        if (app) {
            app.carSpeedLevel = r === 1 ? 3 : 0;
            app.carRestricted = r;
        }
    }
    function steer(key) {
        if (!app) return;
        app.steeringKey = key;
        steeringSerial++;
        app.steeringSerial = steeringSerial;
        bridge.log("[keys] steering " + key);
    }
    onFullScreenChanged: placeApp()

    Keys.onPressed: {
        switch (event.key) {
        case Qt.Key_F6: setCar(1); break;
        case Qt.Key_F7: setCar(0); break;
        case Qt.Key_F8: fullScreen = !fullScreen; break;
        case Qt.Key_F9: bridge.setUsbInserted(!bridge.usbInserted); break;
        case Qt.Key_F12: bridge.shot("screen"); break;
        case Qt.Key_PageDown: case Qt.Key_MediaNext: steer("next"); break;
        case Qt.Key_PageUp: case Qt.Key_MediaPrevious: steer("previous"); break;
        case Qt.Key_Backspace: if (!(app && app.typeText("", true))) return; break;
        case Qt.Key_Space: if (app && app.typeText(" ", false)) break; steer("playpause"); break;
        case Qt.Key_MediaTogglePlayPause: case Qt.Key_MediaPlay: steer("playpause"); break;
        default:
            if (event.text.length === 1 && event.text >= " " && app && app.typeText(event.text, false)) break;
            return;
        }
        event.accepted = true;
    }

    // ---- home screen (widget mode) ----
    Rectangle {
        visible: !shell.fullScreen
        x: 8; y: 64; width: 748; height: 248
        radius: 4
        gradient: Gradient {
            GradientStop { position: 0; color: "#1f2a22" }
            GradientStop { position: 1; color: "#141a16" }
        }
        Text { x: 28; y: 24; text: "Навигация"; color: "#9a9a9a"; font.pixelSize: 30 }
        Text { x: 28; y: 70; text: "Карта (штатное приложение)"; color: "#555555"; font.pixelSize: 22 }
    }

    Loader {
        id: loader
        width: 768
        height: 1024
        source: appUrl
        focus: false
        onLoaded: {
            shell.placeApp();
            bridge.attach(item);
            if (smoke) smokeTimer.start();
        }
    }

    // ---- status bar ----
    Rectangle {
        width: parent.width; height: 56
        color: "#000000"
        Text {
            x: 20; anchors.verticalCenter: parent.verticalCenter
            text: "ПРЕДПРОСМОТР"
            color: "#4d4d4d"; font.pixelSize: 18; font.letterSpacing: 2
        }
        Row {
            anchors.right: clock.left; anchors.rightMargin: 24; anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            Rectangle {
                width: 14; height: 14; radius: 7; anchors.verticalCenter: parent.verticalCenter
                color: shell.restricted === 1 ? "#e0a03b" : shell.restricted === 0 ? "#4fbf7a" : "#555555"
            }
            Text {
                objectName: "carState"
                text: shell.restricted === 1 ? "Машина: движение (видео ограничено)" : shell.restricted === 0 ? "Машина: видео разрешено" : "Машина: нет сигнала"
                color: "#9a9a9a"; font.pixelSize: 18
            }
        }
        Text {
            id: clock
            anchors.right: parent.right; anchors.rightMargin: 24; anchors.verticalCenter: parent.verticalCenter
            color: "#e6e6e6"; font.pixelSize: 26
            text: Qt.formatTime(new Date(), "hh:mm")
            Timer { interval: 10000; running: true; repeat: true; onTriggered: clock.text = Qt.formatTime(new Date(), "hh:mm") }
        }
    }

    // ---- climate bar ----
    Rectangle {
        y: 912; width: parent.width; height: 112
        gradient: Gradient {
            GradientStop { position: 0; color: "#151515" }
            GradientStop { position: 1; color: "#0a0a0a" }
        }
        Rectangle { width: parent.width; height: 1; color: "#2a2a2a" }
        Text { x: 40; anchors.verticalCenter: parent.verticalCenter; text: "21.5°"; color: "#e6e6e6"; font.pixelSize: 40 }
        Text { anchors.right: parent.right; anchors.rightMargin: 40; anchors.verticalCenter: parent.verticalCenter; text: "21.5°"; color: "#e6e6e6"; font.pixelSize: 40 }
        Rectangle {
            anchors.centerIn: parent; width: 72; height: 56; radius: 6
            color: homeArea.pressed ? "#333333" : "#1e1e1e"; border.width: 1; border.color: "#3a3a3a"
            Rectangle { anchors.centerIn: parent; width: 26; height: 26; color: "transparent"; border.width: 3; border.color: "#cfcfcf" }
            MouseArea { id: homeArea; anchors.fill: parent; onClicked: shell.fullScreen = !shell.fullScreen }
        }
        Text { x: 190; anchors.verticalCenter: parent.verticalCenter; text: "\u2744  AUTO"; color: "#7a7a7a"; font.pixelSize: 22 }
        Text { anchors.right: parent.right; anchors.rightMargin: 190; anchors.verticalCenter: parent.verticalCenter; text: "\u2668"; color: "#7a7a7a"; font.pixelSize: 30 }
    }

    // ---- CI smoke run: go through the main screens, then quit ----
    property int smokeStep: 0
    property int smokeFailures: 0
    function check(ok, what) {
        if (!ok) { smokeFailures++; console.error("smoke: failed: " + what); }
    }
    Timer {
        id: smokeTimer
        interval: 400; repeat: true
        onTriggered: {
            var a = shell.app;
            switch (shell.smokeStep++) {
            case 0: bridge.shot("channels"); check(a.pictureAllowed === a.testOverride, "picture before the first car signal"); break;
            case 1: a.tab = 1; break;
            case 2: bridge.shot("guide"); a.tab = 2; break;
            case 3: bridge.shot("sources"); a.addPack("intl-public"); break;
            case 4: a.openPage("add"); break;
            case 5: bridge.shot("add"); shell.setCar(0); a.openPage("url"); break;
            case 6: bridge.shot("url"); a.openPage("usb"); break;
            case 7: bridge.shot("usb"); a.closePages(); a.setTestOverride(true); shell.setCar(1); break;
            case 8: bridge.shot("override-driving"); check(a.pictureAllowed, "override shows the picture while restricted"); a.setTestOverride(false); break;
            case 9: bridge.shot("restricted"); check(!a.pictureAllowed, "no picture while restricted without the override"); shell.steer("next"); break;
            case 10: a.tab = 3; a.testRevealed = true; break;
            case 11: bridge.shot("settings"); a.setMaxHeight(1080); check(a.maxHeight === 1080, "resolution choice"); a.setMaxHeight(720); a.openPage("diagnostics"); break;
            case 12: bridge.shot("diagnostics"); a.closePages(); shell.fullScreen = false; break;
            case 13: bridge.shot("widget"); break;
            default:
                stop();
                if (a.channels.length < 5) { console.error("smoke: expected channels, got " + a.channels.length); Qt.exit(4); }
                else if (shell.smokeFailures > 0) Qt.exit(5);
                else shell.smokeDone();
            }
        }
    }
}
