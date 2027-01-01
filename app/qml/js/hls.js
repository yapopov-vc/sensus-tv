.pragma library
.import "url.js" as Url
// SPDX-License-Identifier: GPL-3.0-or-later
// HLS master playlists and the choice of a variant the IHU 3.2 hardware decoder can play.
// ES5 only: the head unit runs Qt 5.1.

// The catalog check: a channel must offer an H.264 variant the unit decoder can open.
// Playback itself picks a variant that fits the picture frame the app draws.
var LIMITS = { maxWidth: 1920, maxHeight: 1080, maxBandwidth: 12000000 };
var DEFAULT_FRAME_WIDTH = 748;
var DEFAULT_FRAME_HEIGHT = 421;

function limitsForFrame(frameWidth, frameHeight) {
    var w = frameWidth > 0 ? frameWidth : DEFAULT_FRAME_WIDTH;
    var h = frameHeight > 0 ? frameHeight : DEFAULT_FRAME_HEIGHT;
    return { maxWidth: w, maxHeight: h, maxBandwidth: LIMITS.maxBandwidth };
}

function attrList(s) {
    var out = {};
    var re = /([A-Z0-9\-]+)=("([^"]*)"|[^,]*)/g;
    var m;
    while ((m = re.exec(s)) !== null)
        out[m[1]] = m[3] !== undefined ? m[3] : m[2];
    return out;
}

function isMaster(text) {
    return /#EXT-X-STREAM-INF/.test(text || "");
}

function isMedia(text) {
    return /#EXT-X-TARGETDURATION/.test(text || "");
}

// [{uri, bandwidth, averageBandwidth, codecs, width, height, frameRate, h264, profile}]
function variants(text, baseUrl) {
    var lines = (text || "").split(/\r\n|\r|\n/);
    var out = [];
    for (var i = 0; i < lines.length; i++) {
        var line = lines[i].replace(/^\s+|\s+$/g, "");
        if (line.indexOf("#EXT-X-STREAM-INF:") !== 0)
            continue;
        var a = attrList(line.substring(18));
        var uri = "";
        for (var j = i + 1; j < lines.length; j++) {
            var next = lines[j].replace(/^\s+|\s+$/g, "");
            if (next && next.charAt(0) !== "#") {
                uri = next;
                i = j;
                break;
            }
        }
        if (!uri)
            continue;
        var res = /^(\d+)x(\d+)$/.exec(a.RESOLUTION || "");
        var codecs = a.CODECS || "";
        var avc = /avc1\.([0-9a-fA-F]{6})/.exec(codecs);
        out.push({
            uri: Url.resolve(baseUrl || "", uri),
            bandwidth: parseInt(a.BANDWIDTH || "0", 10),
            averageBandwidth: parseInt(a["AVERAGE-BANDWIDTH"] || "0", 10),
            codecs: codecs,
            width: res ? parseInt(res[1], 10) : 0,
            height: res ? parseInt(res[2], 10) : 0,
            frameRate: parseFloat(a["FRAME-RATE"] || "0"),
            h264: codecs === "" || !!avc,
            profile: avc ? profileName(avc[1]) : ""
        });
    }
    return out;
}

function profileName(hex) {
    var idc = parseInt(hex.substring(0, 2), 16);
    var level = parseInt(hex.substring(4, 6), 16) / 10;
    var name = idc === 66 ? "Baseline" : idc === 77 ? "Main" : idc === 100 ? "High" : "profile " + idc;
    return name + "@" + level;
}

function fits(v, limits) {
    limits = limits || LIMITS;
    if (!v.h264)
        return false;
    if (v.width && v.width > limits.maxWidth)
        return false;
    if (v.height && v.height > limits.maxHeight)
        return false;
    return v.bandwidth <= limits.maxBandwidth;
}

// The smallest H.264 variant the decoder can open. Used when none fits inside the frame:
// that stream is then scaled into the frame. A known smaller size wins over an unknown size.
function smallest(list) {
    var best = null;
    for (var i = 0; i < list.length; i++) {
        var v = list[i];
        if (!fits(v, LIMITS))
            continue;
        if (!best)
            best = v;
        else if (v.height && (!best.height || v.height < best.height || (v.height === best.height && v.bandwidth < best.bandwidth)))
            best = v;
        else if (!v.height && !best.height && v.bandwidth < best.bandwidth)
            best = v;
    }
    return best;
}

// The largest H.264 variant that fits inside the drawn frame.
// If none fits, the smallest variant the decoder can open, to be scaled into the frame.
// A 1920x1080 stream is not chosen when the playlist offers a smaller H.264 for this frame.
// Null only when the playlist has no such H.264 variant.
function chooseForFrame(list, frameWidth, frameHeight) {
    var fitted = pick(list, limitsForFrame(frameWidth, frameHeight));
    return fitted ? fitted : smallest(list);
}

// The best variant within the limits; null when none fits.
function pick(list, limits) {
    var best = null;
    for (var i = 0; i < list.length; i++) {
        var v = list[i];
        if (!fits(v, limits))
            continue;
        if (!best || v.height > best.height || (v.height === best.height && v.bandwidth > best.bandwidth))
            best = v;
    }
    return best;
}

// Segment URIs of a media playlist.
function segments(text, baseUrl) {
    var lines = (text || "").split(/\r\n|\r|\n/);
    var out = [];
    for (var i = 0; i < lines.length; i++) {
        var line = lines[i].replace(/^\s+|\s+$/g, "");
        if (line && line.charAt(0) !== "#")
            out.push(Url.resolve(baseUrl || "", line));
    }
    return out;
}
