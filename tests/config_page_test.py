# SPDX-FileCopyrightText: 2026 MrReSc
# SPDX-License-Identifier: Apache-2.0

import json
import os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import tempfile
from threading import Event, Thread
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'


def main():
    with ZipFile(BUILD / 'simply-digital.pbw') as bundle:
        settings = bundle.read('config.html')
        assert settings.count(b'src="data:image/png;base64,') == 2, 'Offline previews are missing'
        scripts = b'<script src="/checks.js"></script><script src="/pebble-js-app.js"></script>'
        pages = {
            '/': ('text/html; charset=utf-8', settings.replace(b'<script>', scripts + b'<script>', 1)),
            '/checks.js': ('text/javascript', (ROOT / 'tests/support/config_page_checks.js').read_bytes()),
            '/pebble-js-app.js': ('text/javascript', bundle.read('pebble-js-app.js')),
        }

    finished = Event()
    result = {}

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, format, *args):
            pass

        def do_GET(self):
            if self.path not in pages:
                self.send_error(404)
                return
            content_type, content = pages[self.path]
            self.send_response(200)
            self.send_header('Content-Type', content_type)
            self.send_header('Content-Length', str(len(content)))
            self.end_headers()
            self.wfile.write(content)

        def do_POST(self):
            if self.path != '/result':
                self.send_error(404)
                return
            result.update(json.loads(self.rfile.read(int(self.headers['Content-Length']))))
            self.send_response(204)
            self.end_headers()
            finished.set()

    with tempfile.TemporaryDirectory(prefix='config-page-test-', dir=BUILD) as directory:
        work = Path(directory)
        for subdir in ('profile', 'config', 'cache'):
            (work / subdir).mkdir()
        env = dict(os.environ, XDG_CONFIG_HOME=str(work / 'config'),
                   XDG_CACHE_HOME=str(work / 'cache'), TMPDIR=str(work), MOZ_DISABLE_LANGPACKS='1')
        with ThreadingHTTPServer(('127.0.0.1', 0), Handler) as server, (work / 'firefox.log').open('w+') as log:
            Thread(target=server.serve_forever, daemon=True).start()
            browser = subprocess.Popen(
                ['firefox', '--headless', '--no-remote', '--profile', str(work / 'profile'),
                 f'http://127.0.0.1:{server.server_port}/'], env=env, stdout=log, stderr=subprocess.STDOUT)
            try:
                if not finished.wait(25):
                    log.seek(0)
                    raise AssertionError(f'Firefox did not report a result.\n{log.read()}')
                for check in result['passed']:
                    print(f'PASS {check}')
                if result.get('error'):
                    raise AssertionError(result['error'])
            finally:
                browser.terminate()
                browser.wait(timeout=10)
                server.shutdown()


if __name__ == '__main__':
    main()
