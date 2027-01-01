// SPDX-License-Identifier: GPL-3.0-or-later
// Sensus TV. The unit has Qt 5.1: QtQuick 2.0 and ES5 JavaScript only, no QtQuick.Controls.
// The window covers the whole 768x1024 screen and is see-through; the host says which part is ours
// (placeX/Y/Width/Height), as in sensus-kit's host/tile.cpp. The page talks to the host only through
// properties of this root (host -> page) and signals (page -> host): the unit has no moc.
import QtQuick 2.0
import "js/theme.js" as Theme
import "js/motion.js" as Motion
import "js/sources.js" as Sources
import "js/m3u.js" as M3u
import "js/xmltv.js" as Xmltv
import "js/hls.js" as Hls
import "js/vod.js" as Vod
import "screens"
import "components"

Item {
    id: root
    objectName: "app"
    width: 768
    height: 1024
    focus: true

    // ---- set by the host -------------------------------------------------------------------
    property int placeX: 10
    property int placeY: 56
    property int placeWidth: 748
    property int placeHeight: 856
    property int banner: 0
    property int full: 1
    property string stored: ""              // the state saved last time (JSON), given back at start
    property string catalogText: ""         // sources/sources.json, bundled or updated
    property int carRestricted: -1          // QVICIFHUInfo: -1 no report yet, 0 allowed, 1 restricted
    property int carSpeedLevel: -1
    property string fetched: ""             // reply to wantsFetch/wantsFile: {id, status, url, text, error}
    property string usb: ""                 // {present, files: [{path, name, folder, size}]}
    property string relay: ""               // {state, link, base, payload, error}
    property string logSend: ""             // {state, code, page, error, now, before}
    property string playerState: "idle"     // when the native player is used: idle|loading|playing|paused|error
    property string steeringKey: ""         // "next" | "previous" | "playpause", with steeringSerial
    property int steeringSerial: 0
    property string videoBackend: ""        // QML player for the desktop preview; empty on the unit
    property string addPageUrl: "https://yapopov-vc.github.io/sensus-tv/add/"
    property string carSource: "предпросмотр"  // where the car signal comes from, for diagnostics
    property string unitInfo: ""             // which head unit, for diagnostics
    property string playerDetail: ""         // what the unit's player does, for diagnostics
    property string playerClock: ""          // "time span seekable" from the unit

    // ---- told to the host ------------------------------------------------------------------
    signal wantsFullScreen()
    signal saved(string json)
    signal wantsFetch(int id, string url)
    signal wantsFile(int id, string path)
    signal wantsUsbScan()
    signal wantsRelay(string relayBase, string pageUrl)
    signal cancelRelay()
    signal wantsSendLogs()
    signal cancelSendLogs()
    signal wantsPlay(string url)
    signal wantsMaxHeight(int height)
    signal wantsVariant(int width, int height, int bandwidth)
    signal wantsStop()
    signal wantsPause(int paused)           // int, not bool: the unit's host takes int and QString only
    signal wantsSeek(int ms)
    signal videoPlace(int x, int y, int w, int h, int picture)
    signal logLine(string line)

    // ---- state -----------------------------------------------------------------------------
    property var catalog: ({ packs: [] })
    property var model: ({ sources: [], favorites: {} })
    property var parsed: ({})               // playlist source id -> M3u.parse()
    property var playlistMiss: ({})         // source id -> 1 when the last fetch failed
    property var playlistBusy: ({})         // source id -> 1 while that playlist fetch is in flight
    property int pendingSeek: 0
    property int seekTries: 0
    property int seekIssued: 0
    property bool seekHeld: false
    property var guides: ({})               // source id -> Xmltv.parse()
    property var channels: []
    property var films: []
    property string filmRefuse: ""
    property bool filmWatch: false
    property bool watching: false
    property string seekNote: ""
    property string currentKey: ""
    property string lastLiveKey: ""
    property bool opening: false            // master playlist or film is still being opened
    property int tab: 0
    // A tab change has to leave the watch screen, including when the host sets tab itself.
    // The channel tab also closes a series page that is still open after watch.
    onTabChanged: {
        if (tab === 0)
            closeSeriesPage();
        if (!watching)
            return;
        if (filmWatch) {
            var film = filmByKey(currentKey);
            if (film && tab === filmTab(film))
                return;
        } else if (tab === 0) {
            return;
        }
        leaveWatch();
    }
    property string page: ""                // "", "add", "url", "usb", "phone", "diagnostics"
    property var candidate: null
    property bool videoOnly: false
    property real now: new Date().getTime()
    property bool started: false
    property int revision: 0                // bumped when `model` changes in place
    property int placeTick: 0               // bumped when a film place is saved in place
    property int nextRequest: 1
    property var callbacks: ({})
    property var usbInfo: ({ present: false, files: [] })
    property var relayInfo: ({ state: "idle" })
    property var logSendInfo: ({ state: "idle" })
    property int tuneToken: 0
    property string quality: ""
    property int chosenBandwidth: 0
    property int frameWidth: 748
    property int frameHeight: 421
    property bool testOverride: Motion.TEST_OVERRIDE_DEFAULT
    property bool testRevealed: false       // the hidden Settings item, shown after a long press on the version
    property int carReports: 0              // car signal reports since start
    property var carEvents: []              // the latest reports, newest first: {time, speedLevel, restricted}
    property string version: "0.1.0-beta"

    readonly property var decision: Motion.decide(carRestricted, testOverride)
    readonly property bool pictureAllowed: decision.picture
    readonly property int currentIndex: indexOfKey(currentKey)
    readonly property var current: currentIndex >= 0 ? channels[currentIndex] : filmByKey(currentKey)

    // One QVICIFHUInfo callback sets both values; count it once.
    onCarRestrictedChanged: carReport.restart()
    onCarSpeedLevelChanged: carReport.restart()
    Timer { id: carReport; interval: 0; onTriggered: root.carReported() }

    function carReported() {
        carReports = carReports + 1;
        var list = [{ time: new Date().getTime(), speedLevel: carSpeedLevel, restricted: carRestricted }].concat(carEvents);
        carEvents = list.slice(0, 8);
        logLine(Motion.logLine(carSpeedLevel, carRestricted));
    }

    function setTestOverride(on) {
        testOverride = on;
        model.testOverride = on;
        save();
        logLine("[car] test override " + (on ? "on" : "off"));
    }
    onCatalogTextChanged: start()
    Component.onCompleted: if (catalogText !== "") start()

    function start() {
        catalog = Sources.parseCatalog(catalogText);
        model = Sources.load(stored, catalog);
        if (Sources.ensureArchiveLibrary(model))
            save();
        testOverride = model.testOverride === undefined ? Motion.TEST_OVERRIDE_DEFAULT : !!model.testOverride;
        if (testOverride)
            logLine("[car] test override on");
        wantsMaxHeight(frameHeight);
        started = true;
        loadAll();
        rebuild();
        var key = model.last;
        if (indexOfKey(key) < 0 && !filmByKey(key) && channels.length > 0)
            key = channels[0].key;
        if (model.lastLive && indexOfKey(model.lastLive) >= 0)
            lastLiveKey = model.lastLive;
        else if (key && indexOfKey(key) >= 0)
            lastLiveKey = key;
        // A saved series or film must not open on the watch screen. That hid Каналы
        // and made the next channel start play the same episode again.
        if (key && filmByKey(key)) {
            tab = 0;
            watching = false;
            filmWatch = false;
            if (lastLiveKey && indexOfKey(lastLiveKey) >= 0)
                currentKey = lastLiveKey;
            else if (channels.length > 0)
                currentKey = channels[0].key;
            logLine("[page] start keeps the channel list; last item is a film");
        } else if (key) {
            lastLiveKey = key;
            tune(indexOfKey(key));
        }
    }

    function save() {
        saved(JSON.stringify(model));
    }

    function request(kind, arg, callback) {
        var id = nextRequest;
        nextRequest = nextRequest + 1;
        callbacks[id] = callback;
        if (kind === "file")
            wantsFile(id, arg);
        else
            wantsFetch(id, arg);
    }
    onFetchedChanged: {
        var r;
        try { r = JSON.parse(fetched); } catch (e) { return; }
        var cb = callbacks[r.id];
        var ok = r.status === 200 && !!r.text;
        if (cb) {
            delete callbacks[r.id];
            cb(r);
        }
        if (ok) {
            retryPlaylists();
            if (root.watching && video.state_ === "error" && root.current)
                root.playChannel(root.current);
        }
        r.text = "";
    }
    onUsbChanged: {
        try { usbInfo = JSON.parse(usb); } catch (e) { usbInfo = { present: false, files: [] }; }
    }
    onRelayChanged: {
        try { relayInfo = JSON.parse(relay); } catch (e) { relayInfo = { state: "error", error: "?" }; }
        if (relayInfo.state === "received")
            receivedFromPhone(relayInfo.payload);
    }
    onLogSendChanged: {
        try { logSendInfo = JSON.parse(logSend); } catch (e) { logSendInfo = { state: "error", error: "?" }; }
    }

    // ---- sources and channels --------------------------------------------------------------
    function loadAll() {
        for (var i = 0; i < model.sources.length; i++)
            if (model.sources[i].kind === "playlist")
                loadPlaylist(model.sources[i]);
    }

    function retryPlaylists() {
        for (var i = 0; i < model.sources.length; i++) {
            var src = model.sources[i];
            if (src.kind !== "playlist" || !src.url || parsed[src.id] || playlistBusy[src.id])
                continue;
            loadPlaylist(src);
        }
    }

    function loadPlaylist(src) {
        if (src.text) {
            var p = M3u.parse(src.text, src.url || src.fileUrl || "");
            src.text = src.url ? "" : src.text;
            parsed[src.id] = p;
            delete playlistMiss[src.id];
            loadGuide(src, p);
            return;
        }
        if (!src.url || playlistBusy[src.id])
            return;
        playlistBusy[src.id] = 1;
        request("fetch", src.url, function (r) {
            delete playlistBusy[src.id];
            if (r.status !== 200 || !r.text) {
                playlistMiss[src.id] = 1;
                toast.show("Список не загрузился: " + (r.error || ("HTTP " + r.status)));
                return;
            }
            var p2 = M3u.parse(r.text, r.url || src.url);
            r.text = "";
            delete playlistMiss[src.id];
            parsed[src.id] = p2;
            if (!p2.channels.length)
                toast.show("В списке нет записей, которые можно показать.");
            else if (p2.skipped)
                toast.show("Загружено " + p2.channels.length + ". Пропущено " + p2.skipped + ".");
            loadGuide(src, p2);
            rebuild();
        });
    }

    function keepIds(p) {
        var keep = {};
        for (var i = 0; i < p.channels.length; i++) {
            var c = p.channels[i];
            if (c.tvgId) keep[c.tvgId] = true;
            if (c.tvgName) keep[c.tvgName] = true;
            keep[c.name] = true;
        }
        return keep;
    }

    function loadGuide(src, p) {
        if (src.epgText) {
            guides[src.id] = Xmltv.parse(src.epgText, keepIds(p));
            return;
        }
        var epg = src.epgUrl || p.tvgUrls[0] || "";
        if (!epg)
            return;
        if (/\.gz(\?|#|$)/i.test(epg))
            return;
        request("fetch", epg, function (r) {
            if (r.status !== 200 || /\.gz(\?|#|$)/i.test(r.url || "") || !guideText(r.text))
                return;
            guides[src.id] = Xmltv.parse(r.text, keepIds(p));
            rebuild();
        });
    }

    function guideOf(ch) {
        return ch ? guides[ch.sourceId] : null;
    }

    function upcoming(ch, count) {
        var g = guideOf(ch);
        if (!g) return [];
        var list = Xmltv.upcoming(g, ch.tvgId, now, count);
        if (list.length === 0 && ch.name)
            list = Xmltv.upcoming(g, ch.name, now, count);
        return list;
    }

    function rebuild() {
        var list = Sources.channels(model, catalog, parsed);
        var hasGuide = false;
        for (var gid in guides) { hasGuide = true; break; }
        for (var i = 0; i < list.length; i++) {
            if (!hasGuide) { list[i].now = ""; continue; }
            var up = upcoming(list[i], 1);
            list[i].now = up.length > 0 && up[0].start <= now ? "Сейчас: " + up[0].title : "";
        }
        var live = [], vod = [];
        var catalogs = Vod.yearCatalogs(list);
        for (var c = 0; c < list.length; c++) {
            if (Vod.isFilm(list[c], catalogs)) {
                list[c].film = true;
                vod.push(list[c]);
            } else {
                live.push(list[c]);
            }
        }
        channels = live;
        films = vod;
    }

    function filmByKey(key) {
        for (var i = 0; i < films.length; i++)
            if (films[i].key === key)
                return films[i];
        return null;
    }

    function indexOfKey(key) {
        for (var i = 0; i < channels.length; i++)
            if (channels[i].key === key)
                return i;
        return -1;
    }

    function plural(n, one, few, many) {
        var a = n % 10, b = n % 100;
        if (a === 1 && b !== 11)
            return one;
        if (a >= 2 && a <= 4 && (b < 12 || b > 14))
            return few;
        return many;
    }

    function sourceRows() {
        var rows = [];
        for (var i = 0; i < model.sources.length; i++) {
            var s = model.sources[i];
            var n = 0, f = 0, series = 0;
            for (var j = 0; j < channels.length; j++)
                if (channels[j].sourceId === s.id) n++;
            for (var fi = 0; fi < films.length; fi++) {
                if (films[fi].sourceId !== s.id)
                    continue;
                if (Vod.seriesOf(films[fi]))
                    series++;
                else
                    f++;
            }
            var how = s.kind === "pack" ? "Встроенный пакет" : s.origin === "usb" ? "С флешки, копия в машине" :
                s.origin === "phone" ? "С телефона" : s.url ? "По адресу" : "В машине";
            var count = "";
            if (n || (!f && !series))
                count = n + " " + plural(n, "канал", "канала", "каналов");
            if (f)
                count += (count ? " \u00b7 " : "") + f + " " + plural(f, "фильм", "фильма", "фильмов");
            if (series)
                count += (count ? " \u00b7 " : "") + series + " " + plural(series, "серия", "серии", "серий");
            rows.push({ sid: s.id, title: s.name, detail: how + " \u00b7 " + count, kind: "source",
                        removable: s.kind !== "pack" || !isDefaultPack(s.packId), packId: s.packId || "",
                        section: "Мои источники" });
        }
        var packs = availablePacks();
        for (var k = 0; k < packs.length; k++)
            rows.push({ sid: "", title: packs[k].title, detail: packs[k].detail, kind: "pack", removable: false,
                        packId: packs[k].packId, section: "Пакеты в одно касание" });
        if (!hasPlaylistUrl("https://iptv-org.github.io/iptv/index.m3u"))
            rows.push({ sid: "", title: "IPTV index", detail: "https://iptv-org.github.io/iptv/index.m3u", kind: "pack",
                        removable: false, packId: "iptv-org", section: "Списки" });
        if (!hasPlaylistUrl("https://archive.org/download/his_girl_friday/his_girl_friday_512kb.mp4"))
            rows.push({ sid: "", title: "His Girl Friday", detail: "Internet Archive, общественное достояние", kind: "pack",
                        removable: false, packId: "archive-his-girl-friday", section: "Списки" });
        return rows;
    }

    function isDefaultPack(packId) {
        var pack = Sources.findPack(catalog, packId);
        return !!pack && !!pack["default"];
    }

    function hasPlaylistUrl(url) {
        for (var i = 0; i < model.sources.length; i++)
            if (model.sources[i].url === url)
                return true;
        return false;
    }

    function addNamedPlaylist(name, url) {
        if (hasPlaylistUrl(url))
            return;
        var id = Sources.addPlaylist(model, { name: name, url: url, origin: "url" });
        loadPlaylist(Sources.findSource(model, id));
        save();
        rebuild();
        toast.show("Список добавлен. Запись, которую плеер не откроет, скажет почему.");
    }

    function availablePacks() {
        var out = [];
        for (var i = 0; i < catalog.packs.length; i++) {
            var p = catalog.packs[i];
            if (!Sources.hasPack(model, p.id))
                out.push({ packId: p.id, title: Sources.text(p.name), detail: p.channels.length + " кан. \u00b7 " + Sources.text(p.description) });
        }
        return out;
    }

    function addPack(packId) {
        if (packId === "iptv-org") {
            addNamedPlaylist("IPTV index", "https://iptv-org.github.io/iptv/index.m3u");
            return;
        }
        if (packId === "archive-his-girl-friday") {
            var filmId = Sources.addPlaylist(model, { name: "His Girl Friday", url: "", origin: "url",
                text: "#EXTM3U\n#EXTINF:5505,His Girl Friday\nhttps://archive.org/download/his_girl_friday/his_girl_friday_512kb.mp4\n" });
            loadPlaylist(Sources.findSource(model, filmId));
            save();
            rebuild();
            toast.show("Фильм добавлен.");
            return;
        }
        if (Sources.addPack(model, catalog, packId)) {
            save();
            rebuild();
            var pack = Sources.findPack(catalog, packId);
            toast.show("Добавлено: " + Sources.text(pack.name));
        }
        revision++;
        page = "";
    }

    function removeSource(id) {
        Sources.removeSource(model, id);
        delete parsed[id];
        delete guides[id];
        save();
        rebuild();
        revision++;
    }

    // ---- checking and adding an own playlist ------------------------------------------------
    // entry: {url | text, baseUrl, epgUrl, name, origin, fileName}
    function check(entry) {
        candidate = { busy: true, entry: entry };
        if (entry.text !== undefined) {
            examine(entry, entry.text, entry.baseUrl || "");
            return;
        }
        request("fetch", entry.url, function (r) {
            if (r.status !== 200) {
                candidate = { error: "Не удалось загрузить: " + (r.error || "HTTP " + r.status), entry: entry };
                return;
            }
            examine(entry, r.text, r.url || entry.url);
        });
    }

    function examine(entry, text, baseUrl) {
        var kind = M3u.detect(text);
        if (kind === "json") {
            var f = Sources.readSourcesFile(text);
            candidate = f.error ? { error: f.error, entry: entry } :
                { entry: entry, sourcesFile: f, hasPasswords: f.hasPasswords,
                  summary: { kind: "sources", channels: f.entries.length, groups: 0, withGuide: 0, unsupported: f.unsupported } };
            return;
        }
        if (kind === "xmltv") {
            candidate = { error: "Это программа передач (XMLTV), а не плейлист. Укажите её в поле «Программа передач».", entry: entry };
            return;
        }
        if (kind === "unknown") {
            candidate = { error: "Это не плейлист M3U.", entry: entry };
            return;
        }
        var p = M3u.parse(text, baseUrl);
        if (kind === "hls") {
            p.channels[0].name = entry.name || "Поток";
            p.channels[0].url = baseUrl || entry.url;
        }
        var epg = entry.epgUrl || p.tvgUrls[0] || "";
        var keepText = entry.text !== undefined ? text : "";
        if (!epg || p.channels.length === 0) {
            candidate = { entry: entry, parsed: p, text: keepText, baseUrl: baseUrl, summary: Sources.summarize(p, 0) };
            return;
        }
        if (!guideUrl(epg)) {
            candidate = { entry: entry, parsed: p, text: keepText, baseUrl: baseUrl, guide: null, epgUrl: "",
                          summary: Sources.summarize(p, 0) };
            return;
        }
        candidate = { busy: true, entry: entry };
        request("fetch", epg, function (r) {
            var g = r.status === 200 && !/\.gz(\?|#|$)/i.test(r.url || "") && guideText(r.text) ? Xmltv.parse(r.text, keepIds(p)) : null;
            candidate = { entry: entry, parsed: p, text: keepText, baseUrl: baseUrl, guide: g, epgUrl: g ? epg : "",
                          epgText: g && entry.origin !== "url" ? r.text : "", summary: Sources.summarize(p, Xmltv.channelsWithGuide(g, p.channels)) };
        });
    }

    function guideUrl(epg) {
        return !!epg && !/\.gz(\?|#|$)/i.test(epg);
    }

    function guideText(text) {
        if (!text || text.length > 1500000)
            return false;
        if (text.charCodeAt(0) === 0x1f && text.charCodeAt(1) === 0x8b)
            return false;
        var head = text.substring(0, 240);
        return head.indexOf("<") >= 0 && (head.indexOf("tv") >= 0 || head.indexOf("channel") >= 0 || head.indexOf("programme") >= 0);
    }

    function addCandidate() {
        var c = candidate;
        if (!c || !c.summary)
            return;
        var added = 0;
        if (c.sourcesFile) {
            for (var i = 0; i < c.sourcesFile.entries.length; i++) {
                var e = c.sourcesFile.entries[i];
                var sid = Sources.addPlaylist(model, { name: e.name, url: e.url, epgUrl: e.epgUrl, origin: c.entry.origin });
                loadPlaylist(Sources.findSource(model, sid));
                added++;
            }
            toast.show("Добавлено источников: " + added);
        } else {
            var id = Sources.addPlaylist(model, {
                name: c.entry.name, url: c.entry.url || "", epgUrl: c.epgUrl || c.entry.epgUrl || "",
                text: c.text, epgText: c.epgText || "", origin: c.entry.origin, fileName: c.entry.fileName || "", fileUrl: c.baseUrl || ""
            });
            parsed[id] = c.parsed;
            if (c.guide) guides[id] = c.guide;
            toast.show("Добавлено: " + c.summary.channels + " " + plural(c.summary.channels, "канал", "канала", "каналов") +
                       ", " + (c.summary.films || 0) + " " + plural(c.summary.films || 0, "фильм", "фильма", "фильмов") +
                       ", " + (c.summary.series || 0) + " " + plural(c.summary.series || 0, "серия", "серии", "серий"));
        }
        save();
        rebuild();
        revision++;
        candidate = null;
        closePages();
        tab = 0;
    }

    function receivedFromPhone(payload) {
        var data;
        try { data = JSON.parse(payload); } catch (e) {
            candidate = { error: "Телефон прислал непонятные данные." };
            return;
        }
        if (data.kind === "m3u-text")
            check({ text: data.text || "", name: data.name || "", epgUrl: data.epg || "", origin: "phone", fileName: data.fileName || "" });
        else
            check({ url: data.url || "", name: data.name || "", epgUrl: data.epg || "", origin: "phone" });
    }

    function openPage(p) {
        candidate = null;
        page = p;
        if (p === "usb")
            wantsUsbScan();
        if (p === "phone") {
            relayInfo = { state: "idle" };
            wantsRelay(model.relay || Sources.DEFAULT_RELAY, addPageUrl);
        }
        if (p === "logs") {
            if (watching)
                leaveWatch();
            logSendInfo = { state: "sending" };
            wantsSendLogs();
        }
    }

    // Text from a hardware keyboard (desktop preview); on the unit only the on-screen keyboard types.
    function typeText(text, erase) {
        if (page !== "url" || !Motion.typingAllowed(carRestricted))
            return false;
        urlPage.edit(urlPage.activeField, erase ? "erase" : "type", text);
        return true;
    }

    function closePages() {
        if (page === "phone")
            cancelRelay();
        if (page === "logs")
            cancelSendLogs();
        page = "";
        candidate = null;
    }

    function pageBack() {
        if (page === "add") closePages();
        else if (page === "logs") { cancelSendLogs(); page = ""; }
        else { if (page === "phone") cancelRelay(); candidate = null; page = "add"; }
    }

    // ---- playback --------------------------------------------------------------------------
    function tune(index) {
        if (index < 0 || index >= channels.length)
            return;
        var ch = channels[index];
        watching = true;
        currentKey = ch.key;
        lastLiveKey = ch.key;
        model.last = ch.key;
        model.lastLive = ch.key;
        save();
        playChannel(ch);
    }

    function noteFrame(w, h) {
        if (!(w > 0) || !(h > 0))
            return;
        if (w === frameWidth && h === frameHeight)
            return;
        frameWidth = w;
        frameHeight = h;
        wantsMaxHeight(frameHeight);
        // A choice still opening reads this frame when the master playlist returns.
        // A channel that is already playing is chosen again for the new frame.
        if (started && watching && current && !current.film && !opening)
            playChannel(current);
    }

    // Pick the HLS variant that fits the picture frame. A larger stream is not played.
    function playChannel(ch) {
        tuneToken = tuneToken + 1;
        var token = tuneToken;
        quality = "";
        chosenBandwidth = 0;
        opening = true;
        filmWatch = !!ch.film;
        filmRefuse = Vod.refusal(ch.url);
        video.stop();
        wantsStop();
        if (filmRefuse !== "") {
            opening = false;
            return;
        }
        if (Vod.fileFilm(ch.url)) {
            // Keep "Подключаюсь" until the file index is read and a picture can start.
            // A large MP4 can stay black for several seconds after play() is called.
            video.play(ch.url);
            seekTimer.start();
            openWatch.start();
            return;
        }
        request("fetch", ch.url, function (r) {
            if (token !== tuneToken)
                return;
            var url = ch.url;
            if (r.status !== 200 || !r.text) {
                filmRefuse = ch.film ? "Этот файл сейчас не открывается." : "";
                opening = false;
                if (!ch.film)
                    video.play(ch.url);
                return;
            }
            // The unit used to answer with the address before the redirect. Relative variants then missed the stream.
            if (r.url)
                ch = { name: ch.name, url: r.url, film: ch.film, key: ch.key, group: ch.group };
            var offered = r.status === 200 ? Hls.variants(r.text, r.url || ch.url) : [];
            if (r.status === 200 && (Hls.isMaster(r.text) || offered.length)) {
                var v = Hls.chooseForFrame(offered, frameWidth, frameHeight);
                if (!v) {
                    filmRefuse = "Нет потока H.264, который плеер открывает.";
                    opening = false;
                    video.stop();
                    return;
                }
                if (v) {
                    url = v.uri;
                    quality = v.width && v.height ? v.width + "x" + v.height : (v.height ? v.height + "p" : "");
                    chosenBandwidth = v.bandwidth;
                    wantsVariant(v.width, v.height, v.bandwidth);
                    logLine("[player] " + ch.name + ": variant " + v.width + "x" + v.height + " " + v.profile + " " + v.bandwidth);
                } else {
                    logLine("[player] " + ch.name + ": no H.264 variant");
                }
                if (ch.film) {
                    request("fetch", url, function (m) {
                        if (token !== tuneToken)
                            return;
                        if (m.status === 200 && Vod.tooLong(m.text)) {
                            filmRefuse = "Фильм длиннее, чем плеер сейчас открывает.";
                            opening = false;
                            video.stop();
                            return;
                        }
                        opening = false;
                        video.play(url);
                    });
                    return;
                }
            } else if (ch.film && r.status === 200 && Vod.tooLong(r.text)) {
                filmRefuse = "Фильм длиннее, чем плеер сейчас открывает.";
                opening = false;
                video.stop();
                return;
            }
            opening = false;
            video.play(url);
        });
    }

    function filmTab(film) {
        return film && Vod.seriesOf(film) ? 2 : 1;
    }

    function watchFilm(film) {
        pendingSeek = 0;
        seekNote = "";
        tab = filmTab(film);
        watching = true;
        currentKey = film.key;
        model.last = film.key;
        save();
        playChannel(film);
    }

    function closeSeriesPage() {
        if (seriesView)
            seriesView.closeBrowse();
        if (filmsView)
            filmsView.closeBrowse();
    }

    function showChannels() {
        logLine("[page] channels");
        closeSeriesPage();
        tab = 0;
    }

    function leaveWatch() {
        savePlace();
        pendingSeek = 0;
        seekHeld = false;
        seekTimer.stop();
        watching = false;
        videoOnly = false;
        opening = false;
        openWatch.stop();
        quality = "";
        chosenBandwidth = 0;
        video.stop();
        wantsStop();
        logLine("[page] back");
        if (filmWatch) {
            var series = false;
            var film = filmByKey(currentKey);
            if (film && Vod.seriesOf(film))
                series = true;
            filmWatch = false;
            filmRefuse = "";
            if (channels.length && indexOfKey(currentKey) < 0) {
                if (lastLiveKey && indexOfKey(lastLiveKey) >= 0)
                    currentKey = lastLiveKey;
                else
                    currentKey = channels[0].key;
            }
            closeSeriesPage();
            return series;
        }
        return false;
    }

    function leaveToList() {
        var series = leaveWatch();
        if (series)
            showChannels();
        else if (tab === 1 || tab === 2)
            closeSeriesPage();
    }

    function openTab(index) {
        videoOnly = false;
        if (page !== "")
            closePages();
        logLine("[page] tab " + index);
        if (watching)
            leaveWatch();
        if (index === 0)
            showChannels();
        else {
            if (index !== 2)
                closeSeriesPage();
            tab = index;
        }
    }

    function resumeFilm(film) {
        var places = model.places || ({});
        pendingSeek = places[film.key] || 0;
        seekTries = 0;
        seekIssued = 0;
        seekHeld = false;
        seekNote = "";
        tab = filmTab(film);
        watching = true;
        currentKey = film.key;
        model.last = film.key;
        save();
        playChannel(film);
        if (pendingSeek > 0)
            opening = true;
    }

    function placeMap(tick) {
        return model.places || ({});
    }

    function savePlace() {
        if (!filmWatch || !currentKey)
            return;
        var at = video.positionMs();
        if (!(at > 0))
            return;
        var next = {}, old = model.places || ({});
        for (var key in old)
            next[key] = old[key];
        next[currentKey] = at;
        model.places = next;
        placeTick = placeTick + 1;
        save();
    }

    function nextFilm() {
        return Vod.nextEpisode(films, currentKey);
    }

    function step(delta) {
        if (filmWatch && films.length > 0) {
            var at = 0;
            for (var f = 0; f < films.length; f++)
                if (films[f].key === currentKey) at = f;
            var next = at + delta;
            if (next < 0 || next >= films.length) return;
            if (films[next].group !== films[at].group) return;
            watchFilm(films[next]);
            return;
        }
        if (channels.length === 0) return;
        var i = currentIndex < 0 ? 0 : (currentIndex + delta + channels.length) % channels.length;
        tune(i);
    }

    function steering(key) {
        if (key === "next") step(1);
        else if (key === "previous") step(-1);
        else if (key === "playpause") video.togglePause();
    }
    onSteeringSerialChanged: steering(steeringKey)
    onPlayerDetailChanged: {
        if (playerDetail.indexOf("переход не удался") >= 0)
            seekNote = "Переход не удался";
        else if (seekNote !== "" && playerState === "playing")
            seekNote = "";
    }

    Keys.onPressed: {
        if (event.key === Qt.Key_MediaNext) steering("next");
        else if (event.key === Qt.Key_MediaPrevious) steering("previous");
        else if (event.key === Qt.Key_MediaTogglePlayPause || event.key === Qt.Key_MediaPlay || event.key === Qt.Key_MediaPause) steering("playpause");
        else return;
        event.accepted = true;
    }

    Timer {
        interval: 15000; running: true; repeat: true
        onTriggered: root.retryPlaylists()
    }

    Timer {
        id: openWatch
        interval: 200
        repeat: true
        onTriggered: {
            if (!root.opening) {
                stop();
                return;
            }
            if (root.pendingSeek > 0)
                return;
            var s = video.state_;
            if (s === "playing" || s === "paused" || s === "error" || root.filmRefuse !== "") {
                root.opening = false;
                stop();
            }
        }
    }

    Timer {
        id: seekTimer
        interval: 800
        repeat: true
        onTriggered: {
            if (!(root.pendingSeek > 0)) {
                stop();
                return;
            }
            root.seekTries = root.seekTries + 1;
            if (!root.seekHeld && video.state_ === "playing") {
                video.togglePause();
                root.seekHeld = true;
            }
            if (root.seekTries > 50) {
                root.pendingSeek = 0;
                root.opening = false;
                if (root.seekHeld && video.state_ === "paused")
                    video.togglePause();
                root.seekHeld = false;
                stop();
                return;
            }
            if (!video.canSeek())
                return;
            var at = video.positionMs();
            if (at > 0 && Math.abs(at - root.pendingSeek) < 2500) {
                root.pendingSeek = 0;
                root.opening = false;
                if (root.seekHeld && video.state_ === "paused")
                    video.togglePause();
                root.seekHeld = false;
                stop();
                return;
            }
            if (root.seekIssued === 0 || root.seekTries - root.seekIssued >= 5) {
                root.seekIssued = root.seekTries;
                video.seekMs(root.pendingSeek);
            }
        }
    }

    Timer {
        interval: 30000; running: true; repeat: true
        onTriggered: {
            root.now = new Date().getTime();
            var any = false;
            for (var id in root.guides) { any = true; break; }
            if (any) root.rebuild();
        }
    }

    // ---- the screen ------------------------------------------------------------------------
    Rectangle {
        // the title in the unit's banner above the widget
        x: root.placeX; y: root.placeY - root.banner
        width: root.placeWidth; height: root.banner
        visible: root.banner > 0
        color: Theme.bg
        Text {
            x: 28; anchors.bottom: parent.bottom; anchors.bottomMargin: 18
            text: "Sensus TV"; color: Theme.text; font.family: Theme.font; font.pixelSize: 44
        }
    }

    Rectangle {
        id: place
        x: root.placeX; y: root.placeY
        width: root.placeWidth; height: root.placeHeight
        color: Theme.bg
        clip: true

        VideoArea {
            id: video
            objectName: "video"
            visible: root.watching || !root.full
            x: root.full ? 0 : Math.round((parent.width - width) / 2)
            y: root.full && root.videoOnly ? Math.round((parent.height - height) / 2) : 0
            width: root.full ? parent.width : Math.round(height * 16 / 9)
            height: root.full ? Math.round(parent.width * 9 / 16) : parent.height - nowBar.height
            backendUrl: root.videoBackend
            pictureAllowed: root.pictureAllowed
            motionBadge: Motion.badge(root.carRestricted, root.testOverride)
            overrideBadge: Motion.overrideBadge(root.testOverride)
            channelName: root.current ? root.current.name : ""
            programme: root.current ? root.current.now : ""
            filmMode: root.filmWatch
            refuseText: root.filmRefuse
            opening: root.opening
            hostState: root.playerState
            quality: root.quality
            playerDetail: root.playerDetail
            covered: root.page !== "" || (root.full && !root.watching)
            onTapped: if (root.full && root.pictureAllowed) root.videoOnly = !root.videoOnly
            onWantsPlay: root.wantsPlay(url)
            onWantsStop: root.wantsStop()
            onWantsPause: root.wantsPause(paused ? 1 : 0)
            onWantsSeek: { root.seekNote = ""; root.wantsSeek(ms); }
            onRetry: if (root.current) root.playChannel(root.current)
            hostClock: root.playerClock
            onPlaced: { root.noteFrame(w, h); root.videoPlace(x, y, w, h, picture ? 1 : 0); }
        }

        // video only: programme above and below, tap to return
        Text {
            visible: root.videoOnly && root.full
            x: Theme.pad; y: Theme.shade + Theme.pad
            width: parent.width - 2 * Theme.pad
            text: root.current ? (root.filmWatch ? root.current.name : (root.currentIndex + 1) + "  " + root.current.name) : ""
            wrapMode: Text.WordWrap
            color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.sizeTitle
        }
        Text {
            visible: root.videoOnly && root.full
            x: Theme.pad; y: video.y + video.height + Theme.pad
            width: parent.width - 2 * Theme.pad
            wrapMode: Text.WordWrap
            text: root.current && root.current.now ? root.current.now : "Нажмите на видео, чтобы вернуться"
            color: Theme.textDim; font.family: Theme.font; font.pixelSize: Theme.sizeBody
        }

        NowBar {
            id: nowBar
            objectName: "nowBar"
            visible: (!root.videoOnly || !root.full) && (root.watching || !root.full)
            y: root.full ? video.y + video.height : parent.height - height
            width: parent.width
            number: root.currentIndex >= 0 ? String(root.currentIndex + 1) : ""
            channelName: root.current ? root.current.name : ""
            programme: root.seekNote !== "" ? root.seekNote : (root.current ? root.current.now : "")
            paused: video.state_ === "paused"
            favorite: root.current ? root.current.favorite : false
            compact: !root.full
            film: root.filmWatch
            testBadge: root.testOverride
            onPrevious: root.step(-1)
            onNext: root.step(1)
            onPlayPause: { video.togglePause(); root.savePlace(); }
            onToggleFavorite: {
                if (!root.current) return;
                Sources.toggleFavorite(root.model, root.current.key);
                root.save();
                root.rebuild();
            }
            onExpand: root.wantsFullScreen()
        }

        Item {
            id: timeline
            visible: root.watching && root.filmWatch && root.full && !root.videoOnly && video.canSeek() && root.pictureAllowed
            x: Theme.pad
            y: nowBar.y + nowBar.height
            width: parent.width - 2 * Theme.pad
            height: 72
            function clock(ms) {
                var s = Math.floor((ms > 0 ? ms : 0) / 1000);
                var h = Math.floor(s / 3600);
                var m = Math.floor((s % 3600) / 60);
                var sec = s % 60;
                var mm = (h > 0 && m < 10 ? "0" : "") + m;
                var ss = (sec < 10 ? "0" : "") + sec;
                return h > 0 ? h + ":" + mm + ":" + ss : m + ":" + ss;
            }
            function seekAt(x) {
                var span = video.durationMs();
                if (!(span > 0) || width <= 0)
                    return;
                var at = Math.round(span * Math.max(0, Math.min(width, x)) / width);
                video.seekMs(at);
            }
            Text {
                x: 0
                y: 0
                text: timeline.clock(video.positionMs())
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            Text {
                anchors.right: parent.right
                y: 0
                text: timeline.clock(video.durationMs())
                color: Theme.textDim
                font.family: Theme.font
                font.pixelSize: Theme.sizeSmall
            }
            Rectangle {
                id: track
                x: 0
                y: 40
                width: parent.width
                height: 16
                radius: 8
                color: Theme.surface
                Rectangle {
                    width: video.durationMs() > 0 ? Math.round(parent.width * video.positionMs() / video.durationMs()) : 0
                    height: parent.height
                    radius: 8
                    color: Theme.accent
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: timeline.seekAt(mouse.x)
                onPositionChanged: if (pressed) timeline.seekAt(mouse.x)
            }
        }

        Flow {
            id: filmControls
            visible: root.watching && root.filmWatch && root.full && !root.videoOnly
            x: Theme.pad
            y: timeline.visible ? timeline.y + timeline.height : nowBar.y + nowBar.height
            width: parent.width - 2 * Theme.pad
            spacing: 8
            height: childrenRect.height
            SensusButton {
                width: 168
                pixels: Theme.sizeSmall
                label: video.state_ === "paused" ? "Продолжить" : "Пауза"
                onTapped: { video.togglePause(); root.savePlace(); }
            }
            SensusButton {
                width: 100
                pixels: Theme.sizeSmall
                visible: video.canSeek()
                label: "−10 с"
                onTapped: video.seekBy(-10000)
            }
            SensusButton {
                width: 100
                pixels: Theme.sizeSmall
                visible: video.canSeek()
                label: "+10 с"
                onTapped: video.seekBy(10000)
            }
            SensusButton {
                width: 280
                pixels: Theme.sizeSmall
                visible: !!root.nextFilm()
                label: "Следующая серия"
                onTapped: { var n = root.nextFilm(); if (n) root.watchFilm(n); }
            }
            SensusButton {
                width: 160
                pixels: Theme.sizeSmall
                label: "К списку"
                onTapped: root.leaveToList()
            }
        }

        SensusButton {
            id: channelBack
            visible: root.watching && !root.filmWatch && root.full && !root.videoOnly
            x: Theme.pad
            y: nowBar.y + nowBar.height + 8
            width: 180
            label: "К списку"
            onTapped: root.leaveToList()
        }

        Rectangle {
            id: browseHead
            visible: root.full && !root.watching && !root.videoOnly && root.tab === 0 && root.page === ""
            y: Theme.shade
            width: parent.width
            height: 96
            color: Theme.bg
            Text {
                x: Theme.pad
                y: 12
                width: parent.width - 220
                text: root.current && !root.filmWatch ? root.current.name : "Канал не выбран"
                elide: Text.ElideRight
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.sizeBody
            }
            Text {
                x: Theme.pad
                y: 52
                width: parent.width - 220
                visible: root.testOverride
                text: "ТЕСТ: видео без учёта движения"
                elide: Text.ElideRight
                color: "#ff5fd2"
                font.family: Theme.font
                font.pixelSize: Theme.sizeTiny
            }
            SensusButton {
                anchors.right: parent.right
                anchors.rightMargin: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                width: 180
                primary: true
                label: "Смотреть"
                onTapped: {
                    if (root.current && !root.current.film && root.indexOfKey(root.currentKey) >= 0) {
                        root.tune(root.currentIndex);
                    } else if (root.channels.length) {
                        root.tune(0);
                    }
                }
            }
        }

        TabBar {
            id: tabs
            objectName: "tabs"
            visible: root.full && root.page === ""
            z: 2
            y: {
                if (root.videoOnly)
                    return parent.height - height;
                var raw = root.watching ? (filmControls.visible ? filmControls.y + filmControls.height : (channelBack.visible ? channelBack.y + channelBack.height + 8 : nowBar.y + nowBar.height)) : (browseHead.visible ? browseHead.y + browseHead.height : Theme.shade);
                var last = parent.height - height;
                return raw > last ? last : raw;
            }
            width: parent.width
            labels: ["Каналы", "Фильмы", "Сериалы", "Источники", "Настройки"]
            current: root.tab
            onPicked: root.openTab(index)
        }

        Item {
            id: content
            visible: root.full && !root.videoOnly && !root.watching && root.page === ""
            y: tabs.y + tabs.height
            width: parent.width
            height: parent.height - y
            clip: true

            ChannelsView {
                anchors.fill: parent
                visible: root.tab === 0
                channels: root.channels
                currentKey: root.currentKey
                offerGuide: false
                onPicked: root.tune(index)
                onAddPlaylist: root.openPage("add")
                onFavoriteToggled: {
                    Sources.toggleFavorite(root.model, root.channels[index].key);
                    root.save();
                    root.rebuild();
                }
            }
            FilmsView {
                id: filmsView
                anchors.fill: parent
                visible: root.tab === 1
                mode: "films"
                films: root.films
                places: root.placeMap(root.placeTick)
                playingFilm: root.watching && root.filmWatch ? root.current : null
                onWatch: root.watchFilm(film)
                onResume: root.resumeFilm(film)
                onAddPlaylist: root.openPage("add")
                onChannelsWanted: root.openTab(0)
            }
            FilmsView {
                id: seriesView
                anchors.fill: parent
                visible: root.tab === 2
                mode: "series"
                films: root.films
                places: root.placeMap(root.placeTick)
                playingFilm: root.watching && root.filmWatch ? root.current : null
                onWatch: root.watchFilm(film)
                onResume: root.resumeFilm(film)
                onAddPlaylist: root.openPage("add")
                onChannelsWanted: root.openTab(0)
            }
            SourcesView {
                anchors.fill: parent
                visible: root.tab === 3
                rows: root.started ? root.sourceRowsFor(root.revision, root.channels) : []
                onAddTapped: root.openPage("add")
                onPackTapped: root.addPack(packId)
                onRemoveTapped: root.removeSource(sourceId)
            }
            SettingsView {
                anchors.fill: parent
                visible: root.tab === 4
                version: root.version
                revealed: root.testRevealed
                testOverride: root.testOverride
                onRevealTest: root.testRevealed = true
                onTestOverrideToggled: root.setTestOverride(!root.testOverride)
                onDiagnosticsTapped: root.openPage("diagnostics")
                onSendLogsTapped: root.openPage("logs")
            }
        }

        AddSourcePage {
            objectName: "addPage"
            z: 4
            y: Theme.shade
            width: parent.width
            height: parent.height - Theme.shade
            visible: root.page === "add"
            packs: root.page === "add" && root.revision >= 0 ? root.availablePacks() : []
            onBack: root.pageBack()
            onByUrl: root.openPage("url")
            onByUsb: root.openPage("usb")
            onByPhone: root.openPage("phone")
            onPackTapped: root.addPack(packId)
        }
        UrlPage {
            id: urlPage
            objectName: "urlPage"
            z: 4
            y: Theme.shade
            width: parent.width
            height: parent.height - Theme.shade
            visible: root.page === "url"
            typingAllowed: Motion.typingAllowed(root.carRestricted)
            candidate: root.page === "url" ? root.candidate : null
            onBack: root.pageBack()
            onCheck: root.check({ url: url, epgUrl: epg, name: name, origin: "url" })
            onAdd: root.addCandidate()
        }
        UsbPage {
            objectName: "usbPage"
            z: 4
            y: Theme.shade
            width: parent.width
            height: parent.height - Theme.shade
            visible: root.page === "usb"
            usb: root.usbInfo
            candidate: root.page === "usb" ? root.candidate : null
            onBack: root.pageBack()
            onOpen: {
                root.candidate = { busy: true };
                root.request("file", path, function (r) {
                    if (r.status !== 200) {
                        root.candidate = { error: "Файл не читается: " + (r.error || r.status) };
                        return;
                    }
                    root.check({ text: r.text, baseUrl: r.url, name: name.replace(/\.(m3u8?|json)$/i, ""), origin: "usb", fileName: name });
                });
            }
            onAdd: root.addCandidate()
        }
        QrPage {
            objectName: "qrPage"
            z: 4
            y: Theme.shade
            width: parent.width
            height: parent.height - Theme.shade
            visible: root.page === "phone"
            relay: root.relayInfo
            candidate: root.page === "phone" ? root.candidate : null
            onBack: root.pageBack()
            onAdd: root.addCandidate()
            onRetry: root.openPage("phone")
        }
        LogsPage {
            objectName: "logsPage"
            z: 4
            y: Theme.shade
            width: parent.width
            height: parent.height - Theme.shade
            visible: root.page === "logs"
            send: root.logSendInfo
            onBack: root.pageBack()
            onAgain: root.openPage("logs")
        }

        Item {
            anchors.fill: parent
            visible: false
            Rectangle { anchors.fill: parent; color: Theme.bg }
            SensusButton {
                x: Theme.pad
                y: 16
                width: 180
                label: "Назад"
                onTapped: root.closePages()
            }
            GuideView {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.top: parent.top
                anchors.topMargin: 96
                channelName: root.current && !root.current.film ? root.current.name : ""
                programmes: root.page === "guide" ? root.upcoming(root.current && !root.current.film ? root.current : (root.channels.length ? root.channels[0] : null), 24) : []
                hasGuide: !!root.guideOf(root.current && !root.current.film ? root.current : (root.channels.length ? root.channels[0] : null))
                now: root.now
            }
        }

        DiagnosticsPage {
            objectName: "diagnosticsPage"
            z: 4
            y: Theme.shade
            width: parent.width
            height: parent.height - Theme.shade
            visible: root.page === "diagnostics"
            restricted: root.carRestricted
            speedLevel: root.carSpeedLevel
            reports: root.carReports
            events: root.carEvents
            decision: root.decision
            testOverride: root.testOverride
            playerState: video.state_
            quality: root.quality
            chosenBandwidth: root.chosenBandwidth
            frameWidth: root.frameWidth
            frameHeight: root.frameHeight
            carSource: root.carSource
            playerDetail: root.playerDetail
            unitInfo: root.unitInfo
            version: root.version
            channelName: root.current ? root.current.name : ""
            onBack: root.closePages()
        }

        Toast { id: toast; anchors.horizontalCenter: parent.horizontalCenter; y: parent.height - height - 32 }
    }

    function sourceRowsFor(revision, channels) {
        return sourceRows();
    }
}
