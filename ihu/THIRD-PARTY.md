# Third-party parts of the head-unit build

The head-unit build of Sensus TV is GPL-3.0-or-later as a whole. Besides the parts listed in the repository's
`THIRD-PARTY.md` (the QML page and its QR code generator), it contains:

| Part | Where | By | Licence |
|---|---|---|---|
| sensus-kit: the view program `host/tile.cpp`, `log.c`, `crash.c`, `guard.h`, `rt64.c`, `start.c`, the build `app.mk` | `ihu/kit/` (git submodule, pinned) | Andrei Iastrebov and contributors | MIT (`ihu/kit/host/LICENSE`) |
| OpenIHU SDK: start-up code, headers, import libraries | `ihu/kit/OpenIHU/sdk` | X119 | MIT |
| `host/car.c`: the car's speed level and "driver restricted" flag | after Senstream `src/car.c`, from Android Auto+ | mackattack3k, aaayd; changed here | GPL-3.0 |
| `host/video.c`: the unit's H.264 decoder (Renesas OpenMAX IL, `libomxr_core.dll`), the decoder guard, the row of pictures | Senstream `src/video.c`, whose decoder dealings are from Android Auto+ | mackattack3k, aaayd; unchanged | GPL-3.0 |
| `host/sound.c`: the car's sound (`QVICIFResourceStat`) and `waveOut`, the clock | Senstream `src/sound.c`, from Android Auto+ | mackattack3k, aaayd; the mute call made optional | GPL-3.0 |
| `host/firewall.c`: the WFP hard permit | Senstream `src/firewall.c`, from Homebrew / Android Auto+ | mackattack3k, aaayd; own name and sublayer, rule for this program | GPL-3.0 |
| `host/permit.cpp`, `permit_view.h`, `permit.h`: registration with `QVICIFStreamCore` | Senstream, after Android Auto+ and RemoteLogger | mackattack3k, aaayd; includes changed | GPL-3.0 |
| `host/http.c`, `http.h`, `os.h`, `util.c`, `util.h`, the network part of `host/os.c`, `host/libc/` | Senstream `core/`, `src/os.c`, `ihu/libc` | mackattack3k; User-Agent and messages changed | GPL-3.0 |
| `host/ts.c`, `media.h`: MPEG transport stream, H.264 picture size and sample aspect | Senstream `core/ts.c` | mackattack3k; AAC (stream type 0x0F) and sample aspect added | GPL-3.0 |
| `host/mp3.c`: MPEG audio Layer II and Layer III | written here; decoding by kjmp2 and minimp3 | | GPL-3.0 |
| `host/aac.c`, `aac.h`, `aac_tables.h`: AAC-LC, with band tables for the ADTS sample rates | Android Auto+ `core/` (tables from FFmpeg, LGPL-2.1-or-later) | aaayd; other sample rates added | GPL-3.0 |
| minimp3: MPEG Audio Layer III | `ihu/third_party/minimp3` | Lion | CC0 |
| kjmp2: MPEG Audio Layer II | `ihu/third_party/kjmp2` | Martin J. Fiedler | zlib |
| `host/picture.c`: NV12 pictures with OpenGL ES 2 | after Senstream `core/draw.c`, from Android Auto+ `src/screen.c` | mackattack3k, aaayd | GPL-3.0 |
| BearSSL: TLS 1.2, certificates, AES-GCM | `ihu/third_party/bearssl` (as Senstream and Android Auto+ have it) | Thomas Pornin | MIT (`ihu/third_party/bearssl/LICENSE.txt`) |
| `ihu/third_party/cacert.pem`: certificate authorities | Mozilla's list, as certifi and Senstream have it | Mozilla | MPL-2.0 |
| `tools/vbf/deploy-vbf.py`, `tools/vbf/lzss.c`: the deployment VBF | Senstream, from Android Auto+; layout by madboydwg (vbf-usb-pack, MIT) | mackattack3k, aaayd; unchanged | GPL-3.0 |

Written for Sensus TV: `host/tv.c` (the page's side), `host/player.c` (HLS), `host/net.c` (the page's requests, the phone relay),
`host/unit.h` and the rest of `host/os.c` (locks, events and threads for the kit's host).

`ihu/tests/stream/` is a test pattern and a sine tone made with FFmpeg for the tests. No Volvo file or key is in the build.
