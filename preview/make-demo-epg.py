#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes demo-epg.xml next to the demo playlist: made-up programme titles, marked "Демо",
around the current time, so that the guide can be seen in the preview. Not real schedules."""
import datetime
import pathlib
import sys

out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path(__file__).parent / "usb-stick" / "SensusTV" / "demo-epg.xml")
channels = {
    "DW.de@English": ["Демо: News", "Демо: Business", "Демо: Documentary", "Демо: Culture"],
    "AlJazeera.qa@English": ["Демо: Newshour", "Демо: Inside Story", "Демо: The Stream", "Демо: Witness"],
    "Russia24.ru": ["Демо: Вести", "Демо: Экономика", "Демо: Погода", "Демо: Интервью"],
}
now = datetime.datetime.now(datetime.timezone.utc).replace(minute=0, second=0, microsecond=0)
start = now - datetime.timedelta(hours=1)
fmt = "%Y%m%d%H%M%S +0000"
lines = ['<?xml version="1.0" encoding="UTF-8"?>', '<tv generator-info-name="sensus-tv demo">']
for cid in channels:
    lines.append(f'  <channel id="{cid}"><display-name>{cid}</display-name></channel>')
for cid, titles in channels.items():
    t = start
    for i in range(16):
        length = datetime.timedelta(minutes=30 if i % 3 else 60)
        lines.append(f'  <programme start="{t.strftime(fmt)}" stop="{(t + length).strftime(fmt)}" channel="{cid}">'
                     f'<title>{titles[i % len(titles)]}</title></programme>')
        t += length
lines.append("</tv>")
out.write_text("\n".join(lines) + "\n", encoding="utf-8")
print(out)
