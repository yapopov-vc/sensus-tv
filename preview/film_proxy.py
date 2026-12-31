#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Desktop preview helper. QtMultimedia reads a remote MP4 on one connection. Archive.org
# answers that connection slowly, and His Girl Friday cannot start until its 4.8 MB index
# has arrived. This reader asks for several ranges at once and passes the bytes to the preview.
import sys
import threading
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HOST = "127.0.0.1"
PORT = 8766
PARTS = 8
CHUNK = 512 * 1024
AGENT = "SensusTV-preview/0.1"


def open_url(url, start, end):
    headers = {"User-Agent": AGENT}
    if start is not None:
        headers["Range"] = "bytes=%d-%d" % (start, end) if end is not None else "bytes=%d-" % start
    req = urllib.request.Request(url, headers=headers)
    return urllib.request.urlopen(req, timeout=60)


def file_size(url):
    with open_url(url, 0, 0) as reply:
        span = reply.headers.get("Content-Range", "")
        if "/" in span:
            return int(span.rsplit("/", 1)[1]), reply.geturl()
        length = reply.headers.get("Content-Length")
        return (int(length) if length else 0), reply.geturl()


def fetch_range(url, start, end):
    with open_url(url, start, end) as reply:
        return reply.read()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):
        sys.stderr.write("[film] " + (fmt % args) + "\n")

    def do_HEAD(self):
        self._serve(head=True)

    def do_GET(self):
        self._serve(head=False)

    def _serve(self, head):
        parsed = urllib.parse.urlparse(self.path)
        query = urllib.parse.parse_qs(parsed.query)
        url = (query.get("u") or [""])[0]
        if parsed.path != "/play" or not (url.startswith("https://") or url.startswith("http://")):
            self.send_error(404)
            return
        try:
            size, final = file_size(url)
        except Exception as err:
            self.send_error(502, str(err))
            return
        start, end = 0, size - 1 if size else None
        status = 200
        header = self.headers.get("Range", "")
        if header.startswith("bytes=") and size:
            spec = header.split("=", 1)[1].split(",")[0]
            left, _, right = spec.partition("-")
            start = int(left) if left else 0
            end = int(right) if right else size - 1
            if start >= size:
                self.send_error(416)
                return
            end = min(end, size - 1)
            status = 206
        length = 0 if end is None else end - start + 1
        self.send_response(status)
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Type", "video/mp4")
        if length:
            self.send_header("Content-Length", str(length))
        if status == 206:
            self.send_header("Content-Range", "bytes %d-%d/%d" % (start, end, size))
        self.end_headers()
        if head or not length:
            return
        try:
            self._send(final, start, end)
        except Exception as err:
            sys.stderr.write("[film] send stopped: %s\n" % err)

    def _send(self, url, start, end):
        # Keep several ranges in flight and write them in order as soon as the next one is in.
        pending = {}
        next_fetch = start
        next_write = start
        active = 0
        lock = threading.Lock()
        ready = threading.Condition(lock)

        def work(a, b):
            nonlocal active
            try:
                blob = fetch_range(url, a, b)
            except Exception:
                blob = None
            with ready:
                pending[a] = blob
                active -= 1
                ready.notify()

        while next_write <= end:
            with ready:
                while next_fetch <= end and active < PARTS:
                    stop = min(end, next_fetch + CHUNK - 1)
                    active += 1
                    threading.Thread(target=work, args=(next_fetch, stop), daemon=True).start()
                    next_fetch = stop + 1
                while next_write not in pending:
                    ready.wait(0.2)
                blob = pending.pop(next_write)
            if not blob:
                raise RuntimeError("a range did not come")
            self.wfile.write(blob)
            next_write += len(blob)


def main():
    server = ThreadingHTTPServer((HOST, PORT), Handler)
    print("film reader on http://%s:%d/play" % (HOST, PORT), flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
