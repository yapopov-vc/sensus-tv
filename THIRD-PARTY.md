# Third-party code and references

Sensus TV is GPL-3.0-or-later. It includes:

| Component | Where | Licence | Notes |
|---|---|---|---|
| [QR Code Generator for JavaScript](https://github.com/kazuhikoarase/qrcode-generator) 1.4.4, © 2009 Kazuhiko Arase | `app/qml/js/vendor/qrcode.js` | MIT | Unmodified. "QR Code" is a registered trademark of DENSO WAVE INCORPORATED |

MIT licence of the QR code generator:

> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
> associated documentation files (the "Software"), to deal in the Software without restriction,
> including without limitation the rights to use, copy, modify, merge, publish, distribute,
> sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions: The above copyright notice and this
> permission notice shall be included in all copies or substantial portions of the Software.
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED.

Followed, not copied:

| Project | Licence | What we follow |
|---|---|---|
| [sensus-kit](https://github.com/AYastrebov/sensus-kit) | MIT (host, qml, template) | The page/host contract: root properties `placeX/Y/Width/Height`, `banner`, `full`, `wantsFullScreen()`; Qt 5.1 rules. Its host itself is in the unit build, as the `ihu/kit` submodule |
| [Senstream](https://github.com/mackattack3k/senstream), [Android Auto+](https://github.com/aaayd/SensusAndroidAutoPlus) | GPL-3.0 | Copied into the unit build with attribution: the car signal, OMX H.264 decoder and guard, sound, firewall and permit, HTTP, TS, AAC, the VBF packer (`ihu/THIRD-PARTY.md`) |
| [Piping Server](https://github.com/nwtgck/piping-server) | MIT | Relay protocol for adding a playlist from a phone; public instance `ppng.io` |
| SensusLichess-login | PolyForm Noncommercial | Only the idea of a phone page plus a Piping Server; no code |

Stream URLs in `sources/sources.json` point to the broadcasters' own services; channel names are their
owners' trademarks. No logos are included.

The head-unit build in `ihu/` adds sensus-kit (MIT), the OpenIHU SDK (MIT), BearSSL (MIT), Mozilla's certificate list
(MPL-2.0) and code from Senstream and Android Auto+ (GPL-3.0): see [`ihu/THIRD-PARTY.md`](ihu/THIRD-PARTY.md).
