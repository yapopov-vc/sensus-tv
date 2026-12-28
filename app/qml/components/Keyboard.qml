// SPDX-License-Identifier: GPL-3.0-or-later
// On-screen keyboard with a URL row and a Cyrillic layout. The unit has no system keyboard for
// third-party apps, and long URLs are easier through a USB file or the phone (QR).
import QtQuick 2.0
import "../js/theme.js" as Theme

Rectangle {
    id: keyboard
    signal typed(string text)
    signal erased()
    property bool cyrillic: false
    property bool shift: false
    property bool urlRow: true

    readonly property var urlKeys: ["https://", "http://", ".m3u", ".m3u8", "/", ":", ".ru", ".com"]
    readonly property var latin: ["1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._~"]
    readonly property var russian: ["1234567890", "йцукенгшщзх", "фывапролджэ", "ячсмитьбю.-"]

    color: Theme.bgRaised
    height: ((urlRow ? 6 : 5) * 68) + 10

    function keyText(k) {
        return shift ? k.toUpperCase() : k;
    }

    Column {
        id: rows
        anchors.top: parent.top
        anchors.topMargin: 8
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 6

        Row {
            visible: keyboard.urlRow
            spacing: 6
            anchors.horizontalCenter: parent.horizontalCenter
            Repeater {
                model: keyboard.urlKeys
                Key {
                    width: (keyboard.width - 16 - 7 * 6) / 8
                    label: modelData
                    pixels: Theme.sizeTiny
                    tint: Theme.accent
                    onTapped: keyboard.typed(modelData)
                }
            }
        }
        Repeater {
            model: keyboard.cyrillic ? keyboard.russian : keyboard.latin
            Row {
                spacing: 6
                anchors.horizontalCenter: parent.horizontalCenter
                property string keys: modelData
                Repeater {
                    model: keys.length
                    Key {
                        width: (keyboard.width - 16 - 10 * 6) / 11
                        label: keyboard.keyText(keys.charAt(index))
                        onTapped: keyboard.typed(label)
                    }
                }
            }
        }
        Row {
            spacing: 6
            anchors.horizontalCenter: parent.horizontalCenter
            Key {
                width: 150
                label: keyboard.cyrillic ? "ABC" : "АБВ"
                pixels: Theme.sizeSmall
                onTapped: keyboard.cyrillic = !keyboard.cyrillic
            }
            Key {
                width: 110
                label: "\u21e7"
                tint: keyboard.shift ? Theme.accent : Theme.text
                onTapped: keyboard.shift = !keyboard.shift
            }
            Key {
                width: keyboard.width - 16 - 150 - 110 - 150 - 3 * 6
                label: "пробел"
                pixels: Theme.sizeSmall
                onTapped: keyboard.typed(" ")
            }
            Key {
                objectName: "erase"
                width: 150
                label: "\u232b"
                onTapped: keyboard.erased()
            }
        }
    }
}
