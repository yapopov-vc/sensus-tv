.pragma library
// SPDX-License-Identifier: GPL-3.0-or-later
// Films and series in an M3U list. A live channel stays a channel unless the entry says it is a film.
// ES5 only: the head unit runs Qt 5.1.

function fileFilm(url) {
    return /\.(mp4|m4v|mov)(\?|#|$)/i.test(url || "");
}

function liveMark(text) {
    return /(канал|channel|live|24\s*[\/x_.-]\s*7|эфир)/i.test(text || "");
}

function liveAddress(url) {
    var path = (url || "").split("?")[0].split("#")[0].toLowerCase();
    if (/\/live(\/|$)/.test(path) || /\/livestream(\/|$)/.test(path))
        return true;
    return /_live(\.|\/|$)/.test(path);
}

// A group that names on-demand films or series. A live group stays live.
function vodGroup(group) {
    var g = group || "";
    if (liveMark(g))
        return false;
    return /(фильмы|фильм|films|film|movies|movie|vod|сериалы|сериал|series|serials)/i.test(g);
}

function titleYear(text) {
    return /(?:^|[^0-9])(?:19|20)\d{2}(?:$|[^0-9])/.test(text || "");
}

// A group of several titles, most of them carrying a release year, is an on-demand catalog.
// One live channel with a year in its name does not make the group on-demand.
function yearCatalogs(channels) {
    var count = {}, years = {}, out = {}, i, g;
    for (i = 0; i < channels.length; i++) {
        g = channels[i].group || "";
        if (!g || liveMark(g))
            continue;
        count[g] = (count[g] || 0) + 1;
        if (titleYear(channels[i].name))
            years[g] = (years[g] || 0) + 1;
    }
    for (g in count) {
        if (count[g] >= 8 && (years[g] || 0) * 2 >= count[g])
            out[g] = true;
    }
    return out;
}

function vodAddress(url) {
    var path = (url || "").split("?")[0].split("#")[0].toLowerCase();
    if (fileFilm(url))
        return true;
    return /\/(hls-vod|vod|movie|movies|films|series|serials)\//.test(path);
}

// On-demand film or series. A live channel, including a live cinema channel, stays a channel.
// Doubt stays a channel.
function isFilm(entry, catalogs) {
    if (!entry)
        return false;
    if (liveMark(entry.group) || liveMark(entry.name))
        return false;
    if (entry.duration > 0 || fileFilm(entry.url))
        return true;
    if (liveAddress(entry.url))
        return false;
    if (vodGroup(entry.group) || vodAddress(entry.url))
        return true;
    if (catalogs && entry.group && catalogs[entry.group])
        return true;
    return false;
}

function seriesTitle(name, marker) {
    var s = name || "";
    var at = marker ? s.toLowerCase().indexOf(marker.toLowerCase()) : -1;
    var prefix = at > 0 ? trimName(s.substring(0, at)) : "";
    if (prefix)
        return prefix;
    return trimName(s.replace(marker || "", " "));
}

function episode(name) {
    var s = name || "";
    // A channel name such as 2x2 is not an episode.
    if (/^\s*\d{1,2}\s*x\s*\d{1,2}(\s*\([^)]*\))?(\s*(hd|sd|fhd))?\s*$/i.test(s))
        return null;
    var m = /(?:^|[\s._-])S(\d{1,2})E(\d{1,3})(?:$|[\s._-])/i.exec(s);
    if (m)
        return { season: parseInt(m[1], 10), episode: parseInt(m[2], 10), title: seriesTitle(s, m[0]) };
    m = /(?:^|[\s._-])(\d{1,2})x(\d{1,3})(?:$|[\s._-])/i.exec(s);
    if (m)
        return { season: parseInt(m[1], 10), episode: parseInt(m[2], 10), title: seriesTitle(s, m[0]) };
    m = /(?:сезон|season)\s*(\d{1,2})/i.exec(s);
    var season = m ? parseInt(m[1], 10) : 0;
    var namedSeason = !!m;
    var seasonMark = m ? m[0] : "";
    m = /(?:серия|серії|серія|episode)\s*(\d{1,3})/i.exec(s);
    if (m || namedSeason)
        return { season: season, episode: m ? parseInt(m[1], 10) : 0, title: seriesTitle(s, seasonMark || (m ? m[0] : "")) };
    if (/(сериал|serial|series)/i.test(s) && !liveMark(s))
        return { season: 0, episode: 0, title: trimName(s) };
    return null;
}

