.pragma library
// SPDX-License-Identifier: GPL-3.0-or-later
// A small XMLTV reader for the preview and for short guides. Large guides are read by the
// native service in a streaming way (see README). ES5 only: the head unit runs Qt 5.1.

function decode(s) {
    return (s || "").replace(/<!\[CDATA\[([\s\S]*?)\]\]>/g, "$1")
        .replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, "\"")
        .replace(/&apos;/g, "'").replace(/&#(\d+);/g, function (m, n) { return String.fromCharCode(parseInt(n, 10)); })
        .replace(/&amp;/g, "&");
}

function attr(tag, name) {
    var m = new RegExp("\\s" + name + "\\s*=\\s*(\"([^\"]*)\"|'([^']*)')").exec(tag);
    return m ? decode(m[2] !== undefined ? m[2] : m[3]) : "";
}

// "20261228120000 +0300" -> milliseconds since the epoch (UTC).
function parseTime(s) {
    var m = /^(\d{4})(\d{2})(\d{2})(\d{2})(\d{2})(\d{2})?\s*([+\-])?(\d{2})?(\d{2})?/.exec((s || "").replace(/^\s+/, ""));
    if (!m)
        return NaN;
    var t = Date.UTC(+m[1], +m[2] - 1, +m[3], +m[4], +m[5], +(m[6] || 0));
    if (m[7]) {
        var offset = (+m[8] * 60 + +(m[9] || 0)) * 60000;
        t -= m[7] === "+" ? offset : -offset;
    }
    return t;
}

// { channels: {id: displayName}, programmes: [{channel, start, stop, title, desc}] }
function parse(text, keepChannels) {
    var out = { channels: {}, programmes: [] };
    text = text || "";
    var ch = /<channel\b([^>]*)>([\s\S]*?)<\/channel>/g;
    var m;
    while ((m = ch.exec(text)) !== null) {
        var id = attr(m[1], "id");
        var dn = /<display-name\b[^>]*>([\s\S]*?)<\/display-name>/.exec(m[2]);
        out.channels[id] = dn ? decode(dn[1]) : id;
    }
    var pr = /<programme\b([^>]*)>([\s\S]*?)<\/programme>/g;
    while ((m = pr.exec(text)) !== null) {
        var channel = attr(m[1], "channel");
        if (keepChannels && !keepChannels.hasOwnProperty(channel))
            continue;
        var title = /<title\b[^>]*>([\s\S]*?)<\/title>/.exec(m[2]);
        var desc = /<desc\b[^>]*>([\s\S]*?)<\/desc>/.exec(m[2]);
        out.programmes.push({
            channel: channel,
            start: parseTime(attr(m[1], "start")),
            stop: parseTime(attr(m[1], "stop")),
            title: title ? decode(title[1]) : "",
            desc: desc ? decode(desc[1]) : ""
        });
    }
    out.programmes.sort(function (a, b) { return a.start - b.start; });
    return out;
}

// Programmes of one channel from `now`: the current one first (if any), then `count` more.
function upcoming(guide, channelId, now, count) {
    var out = [];
    if (!guide || !channelId)
        return out;
    for (var i = 0; i < guide.programmes.length && out.length < count; i++) {
        var p = guide.programmes[i];
        if (p.channel === channelId && p.stop > now)
            out.push(p);
    }
    return out;
}

function channelsWithGuide(guide, channels) {
    if (!guide)
        return 0;
    var has = {};
    for (var i = 0; i < guide.programmes.length; i++)
        has[guide.programmes[i].channel] = true;
    var n = 0;
    for (var j = 0; j < channels.length; j++)
        if (has[channels[j].tvgId] || has[channels[j].tvgName] || has[channels[j].name])
            n++;
    return n;
}
