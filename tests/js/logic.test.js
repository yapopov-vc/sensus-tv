// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';

const test = require('node:test');
const assert = require('node:assert');
const { load } = require('../../tools/qmljs');

const Url = load('url.js');
const M3u = load('m3u.js');
const Hls = load('hls.js');
const Motion = load('motion.js');
const Xmltv = load('xmltv.js');
const Sources = load('sources.js');
const Vod = load('vod.js');

test('url: resolve relative references', () => {
  assert.strictEqual(Url.resolve('https://a.ru/x/y/index.m3u8', '720p.m3u8'), 'https://a.ru/x/y/720p.m3u8');
  assert.strictEqual(Url.resolve('https://a.ru/x/y/index.m3u8', '../z.m3u8'), 'https://a.ru/x/z.m3u8');
  assert.strictEqual(Url.resolve('https://a.ru/x/y/index.m3u8', '/root.m3u8'), 'https://a.ru/root.m3u8');
  assert.strictEqual(Url.resolve('https://a.ru:8443/x/i.m3u8', '//cdn.b.com/s.ts'), 'https://cdn.b.com/s.ts');
  assert.strictEqual(Url.resolve('https://a.ru/x/', 'http://c.org/p'), 'http://c.org/p');
});

test('url: parse host and port', () => {
  const u = Url.parse('https://user:pw@Live.Smotrim.ru:8443/vgtrk/0/a.m3u8?x=1#f');
  assert.strictEqual(u.host, 'live.smotrim.ru');
  assert.strictEqual(u.port, 8443);
  assert.strictEqual(u.path, '/vgtrk/0/a.m3u8');
  assert.strictEqual(Url.parse('http://a.ru/').port, 80);
  assert.strictEqual(Url.parse('not a url'), null);
});

test('url: host patterns', () => {
  assert.ok(Url.hostMatches('live.smotrim.ru', '*.smotrim.ru'));
  assert.ok(Url.hostMatches('smotrim.ru', '*.smotrim.ru'));
  assert.ok(!Url.hostMatches('evilsmotrim.ru', '*.smotrim.ru'));
  assert.ok(Url.hostMatches('freezona.net', 'freezona.*'));
  assert.ok(Url.hostMatches('www.freezona.co.uk', '*.freezona.*'));
  assert.ok(Url.hostMatches('kino.watch', 'kino.watch'));
  assert.ok(!Url.hostMatches('kino.watch.example.com', 'kino.watch'));
});

test('m3u: extended attributes, groups, VLC options, relative URLs', () => {
  const text = '\ufeff#EXTM3U x-tvg-url="guide.xml.gz, https://e.org/b.xml"\r\n' +
    '#EXTINF:-1 tvg-id="Russia1.ru" tvg-logo="https://l/1.png" group-title="Общие, ТВ",Россия 1\r\n' +
    '#EXTVLCOPT:http-user-agent=Mozilla/5.0\r\n' +
    'https://live.smotrim.ru/vgtrk/0/russia1-hd/index.m3u8\r\n' +
    '#EXTGRP:News\n#EXTINF:-1,DW\nstreams/dw.m3u8\n' +
    '# comment\n\n';
  const p = M3u.parse(text, 'https://host.example/lists/my.m3u');
  assert.strictEqual(p.kind, 'playlist');
  assert.deepStrictEqual(Array.from(p.tvgUrls), ['https://host.example/lists/guide.xml.gz', 'https://e.org/b.xml']);
  assert.strictEqual(p.channels.length, 2);
  assert.strictEqual(p.channels[0].name, 'Россия 1');
  assert.strictEqual(p.channels[0].group, 'Общие, ТВ');
  assert.strictEqual(p.channels[0].tvgId, 'Russia1.ru');
  assert.strictEqual(p.channels[0].userAgent, 'Mozilla/5.0');
  assert.strictEqual(p.channels[1].group, 'News');
  assert.strictEqual(p.channels[1].url, 'https://host.example/lists/streams/dw.m3u8');
});

