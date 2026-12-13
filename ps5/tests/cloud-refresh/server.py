# PSSwanStation - a stand-in for Dropbox for ps5/tests/cloud-refresh: the
# token answer comes after DELAY seconds, the folders are empty.
#
# SPDX-FileCopyrightText: 2026 Press5elect
# SPDX-License-Identifier: GPL-3.0-or-later
import http.server, json, sys, time

delay = float(sys.argv[2])

class Handler(http.server.BaseHTTPRequestHandler):
    def answer(self, code, body):
        data = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length", "0")))
        if self.path == "/oauth2/token":
            time.sleep(delay)
            self.answer(200, {"access_token": "token", "expires_in": 14400})
        elif self.path.startswith("/2/files/list_folder"):
            self.answer(200, {"entries": [], "cursor": "c", "has_more": False})
        elif self.path == "/2/files/upload":
            self.answer(200, {"name": "x"})
        else:
            self.answer(409, {"error_summary": "path/not_found/"})

    def log_message(self, *args):
        pass

http.server.ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Handler).serve_forever()
