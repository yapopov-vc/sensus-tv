#!/usr/bin/env node
// SPDX-License-Identifier: GPL-3.0-or-later
// Checks sources/sources.json: the catalog rules (CONTRIBUTING.md) always, and with --online that
// every stream loads, offers an H.264 variant up to 1080p (the decoder limit), and serves
// segments. The report names the variant that fits the 748x421 watch frame.
//
//   node tools/check-sources.js [--online] [--probe] [--json report.json] [catalog.json]
'use strict';

const fs = require('fs');
const path = require('path');
const { execFile } = require('child_process');
const { load } = require('./qmljs');

const Url = load('url.js');
const Hls = load('hls.js');
const M3u = load('m3u.js');

const args = process.argv.slice(2);
const flag = (name) => args.includes(name);
const option = (name) => {
  const i = args.indexOf(name);
  return i >= 0 ? args[i + 1] : undefined;
};
const catalogPath = args.find((a, i) => !a.startsWith('--') && args[i - 1] !== '--json') ||
  path.join(__dirname, '..', 'sources', 'sources.json');

const USER_AGENT = 'SensusTV-source-check/0.1 (+https://github.com/yapopov-vc/sensus-tv)';
const TIMEOUT_MS = 20000;

function checkCatalog(catalog) {
  const errors = [];
  if (catalog.schema !== 1) errors.push('schema must be 1');
  if (!Array.isArray(catalog.packs) || catalog.packs.length === 0) errors.push('packs must be a non-empty array');
  const deny = catalog.denyHosts || [];
  const packIds = new Set();
  const channelIds = new Set();
  let defaults = 0;
  for (const pack of catalog.packs || []) {
    const where = `pack ${pack.id}`;
    if (!/^[a-z0-9-]+$/.test(pack.id || '')) errors.push(`${where}: id must be lower-case kebab`);
    if (packIds.has(pack.id)) errors.push(`${where}: duplicate id`);
    packIds.add(pack.id);
    if (pack.default) defaults++;
    for (const lang of ['ru', 'en']) {
      if (!pack.name || !pack.name[lang]) errors.push(`${where}: name.${lang} missing`);
      if (!pack.description || !pack.description[lang]) errors.push(`${where}: description.${lang} missing`);
    }
    if (!pack.publisher) errors.push(`${where}: publisher missing`);
    if (!Array.isArray(pack.channels) || pack.channels.length === 0) errors.push(`${where}: no channels`);
    for (const ch of pack.channels || []) {
      const at = `${where} / ${ch.id}`;
      if (!/^[a-z0-9-]+$/.test(ch.id || '')) errors.push(`${at}: id must be lower-case kebab`);
      if (channelIds.has(ch.id)) errors.push(`${at}: duplicate channel id`);
      channelIds.add(ch.id);
      if (!ch.name) errors.push(`${at}: name missing`);
      const u = Url.parse(ch.url || '');
      if (!u) {
        errors.push(`${at}: url is not a URL`);
        continue;
      }
      if (u.scheme !== 'https') errors.push(`${at}: url must be HTTPS`);
      if (/\.mpd(\?|$)/i.test(u.path)) errors.push(`${at}: DASH is not supported`);
      const official = ch.officialHosts || pack.officialHosts || [];
      if (official.length === 0) errors.push(`${at}: officialHosts missing (on the channel or the pack)`);
      else if (!Url.hostMatchesAny(u.host, official)) errors.push(`${at}: host ${u.host} is not one of the broadcaster's hosts ${official.join(', ')}`);
      if (Url.hostMatchesAny(u.host, deny)) errors.push(`${at}: host ${u.host} is on the deny list`);
      if (!ch.evidence || Url.parse(ch.evidence)?.scheme !== 'https') errors.push(`${at}: evidence must be an HTTPS page of the broadcaster`);
    }
  }
  if (defaults === 0) errors.push('one pack must be the default');
  const vgtrk = (catalog.packs || []).find((p) => p.id === 'ru-vgtrk');
  if (!vgtrk || !vgtrk.default) errors.push('pack ru-vgtrk must exist and be the default');
  return errors;
}

async function get(url) {
  let last;
  for (let attempt = 0; attempt < 2; attempt++) {
    try {
      const res = await fetch(url, { headers: { 'User-Agent': USER_AGENT }, redirect: 'follow', signal: AbortSignal.timeout(TIMEOUT_MS) });
      const text = await res.text();
      return { status: res.status, url: res.url || url, text };
    } catch (e) {
      last = e;
    }
  }
  return { status: 0, url, text: '', error: String(last && (last.cause?.code || last.message) || last) };
}

async function head(url) {
  try {
    const res = await fetch(url, { headers: { 'User-Agent': USER_AGENT, Range: 'bytes=0-1023' }, signal: AbortSignal.timeout(TIMEOUT_MS) });
    await res.arrayBuffer();
    return res.status;
  } catch (e) {
    return 0;
  }
}

// One retry: a live stream's probe occasionally fails to connect on the first try.
async function ffprobe(url) {
  const first = await ffprobeOnce(url);
  if (!first.error) return first;
  await new Promise((r) => setTimeout(r, 2000));
  return ffprobeOnce(url);
}

