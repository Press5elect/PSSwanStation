#!/usr/bin/env python3
"""PSSwanStation - a stand-in for Dropbox that keeps files in a folder (run.sh).

    server.py PORT FOLDER

FOLDER/../fail-list, a number N: the Nth list (.psswanstation-sync) sent from
now on is refused with 503, once. FOLDER/../slow, seconds: each file read
takes that long.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import http.server
import json
import sys
import time
from pathlib import Path

ROOT = Path(sys.argv[2])


def number(name):
    file = ROOT.parent / name
    return float(file.read_text()) if file.exists() else 0


class Handler(http.server.BaseHTTPRequestHandler):
    def answer(self, code, body):
        body = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", "0")))
        if self.path == "/oauth2/token":
            return self.answer(200, {"access_token": "t", "expires_in": 14400})
        asked = json.loads(self.headers.get("Dropbox-API-Arg") or body or b"{}").get("path", "")
        path = ROOT / asked.lstrip("/")
        missing = {"error_summary": "path/not_found/"}
        if self.path == "/2/files/list_folder":
            if not path.is_dir():
                return self.answer(409, missing)
            return self.answer(200, {"cursor": "c", "has_more": False, "entries": [
                {".tag": "file", "path_display": asked + "/" + f.name, "path_lower": (asked + "/" + f.name).lower(),
                 "size": f.stat().st_size} for f in sorted(path.iterdir())]})
        if self.path == "/2/files/download":
            if not path.name.startswith("."):
                time.sleep(number("slow"))
            return self.answer(200, path.read_bytes()) if path.is_file() else self.answer(409, missing)
        if self.path == "/2/files/upload":
            left = number("fail-list")
            if path.name == ".psswanstation-sync" and left:
                (ROOT.parent / "fail-list").write_text(str(left - 1))
                if left == 1:
                    return self.answer(503, {"error_summary": "unavailable"})
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(body)
            return self.answer(200, {"name": path.name})
        if self.path == "/2/files/delete_v2" and path.exists():
            path.unlink()
            return self.answer(200, {})
        self.answer(409, missing)

    def log_message(self, *_):
        pass


http.server.ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Handler).serve_forever()
