.pragma library
.import "url.js" as Url
// SPDX-License-Identifier: GPL-3.0-or-later
// HLS master playlists and the choice of a variant the IHU 3.2 hardware decoder can play.
// ES5 only: the head unit runs Qt 5.1.

// What the app asks of a variant. Height is the user's choice (Settings, default 720): the screen
// shows the picture in 748x421, and 1080p on the unit's decoder is still to be confirmed in a car.
var MAX_HEIGHTS = [480, 576, 720, 1080];
var DEFAULT_MAX_HEIGHT = 720;
// The catalog check: a channel must offer an H.264 variant up to the highest choice, 1080p.
var LIMITS = { maxWidth: 1920, maxHeight: 1080, maxBandwidth: 12000000 };

function limitsFor(maxHeight) {
    var h = MAX_HEIGHTS.indexOf(maxHeight) >= 0 ? maxHeight : DEFAULT_MAX_HEIGHT;
    return { maxWidth: Math.round(h * 16 / 9), maxHeight: h, maxBandwidth: h > 720 ? 12000000 : 4000000 };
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

// The variant to play for a height choice: the best within the limits; if none fits (a channel
// that only offers more), the smallest H.264 variant, so the channel still plays.
function choose(list, maxHeight) {
    var best = pick(list, limitsFor(maxHeight));
    if (best)
        return best;
    var least = null;
    for (var i = 0; i < list.length; i++) {
        var v = list[i];
        if (v.h264 && (!least || (v.height && v.height < least.height) || (!least.height && v.bandwidth < least.bandwidth)))
            least = v;
    }
    return least;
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
