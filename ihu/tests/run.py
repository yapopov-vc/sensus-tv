#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs the built program in the kit's simulator, and qml/ in the PC's Qt 6 with a stand-in for the program.

  run.py package-folder/ output-folder/ [part...]

kit/sim/ihu_app.py has the helpers and says what this cannot show: whether a car accepts the package, whether Qt 5.1 loads
the QML, or how the car's signal behaves for each "Video allowed" setting."""
import faulthandler
import json
import os
import shutil
import sys
from pathlib import Path

# Qt 6 says "used before its declaration" for every function of the vendored QR code generator, which Qt 5.1 never
# says; the Python message handler of the page test deadlocks on that flood while the QML compiles.
os.environ['QT_LOGGING_RULES'] = 'qt.qml.usedbeforedeclared=false'
KIT = Path(os.environ.get('KIT') or Path(__file__).resolve().parents[1] / 'kit')
sys.path.insert(0, str(KIT / 'sim'))
from ihu_app import App  # noqa: E402

faulthandler.dump_traceback_later(int(os.environ.get("TV_TEST_DUMP", "0")) or 10 ** 6, exit=True)
app = App(sys.argv[1], sys.argv[2], sys.argv[3:])
PLAYLIST = Path(__file__).resolve().parents[2] / 'preview/usb-stick/SensusTV/my-playlist.m3u'


def installed(root, stick=True):
    """the package where the unit puts it, and a stick with a playlist"""
    app_dir = root / f'HDD3/Qt/0x{app.id:08X}/app'
    if not app_dir.exists(): shutil.copytree(app.pkg, app_dir)
    if stick:
        (root / 'UH1/SensusTV').mkdir(parents=True, exist_ok=True)
        shutil.copy(PLAYLIST, root / 'UH1/SensusTV/my-playlist.m3u')
        (root / 'UH1/sources.json').write_text('{"sources": []}')
        (root / 'UH1/notes.txt').write_text('not for the app')


def scene(name, args, want=(), never=(), before=installed):
    """app.scene with the package and a stick on the unit first"""
    log, bad, _ = app.unit(name, args, before=before)
    at = 0
    for t in want:
        i = log.find(t, at)
        if i < 0: bad.append(f'no {t!r} in the log' + (', or not in its place' if t in log else ''))
        else: at = i + len(t)
    return bad + [f'{t!r} is in the log' for t in never if t in log]


def car():
    """the car's signal reaches the page: parked, driving, parked"""
    return scene('car', '--state 0.3,4 --car sets-off --exit-after 8',
                     ['[car] QVICIFHUInfo: dll 1, instance 1, listening 1', 'carSource QVICIFHUInfo: подписка есть',
                      '[tv] the page has speed level 3, restricted 1', '[tv] the page has speed level 0, restricted 0'])


def car_30():
    """an IHU 3.0 is not asked for a signal that was only read in a 3.2's firmware"""
    return scene('car-30', '--unit 3.0 --state 0.3,4 --exit-after 3', ['[car] not an IHU 3.2'], ['QVICIFHUInfo: dll'])


def kept():
    """what the page saves is on the disk at once, and the page gets it back before the catalog"""
    log, bad, root = app.unit('kept', '--state 0.3,3 --signal 1,saved,{"version":1} --exit-after 2', before=installed)
    f = app.data('kept') / 'state.json'
    if not f.exists() or f.read_text() != '{"version":1}': bad.append(f'state.json is {f.read_text() if f.exists() else "missing"!r}')
    log, again, _ = app.unit('kept', '--state 0.3,3 --exit-after 2')
    if '[tv] state given back: 13 characters' not in log: again.append('the state is not given back')
    if log.find('main.qml gets stored') > log.find('main.qml gets catalogText') >= 0: again.append('the catalog came before the state')
    if 'main.qml gets catalogText' not in log or '"ru-vgtrk"' not in log: again.append('no catalog for the page')
    return bad + again


