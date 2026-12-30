.pragma library
// SPDX-License-Identifier: GPL-3.0-or-later
// Films and series in an M3U list. A live channel stays a channel unless the entry says it is a film.
// ES5 only: the head unit runs Qt 5.1.

function fileFilm(url) {
    return /\.(mp4|m4v|mov)(\?|#|$)/i.test(url || "");
}

// A positive duration, or a film file address. Doubt stays a channel.
function isFilm(entry) {
    if (!entry)
        return false;
    if (entry.duration > 0)
        return true;
    return fileFilm(entry.url);
}

function episode(name) {
    var s = name || "";
    var m = /(?:^|[\s._-])S(\d{1,2})E(\d{1,3})(?:$|[\s._-])/i.exec(s);
    if (m)
        return { season: parseInt(m[1], 10), episode: parseInt(m[2], 10), title: trimName(s.replace(m[0], " ")) };
    m = /(?:^|[\s._-])(\d{1,2})x(\d{1,3})(?:$|[\s._-])/i.exec(s);
    if (m)
        return { season: parseInt(m[1], 10), episode: parseInt(m[2], 10), title: trimName(s.replace(m[0], " ")) };
    m = /сезон\s*(\d{1,2})/i.exec(s);
    var season = m ? parseInt(m[1], 10) : 0;
    m = /(?:серия|episode)\s*(\d{1,3})/i.exec(s);
    if (m)
        return { season: season, episode: parseInt(m[1], 10), title: trimName(s.replace(/сезон\s*\d{1,2}/ig, " ").replace(/(?:серия|episode)\s*\d{1,3}/ig, " ")) };
    return null;
}

function trimName(s) {
    return (s || "").replace(/^[\s._:-]+|[\s._:-]+$/g, "").replace(/\s+/g, " ");
}

function durationText(seconds) {
    if (!(seconds > 0))
        return "";
    var mins = Math.round(seconds / 60);
    if (mins < 1)
        mins = 1;
    if (mins < 60)
        return mins + " мин";
    var h = Math.floor(mins / 60);
    var m = mins % 60;
    return m ? h + " ч " + m + " мин" : h + " ч";
}

// Why the car player cannot open this address. Empty means the existing HLS player may try.
function refusal(url) {
    var u = url || "";
    if (!/^https?:\/\//i.test(u))
        return "Этот адрес сейчас не играет.";
    if (/\.mpd(\?|#|$)/i.test(u))
        return "Этот поток сейчас не играет: DASH плеер машины не открывает.";
    if (/\.ts(\?|#|$)/i.test(u))
        return "Этот файл сейчас не играет. Плеер открывает HLS или MP4.";
    if (/\.(mkv|avi|webm|flv)(\?|#|$)/i.test(u))
        return "Этот файл сейчас не играет. Плеер открывает HLS или MP4.";
    return "";
}

// A finished HLS film longer than the player window. The player keeps the last 128 segments.
function tooLong(text) {
    var t = text || "";
    if (t.indexOf("#EXT-X-ENDLIST") < 0)
        return false;
    var n = 0;
    var re = /#EXTINF:/g;
    while (re.exec(t) !== null)
        n++;
    return n > 128;
}

// Rows for the Films tab: series first as one row, then films that are not episodes.
function library(films) {
    var series = {}, order = [], out = [];
    for (var i = 0; i < films.length; i++) {
        var f = films[i];
        var ep = episode(f.name);
        if (!ep) {
            out.push({ kind: "film", film: f, title: f.name, detail: durationText(f.duration), group: f.group || f.sourceName || "" });
            continue;
        }
        var key = ep.title || f.group || f.name;
        if (!series[key]) {
            series[key] = { kind: "series", title: key, episodes: [] };
            order.push(key);
        }
        series[key].episodes.push({ film: f, season: ep.season, episode: ep.episode, title: f.name, detail: durationText(f.duration) });
    }
    var rows = [];
    for (var s = 0; s < order.length; s++) {
        var row = series[order[s]];
        row.detail = row.episodes.length + " сер.";
        rows.push(row);
    }
    return rows.concat(out);
}