function addressEpisode(url, name) {
    var path = (url || "").split("?")[0].split("#")[0];
    var file = path.substring(path.lastIndexOf("/") + 1);
    var m = /(?:^|[^A-Za-z0-9])S(\d{1,2})[ ._-]?E(\d{1,3})(?:$|[^A-Za-z0-9])/i.exec(file);
    if (!m)
        m = /season[ ._-]*(\d{1,2}).{0,16}episode[ ._-]*(\d{1,3})/i.exec(file);
    if (!m)
        m = /(?:^|[^0-9])(\d{1,2})[ ._-]*sezon[ ._-]*(\d{1,3})[ ._-]*seri/i.exec(file);
    var season = 0, episodeNo = 0;
    if (m && /season/i.test(m[0])) {
        season = parseInt(m[1], 10);
        episodeNo = parseInt(m[2], 10);
    } else if (m) {
        season = parseInt(m[1], 10);
        episodeNo = parseInt(m[2], 10);
    }
    if (!m)
        m = /(?:^|[^0-9A-Za-z])(\d{1,2})x(\d{1,3})(?:$|[^0-9A-Za-z])/i.exec(file);
    // E01 and EP01 are episode files. A film episode number is written Episode or Эпизод.
    // E01 beside a release year is a part of a multi-part film, not a series.
    if (!m) {
        var onlyEp = /(?:^|[^A-Za-z0-9])E(?:P)?(\d{1,3})(?:$|[^0-9A-Za-z])/i.exec(file);
        if (onlyEp && !/(?:19|20)\d{2}/.test(file))
            return { season: 0, episode: parseInt(onlyEp[1], 10), title: trimName(name || "") };
    }
    if (!m && !/(сери[яи]|seriya|serija|serya|season[ ._-]*\d|pilot)/i.test(file)) {
        // 01_Badge and Ken_01_BDRip are episode files. A year in the file name is a film.
        if (/[._-]0\d[._-]/.test(file) && !/^0\d[._-]/.test(file))
            return { season: 0, episode: 0, title: trimName(name || "") };
        if (!/(?:19|20)\d{2}/.test(file) && /^0\d[._-]/.test(file))
            return { season: 0, episode: 0, title: trimName(name || "") };
        return null;
    }
    if (m) {
        season = parseInt(m[1], 10);
        episodeNo = parseInt(m[2], 10);
    }
    return { season: season, episode: episodeNo, title: trimName(name || "") };
}

// Series when the title, the group, or the address names a series or an episode.
function seriesOf(entry) {
    if (!entry)
        return null;
    var ep = episode(entry.name);
    if (ep)
        return ep;
    // 2x2 and 2x2 (576p) are channel names. The address 2x2.m3u8 is not an episode.
    if (/^\s*\d{1,2}\s*x\s*\d{1,2}(\s*\([^)]*\))?(\s*(hd|sd|fhd))?\s*$/i.test(entry.name || ""))
        return null;
    if (/(сериал|serial|series)/i.test(entry.group || "") && !liveMark(entry.group))
        return { season: 0, episode: 0, title: trimName(entry.name || "") };
    return addressEpisode(entry.url, entry.name);
}

function episodeLabel(ep, film) {
    var name = film && film.name ? film.name : "";
    if (ep && ep.season && ep.episode)
        return "Сезон " + ep.season + ", серия " + ep.episode + (name ? " · " + name : "");
    if (ep && ep.episode)
        return "Серия " + ep.episode + (name ? " · " + name : "");
    return name;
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
        var ep = seriesOf(f);
        if (!ep) {
            out.push({ kind: "film", film: f, title: f.name, detail: durationText(f.duration), group: f.group || f.sourceName || "" });
            continue;
        }
        var key = ep.title || f.group || f.name;
        if (!series[key]) {
            series[key] = { kind: "series", title: key, episodes: [] };
            order.push(key);
        }
        series[key].episodes.push({ film: f, season: ep.season, episode: ep.episode, title: episodeLabel(ep, f), detail: durationText(f.duration) });
    }
    var rows = [];
    for (var s = 0; s < order.length; s++) {
        var row = series[order[s]];
        row.episodes.sort(function (a, b) {
            if (a.season !== b.season) return a.season - b.season;
            return a.episode - b.episode;
        });
        row.detail = row.episodes.length + " сер.";
        rows.push(row);
    }
    return rows.concat(out);
}

function only(rows, kind) {
    var out = [];
    for (var i = 0; i < rows.length; i++)
        if (rows[i].kind === kind)
            out.push(rows[i]);
    return out;
}

function nextEpisode(films, key) {
    var current = null, i;
    for (i = 0; i < films.length; i++)
        if (films[i].key === key)
            current = films[i];
    if (!current)
        return null;
    var ep = seriesOf(current);
    if (!ep)
        return null;
    var title = ep.title || current.group || current.name;
    var best = null;
    for (i = 0; i < films.length; i++) {
        var other = seriesOf(films[i]);
        if (!other)
            continue;
        var otherTitle = other.title || films[i].group || films[i].name;
        if (otherTitle !== title)
            continue;
        if (other.season < ep.season || (other.season === ep.season && other.episode <= ep.episode))
            continue;
        if (!best || other.season < best.season || (other.season === best.season && other.episode < best.episode))
            best = { film: films[i], season: other.season, episode: other.episode };
    }
    return best ? best.film : null;
}