def usb():
    """the stick's playlists are listed, read as text, and an EPG beside them can be asked for by its file:// address"""
    return scene('usb', '--state 0.3,4 --signal 1,wantsFile,1,\\UH1\\SensusTV\\my-playlist.m3u '
                     '--signal 1.5,wantsFetch,2,file:///UH1/SensusTV/missing.xml --exit-after 3',
                     ['[usb] 1 stick(s), 2 file(s) for the app', '"name":"sources.json"', '"name":"my-playlist.m3u"',
                      '[usb] read 439 characters', '[usb] cannot read a file: ошибка 2'], ['notes.txt'])     # 466 bytes of UTF-8


def absent():
    """what this build does not have says so, to the log and to the page"""
    return scene('absent', '--state 0.3,4 --signal 1,wantsFetch,3,https://live.smotrim.ru/a.m3u8 --signal 1.2,wantsPlay,https://live.smotrim.ru/a.m3u8 '
                     '--signal 1.4,wantsRelay,https://ppng.io,https://yapopov-vc.github.io/sensus-tv/add/ --signal 1.6,videoPlace,10,56,748,421,1 --exit-after 3',
                     ['[net] not in this build', 'в этой тестовой сборке нет сети', '[player] asked to play', 'playerState noplayer',
                      '[relay] not in this build', '[video] place 10,56 748x421, picture 1'])


def page():
    p = app.page()
    if p.bad: return p.result()
    p.hear('saved', 'wantsPlay', 'wantsFetch', 'wantsUsbScan', 'logLine')
    catalog = (app.pkg / 'qml/sources.json').read_text()
    p.set('catalogText', catalog)
    p.place(10, 56, 748, 856, 1)
    p.expect('channels from the catalog', len(p.get('channels').toVariant()) if hasattr(p.get('channels'), 'toVariant') else len(p.get('channels')), 3)
    asked = [t for t in p.told if t[0] == 'wantsFetch']
    p.expect('the stream is asked for first', len(asked) > 0, True)
    if asked:                                          # as the host answers in this build: no network, so the channel's own address
        p.set('fetched', json.dumps({'id': asked[0][1], 'status': 0, 'url': asked[0][2], 'text': '', 'error': 'no network'}))
    p.expect('the test override is on by default', p.get('testOverride'), True)
    p.expect('a picture before any car signal, with the override', p.get('pictureAllowed'), True)
    p.expect('the override badge', p.find('overrideBadge').property('label'), 'ТЕСТ: видео без учёта движения')
    p.set('playerState', 'noplayer')
    p.shot('override-no-signal')
    p.set('carRestricted', 1)
    p.expect('a picture while restricted, with the override', p.get('pictureAllowed'), True)
    p.set('testOverride', False)
    p.expect('no picture while restricted, without the override', p.get('pictureAllowed'), False)
    p.expect('the sound-only card', p.find('audioOnly').property('visible'), True)
    p.shot('restricted')
    p.set('carRestricted', 0)
    p.expect('a picture when the car allows it', p.get('pictureAllowed'), True)
    p.set('tab', 3)                                    # the tabs come from a Repeater: findChild does not see them
    p.set('testRevealed', True)
    p.shot('settings')
    p.tap('diagnostics')
    p.expect('the diagnostics page', p.get('page'), 'diagnostics')
    p.shot('diagnostics')
    p.expect('told to the program', [t[0] for t in p.told if t[0] == 'wantsPlay'][:1], ['wantsPlay'])
    p.expect('the state is saved', any(t[0] == 'saved' and json.loads(t[1])['version'] == 1 for t in p.told), True)
    p.shot('full')
    return p.result()


results = app.together({'car': car, 'car-30': car_30, 'kept': kept, 'usb': usb, 'absent': absent})
results.update(app.usual())
if not app.only or 'page' in app.only: results['page'] = page()     # last and here: Qt wants the first thread
app.report(results)
