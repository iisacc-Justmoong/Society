#!/usr/bin/env python3
"""Exercise the native sender only against an isolated loopback fixture."""
import http.server
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time

binary, resources = sys.argv[1:3]
requests = []
release = threading.Event()

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_args):
        pass

    def do_POST(self):
        data = self.rfile.read(int(self.headers['Content-Length']))
        requests.append((self.path, json.loads(data), dict(self.headers)))
        if self.path == '/hang':
            release.wait(5)
            return
        self.send_response(500 if self.path == '/failure' else 204)
        self.end_headers()

server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
try:
    with tempfile.TemporaryDirectory(prefix='first-launch-test-', dir=resources) as directory:
        marker = Path(directory) / 'settings' / 'first_launch_reported'
        base = f'http://127.0.0.1:{server.server_port}'
        def run(path, expectation):
            subprocess.run([binary, str(marker), base + path, expectation], check=True, timeout=8)
        run('/success', 'disabled')
        assert not requests and not marker.exists()
        run('/failure', 'failed')
        assert not marker.exists() and len(requests) == 1
        start = time.monotonic()
        run('/hang', 'exit')
        assert time.monotonic() - start < 4.75
        assert not marker.exists() and len(requests) == 2
        start = time.monotonic()
        run('/hang', 'failed')
        assert 2 <= time.monotonic() - start < 7
        assert not marker.exists() and len(requests) == 3
        release.set()
        run('/success', 'reported')
        assert marker.is_file() and len(requests) == 4
        run('/success', 'skipped')
        assert len(requests) == 4
        for _, body, headers in requests:
            assert body == {'product': 'society', 'platform': 'macos', 'app_version': '1.2.3'}
            assert not any(key.lower() in ('cookie', 'authorization', 'user-agent') for key in headers)
    print('Native first-launch loopback transport contracts passed')
finally:
    release.set()
    server.shutdown()
    server.server_close()
    thread.join(timeout=5)