test('m3u: a positive duration is kept, and a film is not a channel', () => {
  const text = '#EXTM3U\n' +
    '#EXTINF:-1 group-title="Эфир",Россия 1\nhttps://live.smotrim.ru/vgtrk/0/russia1-hd/index.m3u8\n' +
    '#EXTINF:5400 group-title="Кино",Фильм\nhttps://archive.org/download/example/film.mp4\n' +
    '#EXTINF:2700,Сериал S01E02\nhttps://example.org/s01e02.m3u8\n' +
    '#EXTINF:-1,Без длительности\nhttps://example.org/live.m3u8\n';
  const p = M3u.parse(text, 'https://example.org/list.m3u');
  assert.strictEqual(p.channels[0].duration, -1);
  assert.strictEqual(p.channels[1].duration, 5400);
  assert.strictEqual(Vod.isFilm(p.channels[0]), false);
  assert.strictEqual(Vod.isFilm(p.channels[1]), true);
  assert.strictEqual(Vod.isFilm(p.channels[3]), false);
  assert.strictEqual(Vod.episode('Сериал S01E02').episode, 2);
  assert.strictEqual(Vod.episode('Сериал сезон 1').season, 1);
  assert.strictEqual(Vod.episode('Сериал серия 3').episode, 3);
  assert.strictEqual(Vod.episode('Выпуск 4'), null);
  assert.strictEqual(Vod.episode('2x2'), null);
  assert.strictEqual(Vod.episode('2x2 HD'), null);
  assert.strictEqual(Vod.episode('2x2 (576p)'), null);
  assert.strictEqual(Vod.isFilm({ name: 'Вечерний фильм', group: 'Киноканалы', url: 'https://live.example.org/kino.m3u8', duration: -1 }), false);
  assert.strictEqual(Vod.isFilm({ name: 'SerialTV', group: 'Кинозалы', url: 'https://live.example.org/serialtv_live.m3u8', duration: -1 }), false);
  assert.strictEqual(Vod.isFilm({ name: '007: СПЕКТР (2015)', group: 'Фильмы', url: 'https://cdn.example.org/hls-vod/film/index.m3u8', duration: -1 }), true);
  assert.strictEqual(Vod.seriesOf({ name: 'Симпсоны (1989)', group: 'Фильмы', url: 'https://cdn.example.org/vod/S1_E1_Simpsons.m3u8', duration: -1 }).title, 'Симпсоны (1989)');
  assert.strictEqual(Vod.seriesOf({ name: 'Настоящий детектив (2014)', group: 'Movies', url: 'https://cdn.example.org/movie/01_seriya.m3u8', duration: -1 }).episode, 0);
  assert.strictEqual(Vod.isFilm({ name: '2x2', group: "CHILDREN'S", url: 'https://live.example.org/2x2.m3u8', duration: -1 }), false);
  assert.strictEqual(Vod.isFilm({ name: '2x2 (576p)', group: "CHILDREN'S", url: 'https://live.example.org/2x2.m3u8', duration: -1 }), false);
  assert.strictEqual(Vod.seriesOf({ name: '2x2 (576p)', group: "CHILDREN'S", url: 'https://live.example.org/2x2.m3u8', duration: -1 }), null);
  assert.strictEqual(Vod.seriesOf({ name: 'Крутой Уокер (1993)', group: 'Фильмы', url: 'https://cdn.example.org/vod/01_Badge_of_Honor.m3u8', duration: -1 }).title, 'Крутой Уокер (1993)');
  assert.strictEqual(Vod.seriesOf({ name: 'Поднятие уровня в одиночку (2024)', group: 'Movies', url: 'https://cdn.example.org/movie/Ken_01_BDRip.m3u8', duration: -1 }).title, 'Поднятие уровня в одиночку (2024)');
  assert.strictEqual(Vod.seriesOf({ name: 'Банши (2013)', group: 'Фильмы', url: 'https://cdn.example.org/vod/1x01_Pilot.m3u8', duration: -1 }).episode, 1);
  assert.strictEqual(Vod.seriesOf({ name: 'Братья по оружию (2001)', group: 'Фильмы', url: 'https://cdn.example.org/vod/Band_of_Brothers_E01.m3u8', duration: -1 }).episode, 1);
  assert.strictEqual(Vod.seriesOf({ name: 'Братья Карамазовы (1968)', group: 'Фильмы', url: 'https://cdn.example.org/vod/Bratya_Karamazovy_E01_1968.m3u8', duration: -1 }), null);
  assert.strictEqual(Vod.seriesOf({ name: 'Кувалда (1986)', group: 'Фильмы', url: 'https://cdn.example.org/vod/1_Under_The_Gun.m3u8', duration: -1 }), null);
  assert.strictEqual(Vod.seriesOf({ name: 'Иисус из Назарета (1977)', group: 'Фильмы', url: 'https://cdn.example.org/vod/Iisus_iz_Nazareta_1_1977.m3u8', duration: -1 }), null);
  assert.strictEqual(Vod.seriesOf({ name: 'Екатерина Великая', group: 'Фильмы', url: 'https://cdn.example.org/vod/Catherine_The_Great_1995.m3u8', duration: -1 }), null);
  assert.strictEqual(Vod.seriesOf({ name: 'Первый мститель: Противостояние (2016)', group: 'Фильмы', url: 'https://cdn.example.org/vod/1_mstitel.m3u8', duration: -1 }), null);
  assert.strictEqual(Vod.seriesOf({ name: 'Такси (1998)', group: 'Фильмы', url: 'https://cdn.example.org/vod/01_Taksi_Taxi_1998.m3u8', duration: -1 }), null);
  assert.strictEqual(Vod.seriesOf({ name: 'Звёздные войны: Эпизод 4 (1977)', group: 'Фильмы', url: 'https://cdn.example.org/vod/Star_Wars_Episode_IV.m3u8', duration: -1 }), null);
  const yearRows = [];
  for (let i = 0; i < 8; i++)
    yearRows.push({ name: 'Фильм ' + i + ' (200' + i + ')', group: 'Зал', url: 'https://cdn.example.org/play/' + i + '.m3u8', duration: -1 });
  yearRows.push({ name: 'Игрун 1997', group: 'Залы', url: 'https://cdn.example.org/hall.m3u8', duration: -1 });
  const catalogs = Vod.yearCatalogs(yearRows);
  assert.strictEqual(Vod.isFilm(yearRows[0], catalogs), true);
  assert.strictEqual(Vod.isFilm(yearRows[8], catalogs), false);
  assert.strictEqual(Vod.isFilm({ name: 'Сериал Пёс', group: 'Каналы', url: 'https://live.example.org/pes.m3u8', duration: -1 }), false);
  const grouped = Vod.library([
    { key: 'a', name: 'Сериал S01E01', duration: 100, group: '', sourceName: 'Дом' },
    { key: 'b', name: 'Сериал S01E02', duration: 100, group: '', sourceName: 'Дом' },
    { key: 'c', name: 'Фильм', duration: 200, group: 'Кино', sourceName: 'Дом' },
  ]);
  assert.strictEqual(Vod.only(grouped, 'series').length, 1);
  assert.strictEqual(Vod.only(grouped, 'series')[0].title, 'Сериал');
  assert.strictEqual(Vod.only(grouped, 'film').length, 1);
  const chapters = Vod.library([
    { key: 'e1', name: 'Flash Gordon S01E01 The Planet of Peril', duration: 100, group: '', sourceName: 'Archive' },
    { key: 'e2', name: 'Flash Gordon S01E02 The Tunnel of Terror', duration: 100, group: '', sourceName: 'Archive' },
  ]);
  assert.strictEqual(Vod.only(chapters, 'series').length, 1);
  assert.strictEqual(Vod.only(chapters, 'series')[0].title, 'Flash Gordon');
  assert.strictEqual(Vod.only(chapters, 'series')[0].episodes.length, 2);
  assert.ok(Vod.only(chapters, 'series')[0].episodes[0].title.indexOf('серия 1') >= 0);
  const named = Vod.library([
    { key: 'arc', name: 'Аркейн (2021)', duration: -1, group: 'Фильмы', url: 'https://cdn.example.org/content/Arcane_Season_01_Episode_01.m3u8' },
  ]);
  assert.strictEqual(Vod.only(named, 'series').length, 1);
  assert.ok(Vod.only(named, 'series')[0].episodes[0].title.indexOf('Сезон 1, серия 1') >= 0);
  assert.strictEqual(Vod.nextEpisode([
    { key: 'a', name: 'Сериал S01E01', group: '' },
    { key: 'b', name: 'Сериал S01E02', group: '' },
  ], 'a').key, 'b');
  assert.strictEqual(Vod.nextEpisode([
    { key: 'a', name: 'Сериал S01E01', group: '' },
    { key: 'b', name: 'Сериал S01E02', group: '' },
  ], 'b'), null);
  assert.strictEqual(Vod.durationText(5400), '1 ч 30 мин');
  assert.strictEqual(Vod.refusal(p.channels[1].url), '');
  assert.ok(Vod.refusal('https://example.org/film.mpd').indexOf('DASH') >= 0);
  assert.ok(Vod.refusal('rtmp://example.org/live').length > 0);
  assert.ok(Vod.refusal('https://example.org/clip.mkv').indexOf('MP4') >= 0);
  assert.strictEqual(Vod.refusal('https://example.org/s01e02.m3u8'), '');
  assert.strictEqual(Vod.refusal('http://example.org/live.m3u8'), '');
  assert.strictEqual(M3u.MAX_CHANNELS >= 11201, true);
  const sum = Sources.summarize(p, 0);
  assert.strictEqual(sum.channels, 2);
  assert.strictEqual(sum.films, 1);
  assert.strictEqual(sum.series, 1);
  assert.strictEqual(sum.files, 1);
});