function ffprobeOnce(url) {
  return new Promise((resolve) => {
    execFile('ffprobe', ['-v', 'error', '-user_agent', USER_AGENT, '-rw_timeout', '15000000', '-select_streams', 'v:0',
      '-show_entries', 'stream=codec_name,profile,width,height', '-of', 'json', url], { timeout: 60000 }, (err, stdout) => {
      if (err) return resolve({ error: String(err.message).split('\n')[0] });
      try {
        resolve((JSON.parse(stdout).streams || [])[0] || { error: 'no video stream' });
      } catch (e) {
        resolve({ error: 'ffprobe output unreadable' });
      }
    });
  });
}

async function checkStream(ch, options) {
  const r = { id: ch.id, name: ch.name, ok: false, problems: [], hosts: [], variant: null };
  const host = (u) => {
    const p = Url.parse(u);
    if (p && !r.hosts.includes(p.host)) r.hosts.push(p.host);
  };
  host(ch.url);
  const master = await get(ch.url);
  host(master.url);
  if (master.status !== 200) {
    r.problems.push(`playlist: ${master.status || master.error}`);
    return r;
  }
  let mediaUrl = master.url;
  let mediaText = master.text;
  if (Hls.isMaster(master.text)) {
    const variants = Hls.variants(master.text, master.url);
    const best = Hls.pick(variants, Hls.LIMITS);
    if (!best) {
      r.problems.push(`no H.264 variant within ${Hls.LIMITS.maxWidth}x${Hls.LIMITS.maxHeight} and ${Hls.LIMITS.maxBandwidth / 1e6} Mbit/s (` +
        variants.map((v) => `${v.width}x${v.height} ${v.codecs}`).join('; ') + ')');
      return r;
    }
    const atFrame = Hls.chooseForFrame(variants, 748, 421);
    r.variant = { width: best.width, height: best.height, bandwidth: best.bandwidth, profile: best.profile, codecs: best.codecs,
                  defaultHeight: atFrame ? atFrame.height : 0, frameUri: atFrame ? atFrame.uri : "" };
    const media = await get(best.uri);
    host(media.url);
    if (media.status !== 200) {
      r.problems.push(`variant playlist: ${media.status || media.error}`);
      return r;
    }
    mediaUrl = media.url;
    mediaText = media.text;
  } else if (M3u.detect(master.text) !== 'hls') {
    r.problems.push('not an HLS playlist');
    return r;
  }
  if (!Hls.isMedia(mediaText)) {
    r.problems.push('variant is not a media playlist');
    return r;
  }
  const segs = Hls.segments(mediaText, mediaUrl);
  if (segs.length === 0) {
    r.problems.push('media playlist has no segments');
    return r;
  }
  const last = segs[segs.length - 1];
  host(last);
  const segStatus = await head(last);
  if (segStatus !== 200 && segStatus !== 206) {
    r.problems.push(`segment: ${segStatus || 'unreachable'}`);
    return r;
  }
  if (options.probe) {
    const p = await ffprobe(mediaUrl);
    if (p.error) r.problems.push(`ffprobe: ${p.error}`);
    else {
      r.probe = p;
      if (p.codec_name !== 'h264') r.problems.push(`ffprobe: codec ${p.codec_name}`);
      if (p.height > Hls.LIMITS.maxHeight) r.problems.push(`ffprobe: ${p.width}x${p.height}`);
    }
  }
  r.ok = r.problems.length === 0;
  return r;
}

function markdown(errors, results) {
  const out = ['## Sensus TV source check', ''];
  if (errors.length) {
    out.push('### Catalog rules', '', ...errors.map((e) => `- ${e}`), '');
  } else {
    out.push('Catalog rules: OK', '');
  }
  if (results.length) {
    out.push('| Pack | Channel | Result | Variant | Hosts |', '|---|---|---|---|---|');
    for (const r of results) {
      const v = r.variant ? `${r.variant.width}x${r.variant.height} ${r.variant.profile} ${(r.variant.bandwidth / 1e6).toFixed(1)} Mbit/s` +
        (r.variant.defaultHeight && r.variant.defaultHeight !== r.variant.height ? ` (fits watch frame: ${r.variant.defaultHeight}p)` : '') :
        r.probe ? `${r.probe.width}x${r.probe.height} ${r.probe.codec_name}` : '';
      out.push(`| ${r.pack} | ${r.name} | ${r.ok ? 'OK' : r.problems.join('; ')} | ${v} | ${r.hosts.join(', ')} |`);
    }
    out.push('');
  }
  return out.join('\n');
}

async function main() {
  const catalog = JSON.parse(fs.readFileSync(catalogPath, 'utf8'));
  const errors = checkCatalog(catalog);
  const results = [];
  if (flag('--online')) {
    for (const pack of catalog.packs || []) {
      const checks = await Promise.all((pack.channels || []).map((ch) => checkStream(ch, { probe: flag('--probe') })));
      for (const r of checks) results.push({ pack: pack.id, ...r });
    }
  }
  const md = markdown(errors, results);
  process.stdout.write(md + '\n');
  if (process.env.GITHUB_STEP_SUMMARY) fs.appendFileSync(process.env.GITHUB_STEP_SUMMARY, md + '\n');
  const jsonPath = option('--json');
  if (jsonPath) fs.writeFileSync(jsonPath, JSON.stringify({ checkedAt: new Date().toISOString(), errors, results }, null, 2) + '\n');
  const failed = results.filter((r) => !r.ok);
  if (errors.length || failed.length) {
    console.error(`FAILED: ${errors.length} rule error(s), ${failed.length} stream(s) not playable`);
    process.exit(1);
  }
  console.error('OK');
}

if (require.main === module) {
  main().catch((e) => {
    console.error(e);
    process.exit(2);
  });
}

module.exports = { checkCatalog };
