# Contributing

## The source catalog (`sources/sources.json`)

A stream goes into the catalog only if **all** of this holds:

1. **Legal and official.** It comes from the rights holder's own service (the broadcaster's site or
   app streams it on its own domain or its own CDN account), or the content has an open licence.
   Third-party restreams, aggregators and "IPTV providers" are not accepted, even if they are in
   public lists such as iptv-org or Free-TV.
2. **Free.** No subscription, login or token, and no circumvention of any protection (DRM, signed
   URLs, geo-blocking, referer tricks).
3. **HTTPS.**
4. **Playable on an IHU 3.2:** an HLS variant with H.264 video up to 1920×1080 and 12 Mbit/s. The app
   plays the best variant up to the user's maximum resolution (720p by default) and falls back to the
   smallest variant when a channel offers nothing lower, so say so in the pack description. DASH is not
   supported.
5. **Evidence:** `evidence` is an HTTPS page of the broadcaster that shows or links the stream, and
   `officialHosts` (on the channel or its pack) lists the broadcaster's hosts. The checker refuses a
   URL whose host is not in that list or is on `denyHosts`.

Not accepted at all: unlicensed film or TV catalogs and sites (e.g. freezona, kino.watch), and
channels under EU sanctions in packs (users can add any playlist themselves).

Each entry:

```json
{
  "id": "russia24",
  "name": "Россия 24",
  "group": "Новости",
  "tvgId": "Russia24.ru",
  "url": "https://live.smotrim.ru/vgtrk/0/russia24-hd/index.m3u8",
  "evidence": "https://smotrim.ru/channel/3"
}
```

Before opening a PR:

```sh
node tools/check-sources.js --online --probe   # needs ffprobe for --probe
node --test tests/js/*.test.js
```

The **Source URLs** workflow runs the same check daily. A stream that fails there is fixed or removed
by a PR.

Rejected candidates so far: Первый канал (official stream is DASH); France 24 English/French (no official HLS URL found on france24.com).

Pending verification: Al Jazeera English (`live-hls-apps-aje-fa.getaj.net`). The domain is registered
through MarkMonitor like aljazeera.com and the stream passes the technical checks, but no aljazeera.com
page links it, so rule 5 is not met yet.

## Code

- **The app (`app/qml/`) must run on Qt 5.1**: `import QtQuick 2.0`, ES5 JavaScript, no
  QtQuick.Controls/Layouts, no QML singletons. `node tools/check-qt51.js` refuses what it can detect;
  the desktop preview's newer Qt would accept more.
- The page talks to the host only through root properties and signals (no C++ objects in QML on the
  unit).
- Logic that can be tested goes into `app/qml/js/` as a `.pragma library` file and gets a test in
  `tests/js/`.
- New files carry `SPDX-License-Identifier: GPL-3.0-or-later`.
- **Do not copy code** from SPAppstore, sensusvpn, Weather, Fuel, Lichess or other projects under
  PolyForm Noncommercial or other non-GPL-compatible licences. Senstream and Android Auto+ (GPL-3.0)
  may be reused with attribution in `THIRD-PARTY.md`.
- The test override (`TEST_OVERRIDE_DEFAULT` in `app/qml/js/motion.js`) is on by default only until
  the first in-car tests. A release for the public SPAppstore repository must set it to `false`.
- Say "desktop preview only" or "simulator only" about anything until somebody reports a run in a car,
  with the IHU version and logs.