test('m3u: plain URL lists and detection', () => {
  const p = M3u.parse('https://a.ru/one.m3u8\nhttps://b.ru/live/two.m3u8\n', '');
  assert.strictEqual(p.channels.length, 2);
  assert.strictEqual(p.channels[1].name, 'two');
  assert.strictEqual(M3u.detect('#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\na.m3u8'), 'hls');
  assert.strictEqual(M3u.detect('<?xml version="1.0"?><tv></tv>'), 'xmltv');
  assert.strictEqual(M3u.detect('{"sources":[]}'), 'json');
  assert.strictEqual(M3u.detect('hello'), 'unknown');
});

const MASTER = '#EXTM3U\n#EXT-X-VERSION:3\n' +
  '#EXT-X-STREAM-INF:BANDWIDTH=6147425,CODECS="avc1.640028,mp4a.40.2",RESOLUTION=1920x1080,FRAME-RATE=25.000\n1080p.m3u8\n' +
  '#EXT-X-STREAM-INF:BANDWIDTH=1811283,CODECS="avc1.4d401f,mp4a.40.2",RESOLUTION=1024x576\n576p.m3u8\n' +
  '#EXT-X-STREAM-INF:BANDWIDTH=3371291,CODECS="avc1.64001f,mp4a.40.2",RESOLUTION=1280x720\n720p.m3u8\n' +
  '#EXT-X-STREAM-INF:BANDWIDTH=2000000,CODECS="hvc1.1.6.L93.B0,mp4a.40.2",RESOLUTION=1280x720\nhevc.m3u8\n';

