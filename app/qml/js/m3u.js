.pragma library
.import "url.js" as Url
// SPDX-License-Identifier: GPL-3.0-or-later
// Extended M3U playlists (#EXTM3U / #EXTINF). ES5 only: the head unit runs Qt 5.1.

var MAX_CHANNELS = 10000;

function attrs(s) {
    var out = {};
    var re = /([a-zA-Z0-9_\-]+)\s*=\s*("([^"]*)"|'([^']*)'|([^\s,]+))/g;
    var m;
    while ((m = re.exec(s)) !== null)
        out[m[1].toLowerCase()] = m[3] !== undefined ? m[3] : m[4] !== undefined ? m[4] : m[5];
    return out;
}

// Splits '#EXTINF:-1 tvg-id="x" group-title="a, b",Name' at the comma that ends the attributes.
function splitExtinf(rest) {
    var quote = "";
    for (var i = 0; i < rest.length; i++) {
        var c = rest.charAt(i);
        if (quote) {
            if (c === quote)
                quote = "";
        } else if (c === '"' || c === "'") {
            quote = c;
        } else if (c === ",") {
            return { head: rest.substring(0, i), title: rest.substring(i + 1) };
        }
    }
    return { head: rest, title: "" };
}

function trim(s) {
    return (s || "").replace(/^\s+|\s+$/g, "");
}

// What kind of text this is: "playlist" (channels), "hls" (a single stream), "xmltv", "json" or "unknown".
function detect(text) {
    var t = trim((text || "").replace(/^\ufeff/, "")).substring(0, 4096);
    if (/#EXT-X-(STREAM-INF|TARGETDURATION|MEDIA-SEQUENCE)/.test(t))
        return "hls";
    if (t.indexOf("#EXTM3U") === 0 || /#EXTINF/.test(t))
        return "playlist";
    if (/^<\?xml/.test(t) || /<tv[\s>]/.test(t))
        return "xmltv";
    if (t.charAt(0) === "{" || t.charAt(0) === "[")
        return "json";
    if (/^https?:\/\//m.test(t))
        return "playlist";
    return "unknown";
}

// Returns { kind, tvgUrls: [], channels: [{name, url, tvgId, tvgName, logo, group, userAgent, referrer}], skipped }
function parse(text, baseUrl) {
    text = (text || "").replace(/^\ufeff/, "");
    var result = { kind: detect(text), tvgUrls: [], channels: [], skipped: 0 };
    if (result.kind === "hls") {
        result.channels.push({ name: "", url: baseUrl || "", tvgId: "", tvgName: "", logo: "", group: "", userAgent: "", referrer: "" });
        return result;
    }
    var lines = text.split(/\r\n|\r|\n/);
    var pending = null;
    var group = "";
    for (var i = 0; i < lines.length; i++) {
        var line = trim(lines[i]);
        if (!line)
            continue;
        if (line.indexOf("#EXTM3U") === 0) {
            var h = attrs(line.substring(7));
            var tvg = h["x-tvg-url"] || h["url-tvg"] || h["tvg-url"] || "";
            var parts = tvg.split(",");
            for (var k = 0; k < parts.length; k++)
                if (trim(parts[k]))
                    result.tvgUrls.push(Url.resolve(baseUrl || "", trim(parts[k])));
            continue;
        }
        if (line.indexOf("#EXTINF") === 0) {
            var colon = line.indexOf(":");
            var sp = splitExtinf(colon >= 0 ? line.substring(colon + 1) : "");
            var a = attrs(sp.head);
            var seconds = parseFloat(sp.head);
            pending = {
                name: trim(sp.title) || a["tvg-name"] || "",
                url: "",
                tvgId: a["tvg-id"] || "",
                tvgName: a["tvg-name"] || "",
                logo: a["tvg-logo"] || "",
                group: a["group-title"] || group,
                userAgent: a["http-user-agent"] || "",
                referrer: a["http-referrer"] || "",
                duration: isFinite(seconds) ? seconds : -1
            };
            continue;
        }
        if (line.indexOf("#EXTGRP:") === 0) {
            group = trim(line.substring(8));
            if (pending && !pending.group)
                pending.group = group;
            continue;
        }
        if (line.indexOf("#EXTVLCOPT:") === 0) {
            var opt = line.substring(11);
            var eq = opt.indexOf("=");
            if (pending && eq > 0) {
                var key = opt.substring(0, eq).toLowerCase(), value = opt.substring(eq + 1);
                if (key === "http-user-agent")
                    pending.userAgent = value;
                else if (key === "http-referrer")
                    pending.referrer = value;
            }
            continue;
        }
        if (line.charAt(0) === "#")
            continue;
        var entry = pending || { name: "", url: "", tvgId: "", tvgName: "", logo: "", group: group, userAgent: "", referrer: "", duration: -1 };
        entry.url = Url.resolve(baseUrl || "", line);
        if (!entry.name)
            entry.name = nameFromUrl(entry.url);
        pending = null;
        if (!Url.parse(entry.url)) {
            result.skipped++;
            continue;
        }
        if (result.channels.length >= MAX_CHANNELS) {
            result.skipped++;
            continue;
        }
        result.channels.push(entry);
    }
    return result;
}

function nameFromUrl(url) {
    var u = Url.parse(url);
    if (!u)
        return url;
    var p = u.path.split("/");
    var last = p[p.length - 1] || p[p.length - 2] || u.host;
    return last.replace(/\.(m3u8?|ts|mp4)$/i, "") || u.host;
}

function groups(channels) {
    var seen = {}, out = [];
    for (var i = 0; i < channels.length; i++) {
        var g = channels[i].group || "";
        if (!seen.hasOwnProperty(g)) {
            seen[g] = true;
            out.push(g);
        }
    }
    return out;
}
