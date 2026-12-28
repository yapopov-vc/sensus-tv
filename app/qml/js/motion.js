.pragma library
// SPDX-License-Identifier: GPL-3.0-or-later
// Video while driving follows the car: the head unit reports "driver restricted" through
// QVICIFHUInfo (speed level + restricted flag), which depends on the car's "Video allowed" setting.
// The only exception is the hidden test override in Settings, meant for the first in-car tests.
// ES5 only: the head unit runs Qt 5.1.

var UNKNOWN = -1;       // no report from the car since the app started (the car sends changes only)
var ALLOWED = 0;        // restricted = 0
var RESTRICTED = 1;     // restricted = 1

// TEMPORARY: on until the first in-car tests are done; must be false before a public SPAppstore release.
var TEST_OVERRIDE_DEFAULT = true;

function normalize(restricted) {
    return restricted === 0 ? ALLOWED : restricted === 1 ? RESTRICTED : UNKNOWN;
}

// {picture, sound, reason}: what plays now, and why.
function decide(restricted, override) {
    var r = normalize(restricted);
    if (override)
        return { picture: true, sound: true, reason: "Тестовый режим: сигнал машины не учитывается" };
    if (r === ALLOWED)
        return { picture: true, sound: true, reason: "Машина разрешает видео (restricted = 0)" };
    if (r === RESTRICTED)
        return { picture: false, sound: true, reason: "Машина ограничивает водителя (restricted = 1)" };
    return { picture: false, sound: true, reason: "Сигнала от машины ещё не было" };
}

function pictureAllowed(restricted, override) {
    return decide(restricted, override).picture;
}

// Long text input (URLs, names) follows the car only; the test override is about video.
function typingAllowed(restricted) {
    return normalize(restricted) === ALLOWED;
}

function badge(restricted, override) {
    if (override)
        return "";
    switch (normalize(restricted)) {
    case ALLOWED: return "";
    case RESTRICTED: return "Только звук — машина в движении";
    default: return "Только звук — жду сигнал машины";
    }
}

function overrideBadge(override) {
    return override ? "ТЕСТ: видео без учёта движения" : "";
}

function describeRestricted(restricted) {
    switch (normalize(restricted)) {
    case ALLOWED: return "0 — не ограничено";
    case RESTRICTED: return "1 — ограничено";
    default: return "нет сигнала с запуска";
    }
}

function logLine(speedLevel, restricted) {
    return "[car] speed level " + speedLevel + ", restricted " + restricted;
}
