# Sensus TV

Live TV for the Volvo Sensus head unit (IHU 3.2: Windows Embedded Compact 7 on ARM, Qt 5.1 / QML,
portrait 768×1024). Official broadcaster streams out of the box, your own playlists by URL, USB stick
or phone, and video that follows the car's own "video while driving" rule.

> **Status: first slice, desktop preview only.** Nothing here has run in a car yet. The QML UI, the
> playlist and source logic and the source catalog run in a desktop preview that stands in for the
> head unit. The native player, the network permits and the car signal are the next slice and need a
> car to verify. See [What still needs the car](#what-still-needs-the-car).

Not affiliated with Volvo Cars. Use at your own risk; unofficial software on the head unit may affect
your warranty.

По-русски: [кратко ниже](#по-русски).

![Desktop preview: sound-only while driving, diagnostics, add playlist, URL check, QR to phone](docs/preview.png)

## What it does

- **Video on top, channels, programme guide, sources and settings below**, laid out for the 748×856 full-screen safe area,
  plus a compact widget for the home screen (748×397 under the unit's banner).
- **Default source: official VGTRK channels** from Smotrim (Россия 1, Россия К, Россия 24).
  **One tap** adds the international public broadcasters pack (DW Русский, DW English, CGTN Русский;
  CGTN is 1080p only). More once a broadcaster's own page confirms the stream.
- **Your own playlist** (M3U/M3U8, optional XMLTV guide):
  - **URL** typed on the car's screen (keyboard with a URL row and a Cyrillic layout), with a
    "Check" step that shows how many channels and how many with a guide were found before saving;
  - **USB stick**: `*.m3u`, `*.m3u8`, `*.xml` or `sources.json` in the root or in `SensusTV\`;
    the file is copied into the car (limit 20 MB) so the stick can be removed;
  - **phone via QR**: the car shows a QR code; the phone page encrypts the playlist (AES-256-GCM, key
    only in the URL fragment) and sends it through a [Piping Server](https://github.com/nwtgck/piping-server)
    (`ppng.io` by default), where the car is waiting. The relay only sees ciphertext.
- **Steering-wheel keys**: next/previous channel and play/pause.
- **Picture size**: Settings has no resolution choice. The app plays the largest H.264 variant that
  fits inside the video frame it draws (748×421 on the watch screen). If none fits, it plays the
  smallest variant and scales that picture into the frame. On that watch frame it does not open
  1280×720 when a smaller variant exists. 1080p is not yet confirmed on the unit's decoder in a car.

## Video while driving

Normally Sensus TV does not decide this itself. It follows the head unit's "driver restricted" signal
(`QVICIFHUInfo`), which depends on the car's "Video allowed" configuration:

| Car reports | Picture | Sound |
|---|---|---|
| restricted = 0 | shown | yes |
| restricted = 1 | hidden, "sound only" card | yes |
| nothing yet since start | hidden until the car reports | yes |

Typing a URL is offered only when the car reports restricted = 0. In many countries showing video in
the driver's view while moving is illegal regardless of the car's settings; obey your local law.

### Test override (temporary)

For the first in-car tests there is a hidden switch: **Settings → long press on the version line →
"Тест: видео без учёта движения"**. While it is on, video plays whatever the car reports, including
before the first report after start, and a pink **"ТЕСТ: видео без учёта движения"** badge stays on
the video. Turning it off restores the table above.

> **The override is on by default in this build, temporarily**, so the first test in a car can compare
> video while parked, while moving, and the car's own allow/deny. The default
> (`TEST_OVERRIDE_DEFAULT` in `app/qml/js/motion.js`) will be switched off before a public SPAppstore
> release.

**Settings → Диагностика** shows the raw car signal (restricted, speed level, number of reports, the
latest reports with times), the current decision (picture shown or hidden, sound, the reason) and the
player state. Use it, with the log, when reporting an in-car test.

## Sources

Only legal sources: broadcasters' own streams and openly licensed content. The catalog is
[`sources/sources.json`](sources/sources.json); the rules for adding to it are in
[CONTRIBUTING.md](CONTRIBUTING.md). CI checks every stream daily (see below). Unlicensed catalogs and
sites (e.g. freezona, kino.watch) are not included and are refused by the checker's deny list.

The app accepts **any playlist you add yourself**; you are responsible for it. Add only content you
are entitled to watch: broadcasters' free streams, your own media server (Jellyfin, Tvheadend,
Threadfin), or the playlist your internet provider gives you.

### `sources.json` on a stick or from a phone

```json
{
  "sources": [
    { "type": "m3u", "name": "Home server", "url": "https://tv.example.org/playlist.m3u", "epg": "https://tv.example.org/epg.xml" }
  ]
}
```

Xtream Codes entries are recognised but not supported yet (next slice). If a file contains passwords,
the app reminds you to delete it from the stick after importing.

## Desktop preview

Builds with Qt 5.12+ (tested with Qt 5.15 on Ubuntu 24.04), QtMultimedia/GStreamer for video, OpenSSL
for the phone relay.

```sh
sudo apt-get install cmake g++ libssl-dev qtdeclarative5-dev qml-module-qtquick2 qml-module-qtquick-window2 \
  qtmultimedia5-dev qml-module-qtmultimedia gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-libav
cmake -S preview -B build && cmake --build build
python3 preview/make-demo-epg.py           # demo guide for the sample stick (made-up "Демо" titles)
./build/sensus-tv-preview --shots /tmp/shots
```

The window is exactly 768×1024 with a mock Sensus status bar and climate bar around the app's safe area.
`preview/usb-stick/` plays the USB stick. Keys that stand in for the car:

| Key | Does |
|---|---|
| F6 | car reports restricted = 1 (driving) |
| F7 | car reports restricted = 0 (video allowed) |
| F8 | widget ↔ full screen (also the home button) |
| F9 | USB stick in / out |
| PgDn / PgUp / Space | steering wheel next / previous / play-pause |
| F12 | screenshot into `--shots` |

The test override and diagnostics are in the app itself: Settings tab, long press on the version line.

`--smoke` goes through the main screens and fails on any QML warning (CI runs it with
`QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software`).

## Head-unit test build

`ihu/` is Sensus TV as a [sensus-kit](https://github.com/AYastrebov/sensus-kit) app (kit pinned as the submodule
`ihu/kit`): the same QML page and the kit's view program, with `ihu/host/` for the rest:

- the car's motion signal (`QVICIFHUInfo`), the saved state, USB sticks and the log;
- the player: live HLS over HTTPS (BearSSL), MPEG-TS, H.264 to the unit's hardware decoder (OMX,
  `libomxr_core.dll`, IHU 3.2) drawn into the video area with OpenGL ES, AAC-LC 48 kHz through the car's sound
  (`waveOut`), the decoder guard against restarts. H.264 goes to the decoder only while the page shows the picture;
  the sound plays on;
- the network: the unit's firewall rule and the `QVICIFStreamCore` registration, one host at a time; the page's
  requests (playlist by URL) and the phone relay (QR, AES-256-GCM).

The decoder, sound, firewall, permit, HTTP and TS code is ported from Senstream and Android Auto+ (GPL-3.0):
[ihu/THIRD-PARTY.md](ihu/THIRD-PARTY.md).

```sh
git submodule update --init
sudo apt-get install clang lld llvm make     # and uv: https://docs.astral.sh/uv/
make -C ihu/kit/OpenIHU/sdk libs
sudo make -C ihu test                        # the program in the kit's simulator (port 443 for the network tests), the page in Qt 6
make -C ihu vbf                              # ihu/build/car/SensusTV_v<version>.vbf
```

The simulator runs the real ARM program against stand-ins; it has no video decoder, so the picture itself is only
shown in a car. The VBF is meant for Homebrew's **Repositories → Install from USB**. How to install and what to
check: [docs/ihu-test-checklist.md](docs/ihu-test-checklist.md) (Russian). PackageID `0x9E`. A tag `v*-test*` makes a
GitHub pre-release with the VBF.

## Layout

| Path | What |
|---|---|
| `app/qml/` | The app's page: `main.qml`, `screens/`, `components/`. QtQuick 2.0 and ES5 only, no QtQuick.Controls |
| `app/qml/js/` | Logic shared by the app, the tests and CI: M3U, HLS variant choice, XMLTV, sources, motion rule |
| `sources/sources.json` | The source catalog (packs) |
| `tools/check-sources.js` | Catalog rules and online stream checks |
| `tools/check-qt51.js` | Refuses syntax Qt 5.1 lacks (the preview's newer Qt would accept it) |
| `preview/` | Desktop host: stand-ins for network, USB, phone relay, storage, car signal and steering keys |
| `web/add/` | Phone page for adding a playlist by QR (GitHub Pages) |
| `ihu/` | The head-unit build on sensus-kit: `app.conf`, `host/`, `tests/`, the kit in `ihu/kit` |
| `tools/vbf/` | The deployment VBF for a USB stick (GPL-3.0, from Senstream / Android Auto+) |
| `tests/js/` | Unit tests (`node --test tests/js/*.test.js`) |

The page talks to its host only through properties of its root item (host → page) and signals
(page → host), the model of [sensus-kit](https://github.com/AYastrebov/sensus-kit)'s `host/tile.cpp`,
because the unit's Qt has no moc. `placeX/Y/Width/Height`, `banner` and `full` match sensus-kit.

## CI

- **CI** (every push and PR): unit tests, Qt 5.1/ES5 check, catalog rules, `qmllint`, preview build
  and offscreen smoke run with screenshots as an artifact.
- **Source URLs** (daily, and on PRs that touch the catalog): each stream must load over HTTPS from the
  broadcaster's host, offer an H.264 variant up to 1080p, serve segments, and pass `ffprobe`. The job
  summary lists the chosen variant and every host a stream touches (the unit's firewall registers one
  host at a time).
- **Pages** (manual): publishes `web/` to GitHub Pages. Needs Settings → Pages → Source "GitHub Actions"
  once.

## What still needs the car

- **The player in a car** (built in `ihu/`, tested in the simulator without a decoder): whether the unit's OMX decoder
  takes these broadcast streams (720p and 1080p High profile, 50 fps from DW), the picture drawn over the page,
  sound through `waveOut`, the decoder guard. Ported from Senstream / Android Auto+ code
  (GPL-3.0) with attribution.
- **Car signal**: how `QVICIFHUInfo` behaves with "Video allowed" = Always / Speed dependent / Never;
  whether a report arrives at all when nothing changes.
- **Network**: WFP hard permits and `QVICIFStreamCore` registration; whether streams whose playlist
  and segments are on different hosts work (all catalog streams today use one host each); whether the
  car's connection lets `live.smotrim.ru`, `ppng.io` and the broadcasters' CDNs through.
- **Decoder limits**: 1080p High profile from Smotrim and DW, 720p from Россия К, 1080p from CGTN.
- Whether VGTRK streams play outside Russia.
- A PackageID, the Homebrew repository files (`spappstore.json`), VBF packaging and the PR to
  SPAppstore-Repo — after a run in a car.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [THIRD-PARTY.md](THIRD-PARTY.md). Channel names and logos
belong to their owners; no logos are included.

## По-русски

**Sensus TV** — ТВ-плеер для головного устройства Volvo Sensus (IHU 3.2). По умолчанию — официальные
каналы ВГТРК («Смотрим»); в одно касание — пакет международных публичных вещателей; свой плейлист
добавляется по адресу, с флешки или с телефона через QR-код. Видео в движении показывается, только
если машина его разрешает (сигнал «водитель ограничен»). Исключение — скрытый тестовый режим
(Настройки → долгое нажатие на строку версии) для первых проверок в машине. **Сейчас он включён по
умолчанию временно** и будет выключен перед публичным выпуском в SPAppstore. Экран «Диагностика»
показывает сырой сигнал движения и текущее решение «видео / звук».

Сейчас это первый срез: интерфейс на QML, логика плейлистов и источников, каталог с ежедневной
проверкой в CI и предпросмотр на компьютере 768×1024. В машине приложение ещё не запускалось — список
того, что нужно проверить в машине, выше. Добавляйте только легальные источники: за свои плейлисты
отвечаете вы.