test('hls: variants and the choice for the IHU decoder', () => {
  const v = Hls.variants(MASTER, 'https://live.smotrim.ru/vgtrk/0/russia1-hd/index.m3u8');
  assert.strictEqual(v.length, 4);
  assert.strictEqual(v[0].profile, 'High@4');
  assert.strictEqual(v[1].profile, 'Main@3.1');
  assert.strictEqual(v[3].h264, false);
  const best = Hls.pick(v);
  assert.strictEqual(best.uri, 'https://live.smotrim.ru/vgtrk/0/russia1-hd/1080p.m3u8');
  assert.strictEqual(Hls.chooseForFrame(v, 748, 421).uri, 'https://live.smotrim.ru/vgtrk/0/russia1-hd/576p.m3u8');
  assert.strictEqual(Hls.chooseForFrame(v, 1280, 720).uri, 'https://live.smotrim.ru/vgtrk/0/russia1-hd/720p.m3u8');
  assert.strictEqual(Hls.chooseForFrame(v, 1920, 1080).uri, 'https://live.smotrim.ru/vgtrk/0/russia1-hd/1080p.m3u8');
  const fitted = Hls.variants(MASTER + '#EXT-X-STREAM-INF:BANDWIDTH=400000,CODECS="avc1.42c01e,mp4a.40.2",RESOLUTION=640x360\n360p.m3u8\n', 'https://live.smotrim.ru/vgtrk/0/russia1-hd/index.m3u8');
  assert.strictEqual(Hls.chooseForFrame(fitted, 748, 421).height, 360);
  const only1080 = Hls.variants('#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=3000000,CODECS="avc1.640028",RESOLUTION=1920x1080\nonly.m3u8\n', 'https://a.ru/i.m3u8');
  assert.strictEqual(Hls.chooseForFrame(only1080, 748, 421).height, 1080);
  assert.strictEqual(Hls.chooseForFrame(Hls.variants('#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1,CODECS="hvc1.1",RESOLUTION=1280x720\nh.m3u8\n', 'https://a.ru/i.m3u8'), 1280, 720), null);
  const low = Hls.pick(v, { maxWidth: 1280, maxHeight: 720, maxBandwidth: 3000000 });
  assert.strictEqual(low.uri, 'https://live.smotrim.ru/vgtrk/0/russia1-hd/576p.m3u8');
  assert.strictEqual(Hls.pick(v, { maxWidth: 640, maxHeight: 360, maxBandwidth: 1e9 }), null);
  assert.ok(Hls.isMaster(MASTER));
  const live = '#EXTM3U\n#EXT-X-MEDIA:TYPE=SUBTITLES,GROUP-ID="subs",NAME="русский",URI="rus_subs.m3u8"\n' +
    '#EXT-X-STREAM-INF:BANDWIDTH=1132525,CODECS="avc1.4d401f,mp4a.40.2",RESOLUTION=1024x576\n792000_576p.m3u8\n' +
    '#EXT-X-STREAM-INF:BANDWIDTH=3371291,CODECS="avc1.64001f,mp4a.40.2",RESOLUTION=1280x720\n720p.m3u8\n';
  assert.strictEqual(Hls.chooseForFrame(Hls.variants(live, 'https://live.smotrim.ru/vgtrk/0/russia1-hd/index.m3u8'), 748, 421).uri,
    'https://live.smotrim.ru/vgtrk/0/russia1-hd/792000_576p.m3u8');
  const only720 = '#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=3000000,CODECS="avc1.64001f,mp4a.40.2",RESOLUTION=1280x720\n720p.m3u8\n';
  assert.strictEqual(Hls.chooseForFrame(Hls.variants(only720, 'https://a.ru/i.m3u8'), 748, 421).height, 720);
});

