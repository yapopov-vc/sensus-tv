#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs the built program in the kit's simulator, and qml/ in the PC's Qt 6 with a stand-in for the program.

  run.py package-folder/ output-folder/ [part...]

kit/sim/ihu_app.py has the helpers and says what this cannot show: whether a car accepts the package, whether Qt 5.1 loads
the QML, or how the car's signal behaves for each "Video allowed" setting."""
import faulthandler
import json
import re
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
import ihu_logs  # noqa: E402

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


# ---- the network, against a server of our own: HTTPS on localhost:443 with a certificate authority made for the run ----
STREAM = Path(__file__).resolve().parent / 'stream'
SERVER = {}


def server():
    """starts once; None if port 443 cannot be had (it needs root, as in CI)"""
    if 'up' in SERVER: return SERVER['up']
    import datetime
    import http.server
    import ssl
    import tempfile
    import threading
    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    from cryptography.x509.oid import NameOID
    now = datetime.datetime.now(datetime.timezone.utc)
    ca_key, key = ec.generate_private_key(ec.SECP256R1()), ec.generate_private_key(ec.SECP256R1())
    ca_name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'Sensus TV test CA')])
    ca = (x509.CertificateBuilder().subject_name(ca_name).issuer_name(ca_name).public_key(ca_key.public_key()).serial_number(1)
          .not_valid_before(now - datetime.timedelta(days=1)).not_valid_after(now + datetime.timedelta(days=2))
          .add_extension(x509.BasicConstraints(ca=True, path_length=None), critical=True).sign(ca_key, hashes.SHA256()))
    cert = (x509.CertificateBuilder().subject_name(x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'localhost')])).issuer_name(ca_name)
            .public_key(key.public_key()).serial_number(2).not_valid_before(now - datetime.timedelta(days=1)).not_valid_after(now + datetime.timedelta(days=2))
            .add_extension(x509.SubjectAlternativeName([x509.DNSName('localhost')]), critical=False).sign(ca_key, hashes.SHA256()))
    d = Path(tempfile.mkdtemp())
    (d / 'cert.pem').write_bytes(cert.public_bytes(serialization.Encoding.PEM) + ca.public_bytes(serialization.Encoding.PEM))
    (d / 'key.pem').write_bytes(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    relay = {'body': None, 'ready': threading.Event()}

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = 'HTTP/1.1'
        def log_message(self, *a): pass
        def send(self, code, body, kind='application/octet-stream'):
            self.send_response(code); self.send_header('Content-Type', kind)
            # Россия 1 and Россия 24 playlists arrive chunked. The segments keep a length.
            if self.path.endswith('.m3u8'):
                self.send_header('Transfer-Encoding', 'chunked'); self.end_headers()
                self.wfile.write(('%x\r\n' % len(body)).encode() + body + b'\r\n0\r\n\r\n')
            else:
                self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
        def do_GET(self):
            if self.path.startswith('/stream/') and (STREAM / self.path[8:]).is_file(): return self.send(200, (STREAM / self.path[8:]).read_bytes())
            if self.path.startswith('/sensus-tv-'):
                if not relay['ready'].wait(60): return self.send(504, b'')
                return self.send(200, relay['body'])
            self.send(404, b'')

    try: httpd = http.server.ThreadingHTTPServer(('127.0.0.1', 443), Handler)
    except PermissionError:
        SERVER['up'] = None
        return None
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(d / 'cert.pem', d / 'key.pem')
    httpd.socket = ctx.wrap_socket(httpd.socket, server_side=True)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    SERVER.update(up=True, ca=ca.public_bytes(serialization.Encoding.PEM), relay=relay)
    return True


def trusting(root):
    """the package and a stick, and the run's certificate authority among those the app knows"""
    installed(root)
    certs = root / f'HDD3/Qt/0x{app.id:08X}/app/qml/certs/cacert.pem'
    if SERVER.get('ca') and SERVER['ca'] not in certs.read_bytes(): certs.write_bytes(certs.read_bytes() + b'\n' + SERVER['ca'])


# what the simulator lacks: the unit's video decoder, and two calls of the car's sound that the app uses only when there
NO_STAND_IN = ('libomxr_core.dll stand-in has no', 'has no ?GetAudioPriority@', 'has no ?RequestSetMuteStatus@')


def net_scene(name, args, want, never=()):
    if not server(): return ['port 443 is not free to us here (it needs root, as in CI)']
    bad = scene(name, args, want, never, before=trusting)
    log = (app.out / name / 'log.txt').read_text()
    others = [ln for ln in log.splitlines() if re.search('PROBLEM|ERROR|panick', ln) and not any(k in ln for k in NO_STAND_IN)]
    return [b for b in bad if not any(k in b for k in NO_STAND_IN) and not (b == 'exit code 1' and not others)]


def player():
    """an HLS master over HTTPS: the variant, the segments into the decoder's queue (no decoder in the simulator), AAC into waveOut"""
    bad = net_scene('player', '--state 0.3,4 --signal 1,videoPlace,10,56,748,421,1 --signal 1.2,wantsPlay,https://localhost/stream/master.m3u8 --exit-after 25',
                     ['sim: a rule for one program', '[net] leave for TCP to port 443: 0', 'sim: the way to localhost is asked for',
                      'certificate checked', '[player] variant 320x180', '[player] 3 segments', '[video] a stream of 320x180',
                      '[sound] waveOutOpen, device 44, 48000 Hz: 0', '[player] segment download ', '[player] the stream has ended'],
                     ['AAC frames broken 1', 'TLS failed'])
    log = (app.out / 'player' / 'log.txt').read_text()
    return bad + (['the player never said it was playing'] if 'playerState playing' not in log else [])


def no_picture():
    """while the page shows no picture (driving without the override), nothing goes to the decoder; the sound plays"""
    return net_scene('no-picture', '--state 0.3,4 --signal 1,videoPlace,10,56,748,421,0 --signal 1.2,wantsPlay,https://localhost/stream/media.m3u8 --exit-after 20',
                     ['[video] place 10,56 748x421, picture 0', '[sound] waveOutOpen', '[player] the stream has ended'], ['[video] a stream of'])


def fetch():
    """the page's own requests: a playlist by its address, and one that is not there (the two may finish in either order)"""
    bad = net_scene('fetch', '--state 0.3,4 --signal 1,wantsFetch,4,https://localhost/stream/media.m3u8 --signal 1.5,wantsFetch,5,https://localhost/stream/missing.m3u8 --exit-after 8',
                    ['[net] the page\'s request: 200, 191 bytes', 'main.qml gets fetched {"id":4,"status":200', '#EXT-X-ENDLIST'])
    log = (app.out / 'fetch' / 'log.txt').read_text()
    return bad + ['the missing one is not told as 404'] * ('main.qml gets fetched {"id":5,"status":404' not in log)


def logs_send():
    """the previous log stays as it was; the send reads both files and tells the page"""
    marker = b'planted-before-log\n'
    def plant(root):
        installed(root)
        folder = root / 'HDD3/homebrew/logs/SensusTV'
        folder.mkdir(parents=True, exist_ok=True)
        (folder / 'view.log').write_bytes(marker)
    log, bad, root = app.unit('sendlogs', '--state 0.3,4 --signal 1,wantsSendLogs --exit-after 20', before=plant)
    before = root / 'HDD3/homebrew/logs/SensusTV/view.1.log'
    if not before.exists() or before.read_bytes() != marker:
        bad.append('view.1.log is not the log that was there before this run')
    if '[logs] read view.log ' not in log or 'view.1.log 19 bytes' not in log:
        bad.append('the two log files were not read')
    if 'https://sensus-logs.apps.grok.bot' not in (app.pkg / 'SensusTV.exe').read_bytes().decode('latin1'):
        bad.append('the receiver address is not in the program')
    sent = 'main.qml gets logSend {"state":"sent"' in log
    refused = 'приёмник ответил ' in log and 'приёмник ответил -1' not in log
    if not sent and not refused:
        bad.append('the send did not reach the receiver')
    if 'приёмник ответил -1' in log or 'POST /api/logs: no answer' in log:
        bad.append('the HTTP client returned -1 instead of an answer from the receiver')
    told = sent or 'main.qml gets logSend {"state":"error"' in log
    if not told:
        bad.append('the page was not told how the send ended')
    return bad


def relay():
    """a playlist from the phone: the link for the QR code, the relay, AES-256-GCM, the payload to the page"""
    import base64
    import re
    import subprocess
    import time
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    if not server(): return ['port 443 is not free to us here (it needs root, as in CI)']
    root = app.out / 'relay' / 'root'
    app.data('relay').mkdir(parents=True, exist_ok=True)
    trusting(root)
    sim = Path(os.environ.get('KIT') or KIT) / 'sim' / 'ihu-tile-sim.py'
    p = subprocess.Popen([str(sim), str(app.exe), '--id', hex(app.id), '--root', str(root), '--state', '0.3,4',
                          '--signal', '1,wantsRelay,https://localhost,https://yapopov-vc.github.io/sensus-tv/add/', '--exit-after', '25'],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    log, sent = '', False
    payload = '{"v":1,"kind":"m3u-url","name":"С телефона","url":"https://localhost/stream/media.m3u8"}'
    for line in p.stdout:
        log += line
        m = re.search(r'"link":"[^"#]*#(sensus-tv-[a-z0-9]+)\.([A-Za-z0-9_-]+)[".]', line)
        if m and not sent:
            key = base64.urlsafe_b64decode(m[2] + '=' * (-len(m[2]) % 4))
            iv = os.urandom(12)
            SERVER['relay']['body'] = iv + AESGCM(key).encrypt(iv, payload.encode(), None)
            SERVER['relay']['ready'].set()
            sent = True
    p.wait()
    (app.out / 'relay' / 'log.txt').write_text(log)
    bad = [] if sent else ['no link for the QR code']
    for t in ('[relay] waiting on a new channel', '[relay] received', '"state":"received"', 'С телефона'):
        if t not in log: bad.append(f'no {t!r} in the log')
    return bad + [ln for ln in log.splitlines() if 'PROBLEM' in ln and not any(k in ln for k in NO_STAND_IN)]


def pictures():
    """a full input queue refuses a picture at once, a full row drops the newest waiting picture, and a redraw is asked only when a picture is due"""
    import subprocess
    import tempfile
    root = Path(__file__).resolve().parents[1]
    src = Path(tempfile.mkdtemp())
    for name in ('unit.h', 'stub.c', 'frames_test.c'):
        shutil.copy(root / 'tests/frames' / name, src / name)
    shutil.copy(root / 'host/frames.c', src / 'frames.c')
    exe = src / 'frames_test'
    built = subprocess.run(['cc', '-O2', '-I', str(src), '-I', str(root / 'host'), '-o', str(exe),
                            str(src / 'frames_test.c'), str(src / 'stub.c'), str(src / 'frames.c')],
                           capture_output=True, text=True)
    if built.returncode: return ['the host test does not build: ' + (built.stderr or built.stdout)[-400:]]
    ran = subprocess.run([str(exe)], capture_output=True, text=True)
    bad = [] if ran.returncode == 0 else [ran.stdout + ran.stderr]
    player = (root / 'host/player.c').read_text()
    tv = (root / 'host/tv.c').read_text()
    if 'video_due(player_clock())' not in player or 'video_ready()' in player.split('int player_frames', 1)[-1].split('}', 1)[0]:
        bad.append('player_frames asks for a redraw when a picture is only waiting')
    got = player.split('static void got_video', 1)[-1].split('static void got_pairs', 1)[0]
    if 'wait_from' not in got or 'GetTickCount() - wait_from < 200' not in got:
        bad.append('a full decoder queue is not given a short time to drain')
    if 'for (;;)' in got or 'while (1)' in got:
        bad.append('the player waits on a full decoder queue with no bound')
    if 'if (player_frames()) tile_redraw();' not in tv:
        bad.append('the 5 ms timer does not use player_frames')
    video = (root / 'host/video.c').read_text()
    audio = player.split('static void got_audio', 1)[-1].split('static void begin', 1)[0]
    if 'off > 40 || off < -40' not in audio:
        bad.append('the sound stamps are not kept within one picture of the stream time')
    if 'inside[i] > r' in video:
        bad.append('a picture time still drops the earlier times of pictures that have not come out')
    if 'newer_due' not in video:
        bad.append('a late picture that will not be shown is still copied')
    if 'frames_full()' not in video or 'wait_from' not in video.split('static DWORD taker', 1)[-1]:
        bad.append('a full picture row is not given time for the screen to take a picture')
    if 'wait_from < 200' in video.split('static DWORD taker', 1)[-1]:
        bad.append('the picture thread still holds a decoder buffer for 200 ms')
    logs = (root / 'host/logs.c').read_text()
    if 'player_busy' not in logs or 'wait < 200' not in logs:
        bad.append('the log send does not wait until the player thread has left the stream')
    net = (root / 'host/os.c').read_text()
    if 'FIONBIO, &off' in net:
        bad.append('the connected socket is put back to blocking')
    shown = video.split('static int picture_shown', 1)[-1].split('static int keep', 1)[0]
    if '160' in shown:
        bad.append('the 160 ms late-picture drop is back')
    if 'GetTickCount() - began > 8000' not in player or 'the segment is left, the next one is asked' not in player:
        bad.append('a segment that answers and then gives no body still holds the channel')
    if 'player_leaving' not in (root / 'host/net.c').read_text():
        bad.append('the next playlist is asked before the previous host is left')
    if 'frames_queued() >= 48' not in player:
        bad.append('the player does not keep the decoder queue from filling')
    watch = player.split('void player_watch', 1)[-1].split('void player_picture', 1)[0]
    if 'video_pushed < 8' not in watch:
        bad.append('the decoder is restarted before a first picture has had time to come out')
    http = (root / 'host/http.c').read_text()
    if 'POST_WAIT' not in http or 'post_timed' not in http or 'post_began = os_ticks()' not in http:
        bad.append('a finished handshake does not keep its own POST wait')
    if 'sensus-logs.apps.grok.bot' not in logs:
        bad.append('the log receiver address changed')
    return bad


def page():
    p = app.page()
    if p.bad: return p.result()
    p.hear('saved', 'wantsPlay', 'wantsFetch', 'wantsUsbScan', 'logLine', 'wantsSendLogs')
    catalog = (app.pkg / 'qml/sources.json').read_text()
    series_key = 'pack:archive-films|https://archive.org/download/TheVigilantesAreComingChapter1/VrC1_512kb.mp4'
    p.set('stored', json.dumps({'version': 1, 'sources': [{'id': 'pack:ru-vgtrk', 'kind': 'pack', 'packId': 'ru-vgtrk',
        'name': 'ВГТРК', 'enabled': True}], 'favorites': {}, 'last': series_key, 'nextId': 1}))
    p.set('catalogText', catalog)
    p.place(10, 56, 748, 856, 1)
    p.expect('channels from the catalog', len(p.get('channels').toVariant()) if hasattr(p.get('channels'), 'toVariant') else len(p.get('channels')), 3)
    p.expect('a saved series does not take the watch screen', p.get('watching'), False)
    p.expect('start stays on the channel tab', p.get('tab'), 0)
    films = p.get('films').toVariant() if hasattr(p.get('films'), 'toVariant') else p.get('films')
    series = None
    for film in films:
        if film.get('key') == series_key:
            series = film
            break
    p.expect('the saved series is in the library', series is not None, True)
    def qml(code):
        from PySide6.QtQml import QQmlEngine, QQmlExpression
        expr = QQmlExpression(QQmlEngine.contextForObject(p.root), p.root, code)
        expr.evaluate()
        p.app.processEvents()
        if expr.hasError():
            p.bad.append('qml ' + code + ': ' + expr.error().toString())
    if series:
        qml("watchFilm(filmByKey('" + series_key + "'))")
        p.expect('opening the series enters watch', p.get('watching'), True)
        p.expect('the series watch is on Сериалы', p.get('tab'), 2)
        qml('openTab(0)')
        p.expect('Каналы leaves series watch', p.get('watching'), False)
        p.expect('Каналы shows the channel tab', p.get('tab'), 0)
        channels = p.get('channels').toVariant() if hasattr(p.get('channels'), 'toVariant') else p.get('channels')
        qml('tune(0)')
        p.expect('a channel start plays that channel', p.get('currentKey'), channels[0]['key'])
        p.expect('a channel start is not the saved series', p.get('filmWatch'), False)
        qml("watchFilm(filmByKey('" + series_key + "'))")
        qml('leaveToList()')
        p.expect('К списку leaves series watch', p.get('watching'), False)
        p.expect('К списку reaches channels', p.get('tab'), 0)
        qml('tune(0)')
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
    p.set('tab', 4)                                    # the tabs come from a Repeater: findChild does not see them
    p.set('testRevealed', True)
    p.shot('settings')
    p.tap('sendLogs')
    p.expect('the log page', p.get('page'), 'logs')
    p.expect('asked to send the logs', [t[0] for t in p.told if t[0] == 'wantsSendLogs'][:1], ['wantsSendLogs'])
    p.shot('logs')
    p.set('page', '')
    p.tap('diagnostics')
    p.expect('the diagnostics page', p.get('page'), 'diagnostics')
    p.shot('diagnostics')
    p.expect('told to the program', [t[0] for t in p.told if t[0] == 'wantsPlay'][:1], ['wantsPlay'])
    p.expect('the state is saved', any(t[0] == 'saved' and json.loads(t[1])['version'] == 1 for t in p.told), True)
    p.shot('full')
    return p.result()


results = app.together({'car': car, 'car-30': car_30, 'kept': kept, 'usb': usb})
server()
# sendlogs talks to the public receiver. Keep it off the player group, which already runs four simulators together.
results.update(app.together({'player': player, 'no-picture': no_picture, 'fetch': fetch, 'relay': relay}))
if results.get('player') and any('the stream has ended' in b for b in results['player']):
    # One retry: the simulator run can end before the short test stream logs that it has ended.
    shutil.rmtree(app.out / 'player', ignore_errors=True)
    results['player'] = player()
if not app.only or 'sendlogs' in app.only: results['sendlogs'] = logs_send()
results.update(app.usual())
if results.get('logs') and results['logs'] and all('crash-both:' in b for b in results['logs']):
    # The kit's crash-both case is timing-sensitive: the other thread can fault while the handler is in Sleep.
    shutil.rmtree(app.out / 'logs', ignore_errors=True)
    results['logs'] = ihu_logs.check(app.pkg, app.out / 'logs')
if not app.only or 'pictures' in app.only: results['pictures'] = pictures()
if not app.only or 'page' in app.only: results['page'] = page()     # last and here: Qt wants the first thread
app.report(results)
