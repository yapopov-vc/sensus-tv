// SPDX-License-Identifier: GPL-3.0-or-later
'use strict';

const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const path = require('path');
const { checkCatalog } = require('../../tools/check-sources');

const real = JSON.parse(fs.readFileSync(path.join(__dirname, '..', '..', 'sources', 'sources.json'), 'utf8'));
const copy = () => JSON.parse(JSON.stringify(real));

test('the shipped catalog follows the rules', () => {
  assert.deepStrictEqual(checkCatalog(real), []);
});

test('rules: HTTPS only, broadcaster hosts only, no DASH, deny list', () => {
  const c = copy();
  const ch = c.packs[0].channels;
  ch[0].url = 'http://live.smotrim.ru/vgtrk/0/russia1-hd/index.m3u8';
  ch[1].url = 'https://streaming.televizor-24-tochka.ru/live/6.m3u8';
  ch[2].url = 'https://live.smotrim.ru/x/manifest.mpd';
  const errors = checkCatalog(c).join('\n');
  assert.match(errors, /russia1: url must be HTTPS/);
  assert.match(errors, /russia-k: host streaming.televizor-24-tochka.ru is not one of the broadcaster's hosts/);
  assert.match(errors, /russia-k: host .* is on the deny list/);
  assert.match(errors, /russia24: DASH is not supported/);
});

test('rules: catalogs of unlicensed sites are refused even if listed as official', () => {
  const c = copy();
  c.packs[1].channels[0].url = 'https://www.freezona.net/live.m3u8';
  c.packs[1].channels[0].officialHosts = ['*.freezona.net'];
  assert.match(checkCatalog(c).join('\n'), /deny list/);
  c.packs[1].channels[0].url = 'https://kino.watch/live.m3u8';
  c.packs[1].channels[0].officialHosts = ['kino.watch'];
  assert.match(checkCatalog(c).join('\n'), /deny list/);
});

test('rules: VGTRK stays the default pack, ids are unique, evidence is required', () => {
  const c = copy();
  c.packs[0].default = false;
  c.packs[1].channels[0].id = c.packs[0].channels[0].id;
  delete c.packs[1].channels[1].evidence;
  const errors = checkCatalog(c).join('\n');
  assert.match(errors, /ru-vgtrk must exist and be the default/);
  assert.match(errors, /duplicate channel id/);
  assert.match(errors, /evidence must be an HTTPS page/);
});