test('motion: without the test override, the picture follows the car', () => {
  assert.strictEqual(Motion.pictureAllowed(0, false), true);
  assert.strictEqual(Motion.pictureAllowed(1, false), false);
  assert.strictEqual(Motion.pictureAllowed(-1, false), false);
  assert.strictEqual(Motion.pictureAllowed(undefined, false), false);
  assert.strictEqual(Motion.decide(1, false).sound, true);
  assert.strictEqual(Motion.typingAllowed(1), false);
  assert.strictEqual(Motion.badge(0, false), '');
  assert.match(Motion.badge(1, false), /Только звук/);
  assert.match(Motion.badge(-1, false), /сигнал/);
  assert.strictEqual(Motion.overrideBadge(false), '');
  assert.strictEqual(Motion.logLine(3, 1), '[car] speed level 3, restricted 1');
});

test('motion: the test override shows the picture in every car state, with a badge', () => {
  for (const r of [-1, 0, 1]) {
    const d = Motion.decide(r, true);
    assert.strictEqual(d.picture, true);
    assert.strictEqual(d.sound, true);
    assert.match(d.reason, /Тестовый режим/);
    assert.strictEqual(Motion.badge(r, true), '');
  }
  assert.match(Motion.overrideBadge(true), /ТЕСТ/);
  assert.strictEqual(Motion.typingAllowed(-1), false);
  assert.strictEqual(Motion.describeRestricted(1), '1 — ограничено');
  assert.strictEqual(Motion.describeRestricted(-1), 'нет сигнала с запуска');
});

test('motion: the override is on by default for the first in-car tests (temporary)', () => {
  assert.strictEqual(Motion.TEST_OVERRIDE_DEFAULT, true);
});

test('xmltv: programmes, time zones and now/next', () => {
  const xml = '<?xml version="1.0"?><tv>' +
    '<channel id="Russia1.ru"><display-name>Россия 1</display-name></channel>' +
    '<programme start="20261228120000 +0300" stop="20261228130000 +0300" channel="Russia1.ru"><title>Вести &amp; погода</title></programme>' +
    '<programme start="20261228090000 +0000" stop="20261228100000 +0000" channel="Russia1.ru"><title>Next</title></programme>' +
    '<programme start="20261228120000 +0300" stop="20261228130000 +0300" channel="Other"><title>X</title></programme>' +
    '</tv>';
  const g = Xmltv.parse(xml);
  assert.strictEqual(g.channels['Russia1.ru'], 'Россия 1');
  assert.strictEqual(g.programmes.length, 3);
  assert.strictEqual(Xmltv.parseTime('20261228120000 +0300'), Date.UTC(2026, 11, 28, 9, 0, 0));
  const now = Date.UTC(2026, 11, 28, 9, 30, 0);
  const up = Xmltv.upcoming(g, 'Russia1.ru', now, 5);
  assert.strictEqual(up.length, 2);
  assert.strictEqual(up[0].title, 'Вести & погода');
  assert.strictEqual(Xmltv.channelsWithGuide(g, [{ tvgId: 'Russia1.ru' }, { tvgId: 'None' }]), 1);
  const kept = Xmltv.parse(xml, { Other: true });
  assert.strictEqual(kept.programmes.length, 1);
});

