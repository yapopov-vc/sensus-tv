.pragma library
.import "url.js" as Url
.import "m3u.js" as M3u
.import "vod.js" as Vod
// SPDX-License-Identifier: GPL-3.0-or-later
// The user's sources: built-in packs from sources/sources.json and the user's own playlists.
// The state is plain JSON so that the host can keep it in data\ and give it back at start.
// ES5 only: the head unit runs Qt 5.1.

var STATE_VERSION = 1;
var DEFAULT_RELAY = "https://ppng.io";
var MAX_COPIED_BYTES = 20 * 1024 * 1024;

function parseCatalog(text) {
    try {
        var c = JSON.parse(text);
        if (c && c.packs instanceof Array)
            return c;
    } catch (e) {
    }
    return { schema: 1, packs: [] };
}

function findPack(catalog, id) {
    for (var i = 0; i < catalog.packs.length; i++)
        if (catalog.packs[i].id === id)
            return catalog.packs[i];
    return null;
}

function text(obj, lang) {
    if (!obj)
        return "";
    if (typeof obj === "string")
        return obj;
    return obj[lang || "ru"] || obj.en || "";
}

function defaultState(catalog) {
    var state = { version: STATE_VERSION, sources: [], favorites: {}, last: "", relay: DEFAULT_RELAY, nextId: 1, testOverride: undefined };
    for (var i = 0; i < catalog.packs.length; i++)
        if (catalog.packs[i]["default"])
            addPack(state, catalog, catalog.packs[i].id);
    return state;
}

function load(storedText, catalog) {
    if (storedText) {
        try {
            var s = JSON.parse(storedText);
            if (s && s.version === STATE_VERSION && s.sources instanceof Array) {
                if (!s.favorites) s.favorites = {};
                if (!s.relay) s.relay = DEFAULT_RELAY;
                if (!s.nextId) s.nextId = s.sources.length + 1;
                for (var i = 0; i < s.sources.length; i++)
                    if (s.sources[i].url)
                        s.sources[i].text = "";
                return s;
            }
        } catch (e) {
        }
    }
    return defaultState(catalog);
}

function newId(state, prefix) {
    var id = prefix + state.nextId;
    state.nextId++;
    return id;
}

function hasPack(state, packId) {
    for (var i = 0; i < state.sources.length; i++)
        if (state.sources[i].kind === "pack" && state.sources[i].packId === packId)
            return true;
    return false;
}

function addPack(state, catalog, packId) {
    var pack = findPack(catalog, packId);
    if (!pack || hasPack(state, packId))
        return "";
    var id = "pack:" + packId;
    state.sources.push({ id: id, kind: "pack", packId: packId, name: text(pack.name), enabled: true });
    return id;
}

// entry: {name, url, epgUrl, text, epgText, origin: "url"|"usb"|"phone", fileName, fileUrl}
function addPlaylist(state, entry) {
    var copied = !!entry.text && entry.text.length <= MAX_COPIED_BYTES;
    var src = {
        id: newId(state, "own:"),
        kind: "playlist",
        name: entry.name || (entry.url ? hostName(entry.url) : entry.fileName) || "Мой плейлист",
        url: entry.url || "",
        epgUrl: entry.epgUrl || "",
        text: copied && !entry.url ? entry.text : "",
        epgText: entry.epgText && entry.epgText.length <= MAX_COPIED_BYTES ? entry.epgText : "",
        origin: entry.origin || "url",
        fileName: entry.fileName || "",
        fileUrl: entry.fileUrl || "",
        enabled: true
    };
    state.sources.push(src);
    return src.id;
}

function removeSource(state, id) {
    for (var i = 0; i < state.sources.length; i++) {
        if (state.sources[i].id === id) {
            state.sources.splice(i, 1);
            return true;
        }
    }
    return false;
}

function findSource(state, id) {
    for (var i = 0; i < state.sources.length; i++)
        if (state.sources[i].id === id)
            return state.sources[i];
    return null;
}

function hostName(url) {
    var u = Url.parse(url);
    return u ? u.host : "";
}

function channelKey(sourceId, url) {
    return sourceId + "|" + url;
}

// Channels of every enabled source. `parsed` maps a playlist source id to M3u.parse() output.
function channels(state, catalog, parsed) {
    var out = [];
    for (var i = 0; i < state.sources.length; i++) {
        var src = state.sources[i];
        if (!src.enabled)
            continue;
        var list = [];
        if (src.kind === "pack") {
            var pack = findPack(catalog, src.packId);
            list = pack ? pack.channels : [];
        } else if (parsed && parsed[src.id]) {
            list = parsed[src.id].channels;
        }
        for (var j = 0; j < list.length; j++) {
            var c = list[j];
            var key = channelKey(src.id, c.url);
            out.push({
                key: key,
                sourceId: src.id,
                sourceName: src.name,
                name: c.name,
                url: c.url,
                group: c.group || "",
                tvgId: c.tvgId || "",
                logo: c.logo || "",
                duration: c.duration > 0 ? c.duration : -1,
                favorite: !!state.favorites[key]
            });
        }
    }
    return out;
}

function toggleFavorite(state, key) {
    if (state.favorites[key])
        delete state.favorites[key];
    else
        state.favorites[key] = true;
    return !!state.favorites[key];
}

// A sources.json file from a USB stick or a phone: several sources at once.
// [{type: "m3u"|"epg"|"xtream", name, url, epg, server, username, password}] -> {entries, hasPasswords, unsupported}
function readSourcesFile(textIn) {
    var out = { entries: [], hasPasswords: false, unsupported: 0, error: "" };
    var data;
    try {
        data = JSON.parse(textIn);
    } catch (e) {
        out.error = "Файл sources.json не читается: " + e.message;
        return out;
    }
    var list = data instanceof Array ? data : (data && data.sources) || [];
    for (var i = 0; i < list.length; i++) {
        var s = list[i] || {};
        var type = (s.type || "m3u").toLowerCase();
        if (s.password)
            out.hasPasswords = true;
        if (type === "m3u" && Url.looksLikeUrl(s.url || "")) {
            out.entries.push({ name: s.name || "", url: s.url, epgUrl: s.epg || "" });
        } else {
            out.unsupported++;
        }
    }
    return out;
}

// Summary for the "check" step: {channels, groups, withGuide, kind}
function summarize(parsed, guideCount) {
    var live = 0, films = 0, series = 0, untimed = 0, files = 0;
    for (var i = 0; i < parsed.channels.length; i++) {
        var c = parsed.channels[i];
        if (Vod.isFilm(c)) {
            if (Vod.episode(c.name)) series++;
            else films++;
            if (Vod.fileFilm(c.url)) files++;
        } else {
            live++;
            if (!(c.duration > 0)) untimed++;
        }
    }
    return {
        kind: parsed.kind,
        channels: live,
        films: films,
        series: series,
        untimed: untimed,
        files: files,
        groups: M3u.groups(parsed.channels).length,
        withGuide: guideCount || 0,
        tvgUrls: parsed.tvgUrls
    };
}
