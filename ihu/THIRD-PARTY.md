# Third-party parts of the head-unit build

The head-unit build of Sensus TV is GPL-3.0-or-later as a whole. Besides the parts listed in the repository's
`THIRD-PARTY.md` (the QML page and its QR code generator), it contains:

| Part | Where | By | Licence |
|---|---|---|---|
| sensus-kit: the view program `host/tile.cpp`, `log.c`, `crash.c`, `guard.h`, `rt64.c`, `start.c`, the build `app.mk` | `ihu/kit/` (git submodule, pinned) | Andrei Iastrebov and contributors | MIT (`ihu/kit/host/LICENSE`) |
| OpenIHU SDK: start-up code, headers, import libraries | `ihu/kit/OpenIHU/sdk` | X119 | MIT |
| `host/car.c`: the car's speed level and "driver restricted" flag | after Senstream `src/car.c` (mackattack3k), from Android Auto+ (aaayd) | changed here | GPL-3.0 |
| `tools/vbf/deploy-vbf.py`, `tools/vbf/lzss.c`: the deployment VBF | Senstream (mackattack3k), from Android Auto+ (aaayd); the layout worked out by madboydwg (vbf-usb-pack, MIT) | unchanged | GPL-3.0 |

No Volvo file or key is in it.
