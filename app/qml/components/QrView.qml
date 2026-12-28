// SPDX-License-Identifier: GPL-3.0-or-later
// A QR code drawn from rectangles: no Canvas or image plugins needed on Qt 5.1.
import QtQuick 2.0
import "../js/vendor/qrcode.js" as QR

Rectangle {
    id: view
    property string payload: ""
    property int modules: 0
    property var dark: []
    color: "#ffffff"

    onPayloadChanged: build()
    Component.onCompleted: build()

    function build() {
        if (payload === "") {
            modules = 0;
            dark = [];
            return;
        }
        var qr = QR.qrcode(0, "M");
        qr.addData(payload);
        qr.make();
        var n = qr.getModuleCount();
        var cells = [];
        for (var r = 0; r < n; r++)
            for (var c = 0; c < n; c++)
                if (qr.isDark(r, c))
                    cells.push(r * n + c);
        modules = n;
        dark = cells;
    }

    // four modules of quiet zone on every side
    property real cell: modules > 0 ? Math.floor(Math.min(width, height) / (modules + 8)) : 0
    Item {
        id: grid
        width: view.cell * view.modules
        height: width
        anchors.centerIn: parent
        Repeater {
            model: view.dark
            Rectangle {
                x: (modelData % view.modules) * view.cell
                y: Math.floor(modelData / view.modules) * view.cell
                width: view.cell
                height: view.cell
                color: "#000000"
            }
        }
    }
}
