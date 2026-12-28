.pragma library
// SPDX-License-Identifier: GPL-3.0-or-later
// Video while driving follows the car: the head unit reports "driver restricted" through
// QVICIFHUInfo (speed level + restricted flag), which depends on the car's "Video allowed" setting.
// There is deliberately no in-app override. ES5 only: the head unit runs Qt 5.1.

var UNKNOWN = -1;       // no report from the car since the app started (the car sends changes only)
var ALLOWED = 0;        // restricted = 0
var RESTRICTED = 1;     // restricted = 1

function normalize(restricted) {
    return restricted === 0 ? ALLOWED : restricted === 1 ? RESTRICTED : UNKNOWN;
}

function pictureAllowed(restricted) {
    return normalize(restricted) === ALLOWED;
}

// Long text input (URLs, names) is offered only when the car allows video too.
function typingAllowed(restricted) {
    return normalize(restricted) === ALLOWED;
}

function badge(restricted) {
    switch (normalize(restricted)) {
    case ALLOWED: return "";
    case RESTRICTED: return "Только звук — машина в движении";
    default: return "Только звук — жду сигнал машины";
    }
}

function logLine(speedLevel, restricted) {
    return "[car] speed level " + speedLevel + ", restricted " + restricted;
}
