#!/usr/bin/env python3
"""PSSwanStation: a stand-in for GameHacking.org, for ps5/tests/gamehacking/run.sh.

  server.py PORT CERT KEY LOG

Answers as the site's pages are made (the PlayStation list, a game page, the
export), sets cookies as it does, and checks that the export is asked as the
game page's form asks it: the cookies the list and the page set, the page as
its referrer, format=libretro, the page's sysID and its code ids. What it was
asked goes, a line each, into LOG.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import http.server
import ssl
import sys
import urllib.parse

PORT, CERT, KEY, LOG = int(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4]

LIST = """<table><tr><th class="active" colspan="8">Test Game</th></tr>
<tr><td><a href="/game/88803">(NTSC-U)</a></td><td>SLUS-00594</td><td>3 codes</td></tr>
<tr><td><a href="/game/88804">(PAL)</a></td><td>SLES-00123</td></tr></table>"""

PAGE = """<html><head><title>GameHacking.org | Test Game</title></head><body>
<form action="/inc/sub.exportCodes.php" method="post">
<input type="hidden" name="sysID" value="7" />
<input type="hidden" name="gamID" value="88803" />
<input type="checkbox" value="455501" name="codID[]"> Infinite Health
<input type="checkbox" value="455502" name="codID[]"> Max Money
<input type="checkbox" value="455503" name="codID[]"> Encrypted
</form></body></html>"""

EXPORT = """cheats = 3

cheat0_desc = "Infinite Health"
cheat0_code = "800A1234+0063"
cheat0_enable = false

cheat1_desc = "Max Money"
cheat1_code = "800B0000+FFFF+800B0002+00FF"
cheat1_enable = false

cheat2_desc = "Encrypted"
cheat2_code = "$1234ABCD"
cheat2_enable = false
"""

BLOCKED = """<!DOCTYPE html><html><head><title>Attention Required! | Cloudflare</title></head>
<body><div id="cf-error-details">Sorry, you have been blocked</div></body></html>"""


def log(line):
    with open(LOG, "a") as f:
        f.write(line + "\n")


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def answer(self, status, body, cookies=(), server="stand-in"):
        data = body.encode()
        self.send_response(status)
        self.send_header("Server", server)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        for cookie in cookies:
            self.send_header("Set-Cookie", cookie)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        path = urllib.parse.unquote(self.path)
        log(f"GET {path} cookie={self.headers.get('Cookie', '')}")
        if path.startswith("/system/psx/"):
            title = path[len("/system/psx/"):]
            if title == "Blocked Game":
                return self.answer(403, BLOCKED, server="cloudflare")
            if title == "Test Game":
                return self.answer(200, LIST, ["sid=abc123; Path=/; HttpOnly"])
            return self.answer(200, "<table></table>")
        if path == "/game/88803":
            if "sid=abc123" not in self.headers.get("Cookie", ""):
                return self.answer(400, "no session")
            return self.answer(200, PAGE, ["page=88803; Path=/"])
        return self.answer(404, "not found")

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        form = urllib.parse.parse_qs(self.rfile.read(length).decode())
        cookie = self.headers.get("Cookie", "")
        log(f"POST {self.path} cookie={cookie} referer={self.headers.get('Referer', '')} "
            f"type={self.headers.get('Content-Type', '')} form={sorted(form.items())}")
        wanted = {"format": ["libretro"], "sysID": ["7"], "gamID": ["88803"], "codID": ["455501,455502,455503"],
                  "filename": ["SLUS-00594"], "download": ["true"]}
        if (self.path != "/inc/sub.exportCodes.php" or form != wanted or "sid=abc123" not in cookie
                or "page=88803" not in cookie or not self.headers.get("Referer", "").endswith("/game/88803")
                or self.headers.get("Content-Type") != "application/x-www-form-urlencoded"):
            return self.answer(400, "not as the page's form asks")
        return self.answer(200, EXPORT)

    def log_message(self, *args):
        pass


httpd = http.server.HTTPServer(("localhost", PORT), Handler)
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(CERT, KEY)
httpd.socket = context.wrap_socket(httpd.socket, server_side=True)
httpd.serve_forever()