const fs = require('fs');
const path = require('path');
const catalogText = fs.readFileSync(path.join(__dirname, '..', '..', 'sources', 'sources.json'), 'utf8');

test('sources: VGTRK is on by default, other packs are one tap away', () => {
  const catalog = Sources.parseCatalog(catalogText);
  const state = Sources.defaultState(catalog);
  assert.ok(Sources.hasPack(state, 'ru-vgtrk'));
  assert.ok(Sources.ensureArchiveLibrary(state));
  assert.ok(Sources.findSource(state, Sources.ARCHIVE_LIBRARY_ID).text.indexOf('His Girl Friday') >= 0);
  assert.ok(Sources.findSource(state, Sources.ARCHIVE_LIBRARY_ID).text.indexOf('S01E09') >= 0);
  assert.strictEqual(Sources.ensureArchiveLibrary(state), false);
  assert.ok(!Sources.hasPack(state, 'intl-public'));
  assert.ok(Sources.addPack(state, catalog, 'intl-public'));
  assert.strictEqual(Sources.addPack(state, catalog, 'intl-public'), '');
  const ch = Sources.channels(state, catalog, {});
  assert.ok(ch.length >= 5);
  assert.strictEqual(ch[0].name, 'Россия 1');
});

test('sources: own playlists, favorites, persistence', () => {
  const catalog = Sources.parseCatalog(catalogText);
  const state = Sources.defaultState(catalog);
  const text = '#EXTM3U\n#EXTINF:-1 group-title="Home",My cam\nhttps://media.example.org/cam.m3u8\n';
  const id = Sources.addPlaylist(state, { url: 'https://media.example.org/list.m3u', text: text, origin: 'url' });
  const fileId = Sources.addPlaylist(state, { text, fileName: 'my.m3u', origin: 'usb' });
  assert.strictEqual(Sources.findSource(state, id).name, 'media.example.org');
  assert.strictEqual(Sources.findSource(state, id).text, '');
  assert.strictEqual(Sources.findSource(state, fileId).text, text);
  const kept = Sources.load(JSON.stringify({ version: 1, sources: [{ id: 'own:9', kind: 'playlist', name: 'old', url: 'https://media.example.org/list.m3u', text: text, enabled: true }], favorites: {}, nextId: 10 }), catalog);
  assert.strictEqual(Sources.findSource(kept, 'own:9').text, '');
  const parsed = {};
  parsed[fileId] = M3u.parse(text, '');
  const ch = Sources.channels(state, catalog, parsed);
  const mine = ch.filter((c) => c.sourceId === fileId);
  assert.strictEqual(mine.length, 1);
  assert.ok(Sources.toggleFavorite(state, mine[0].key));
  const again = Sources.load(JSON.stringify(state), catalog);
  assert.strictEqual(again.sources.length, state.sources.length);
  assert.ok(again.favorites[mine[0].key]);
  assert.ok(Sources.removeSource(again, fileId));
  assert.strictEqual(Sources.load('garbage', catalog).sources.length, 1);
});

test('sources: sources.json from a stick', () => {
  const r = Sources.readSourcesFile(JSON.stringify({
    sources: [
      { type: 'm3u', name: 'Home', url: 'https://tv.example.org/list.m3u', epg: 'https://tv.example.org/epg.xml' },
      { type: 'xtream', server: 'https://x.example', username: 'u', password: 'p' },
      { type: 'm3u', url: 'not-a-url' },
    ],
  }));
  assert.strictEqual(r.entries.length, 1);
  assert.strictEqual(r.entries[0].epgUrl, 'https://tv.example.org/epg.xml');
  assert.strictEqual(r.unsupported, 2);
  assert.strictEqual(r.hasPasswords, true);
  assert.ok(Sources.readSourcesFile('{').error);
});
