#!/usr/bin/env python3
"""PSSwanStation: a stand-in for GameHacking.org, for ps5/tests/gamehacking/run.sh.

  server.py PORT CERT KEY LOG CONTROL_DIR

Answers as the site's pages are made: the list is the table browsers save of
the site's system pages (a heading row for each game, then a row for each
release: Version linked to /game/ID, Serial, Size, CRC32, Number of Codes);
a game page has the export form those saved pages have (#exportCodes, posted
to /inc/sub.exportCodes.php, a format and a filename select, hidden sysID,
gamID and download; the codes' "codID[]" checkboxes and a modifier's
"codMods" select around it). The names are made up: no game's.

The export is checked as the page's own script sends it: the format the page
offers, every code id joined by commas, the modifier's chosen value, the page's
sysID and gamID, the cookies the list and the page set, the page as referrer.
What it was asked goes, a line each, into LOG. A file "fail-<gamID>" in
CONTROL_DIR makes that game's export answer an error page (an update that
fails).

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import http.server
import os
import ssl
import sys
import urllib.parse

PORT, CERT, KEY, LOG, CONTROL = int(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5]

HEAD = """<table class="table"><thead><tr><th>Version</th><th class="text-center">Serial</th>
<th class="text-center">Size</th><th class="text-center">CRC32</th><th class="text-center">Number of Codes</th></tr></thead>
<tbody>"""


def release(gid, version, serial, crc, codes):
    return (f'<tr>\n\t<td><a href="/game/{gid}">{version}</a></td>\n\t<td class="text-center">{serial}</td>\n'
            f'\t<td class="text-center">512M</td>\n\t<td class="text-center">{crc}</td>\n'
            f'\t<td class="text-center">{codes}</td>\n</tr>\n')


def game(title, *releases):
    return f'<tr><th class="active" colspan="8">{title} </th></tr>\n' + "".join(releases)


LISTS = {
    "Test Game": game("Test Game",
                      release(88803, "(USA)", "SLUS-00594", "1A2B3C4D", 4),
                      release(88805, "(USA) (Rev 1)", "SLUS_005.94", "5E6F7A8B", 1),
                      release(88804, "(Europe) (En,Fr,De)", "SLES-00123", "9C0D1E2F", 2))
    + game("Test Game 2", release(88809, "(USA)", "SLUS-00777", "00112233", 3)),
    "Plain Game": game("Plain Game", release(88810, "(USA)", "", "44556677", 1),
                       release(88811, "(Japan)", "", "8899AABB", 1)),
    "Twin Game": game("Twin Game", release(88812, "(USA)", "", "CCDDEEFF", 1),
                      release(88813, "(USA) (Alt)", "", "01020304", 1)),
    "Format Game": game("Format Game", release(88820, "(USA)", "SLUS-01002", "05060708", 2)),
    "Empty Game": game("Empty Game", release(88830, "(USA)", "SLUS-01003", "090A0B0C", 0)),
    "Broken Game": game("Broken Game", release(88840, "(USA)", "SLUS-01004", "0D0E0F10", 1)),
    "Other Game": game("Other Game", release(88850, "(Europe)", "SLES-01005", "11121314", 1)),
}

# The page's export form, as the saved pages have it; the formats per page.
RETROARCH_FORMATS = '<option value="Gecko">Gecko  (.gct)</option>\n<option value="Libretro">Libretro / RetroArch  (.cht)</option>\n<option value="Text">Plain Text  (.txt)</option>'
OTHER_FORMATS = '<option value="Gecko">Gecko  (.gct)</option>\n<option value="Text">Plain Text  (.txt)</option>'
PAGES = {
    # gamID: (sysID, codes, formats, filename options, modifier html)
    88803: ("77", ["455501", "455502", "455503", "455504"], RETROARCH_FORMATS, ["Test Game (USA)", "SLUS-00594"],
            '<select name="codMods[455503][0]" class="form-control"><option value="1">One</option>'
            '<option value="5" selected="selected">Five</option></select>'),
    88805: ("77", ["455600"], RETROARCH_FORMATS, ["Test Game (USA) (Rev 1)", "SLUS-00594"], ""),
    88804: ("77", ["455700", "455701"], RETROARCH_FORMATS, ["Test Game (Europe)", "SLES-00123"], ""),
    88810: ("77", ["455800"], RETROARCH_FORMATS, ["Plain Game (USA)"], ""),
    88820: ("77", ["455900", "455901"], OTHER_FORMATS, ["Format Game (USA)", "SLUS-01002"], ""),
    88830: ("77", [], RETROARCH_FORMATS, ["Empty Game (USA)", "SLUS-01003"], ""),
    88840: ("77", ["456000"], RETROARCH_FORMATS, ["Broken Game (USA)", "SLUS-01004"], ""),
    88850: ("77", ["456100"], RETROARCH_FORMATS, ["Other Game (Europe)", "SLES-01005"], ""),
}


def page(gid):
    system, codes, formats, filenames, modifier = PAGES[gid]
    boxes = "\n".join(f'<tr><td class="codID"><input id="code{c}" type="checkbox" value="{c}" name="codID[]" '
                      f'autocomplete="off"/></td><td>Code {c}</td></tr>' for c in codes)
    names = "\n".join(f'<option value="{n}">{n}</option>' for n in filenames)
    return f"""<!DOCTYPE html><html lang="en"><head><title>Cheats - GameHacking.org</title></head><body>
<form id="siteSearch" method="get" action="/search.php"><input type="hidden" name="unrelated" value="not-the-export-form"/></form>
<table>{boxes}</table>
{modifier}
<form id="exportCodes" name="exportCodes" method="post" action="/inc/sub.exportCodes.php">
<select id="format" class="form-control chosen-select" name="format">
{formats}
</select>
<input id="codID" name="codID" type="radio" value="" checked="checked"/>
<input id="dlCodID" name="codID" type="radio" value=""/>
<select id="filename" class="form-control chosen-select" name="filename">
{names}
</select>
<input type="hidden" name="sysID" value="{system}"/>
<input type="hidden" name="gamID" value="{gid}"/>
<input id="dlDownload" type="hidden" name="download" value="true"/>
</form></body></html>"""


# The exports, as RetroArch's cheat files are written.
EXPORTS = {
    88803: """cheats = 4

cheat0_desc = "Infinite Health"
cheat0_code = "800A1234+0063"
cheat0_enable = false

cheat1_desc = "Max Money"
cheat1_code = "800B0000+FFFF+800B0002+00FF"
cheat1_enable = false

cheat2_desc = "Level Select"
cheat2_code = "800C0000+00??"
cheat2_enable = false

cheat3_desc = "Encrypted"
cheat3_code = "$1234ABCD"
cheat3_enable = false
""",
    88805: 'cheats = 1\n\ncheat0_desc = "Infinite Health (Rev 1)"\ncheat0_code = "800A1240+0063"\ncheat0_enable = false\n',
    88804: 'cheats = 1\n\ncheat0_desc = "Europe Code"\ncheat0_code = "800D0000+0001"\ncheat0_enable = false\n',
    88810: 'cheats = 1\n\ncheat0_desc = "Plain Code"\ncheat0_code = "800E0000 0002"\ncheat0_enable = false\n',
    88840: "<!DOCTYPE html><html><body>Error: the export failed</body></html>",
    88850: 'cheats = 1\n\ncheat0_desc = "Other Code"\ncheat0_code = "800F0000+0003"\ncheat0_enable = false\n',
}

BLOCKED = """<!DOCTYPE html><html><head><title>Attention Required! | Cloudflare</title></head>
<body><div id="cf-error-details">Sorry, you have been blocked</div></body></html>"""


def log(line):
    with open(LOG, "a") as f:
        f.write(line + "\n")


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def answer(self, status, body, cookies=(), server="stand-in", kind="text/html; charset=utf-8"):
        data = body.encode()
        self.send_response(status)
        self.send_header("Server", server)
        self.send_header("Content-Type", kind)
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
            return self.answer(200, HEAD + LISTS.get(title, "") + "</tbody></table>", ["sid=abc123; Path=/; HttpOnly"])
        if path.startswith("/game/") and path[6:].isdigit() and int(path[6:]) in PAGES:
            if "sid=abc123" not in self.headers.get("Cookie", ""):
                return self.answer(400, "no session")
            return self.answer(200, page(int(path[6:])), [f"page={path[6:]}; Path=/"])
        return self.answer(404, "not found")

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        form = urllib.parse.parse_qs(self.rfile.read(length).decode(), keep_blank_values=True)
        cookie = self.headers.get("Cookie", "")
        log(f"POST {self.path} cookie={cookie} referer={self.headers.get('Referer', '')} "
            f"type={self.headers.get('Content-Type', '')} form={sorted(form.items())}")
        gid = int(form.get("gamID", ["0"])[0] or 0)
        if gid not in PAGES:
            return self.answer(400, "no such game")
        system, codes, formats, filenames, modifier = PAGES[gid]
        serial_names = [n for n in filenames if n[:4].isalpha() and "-" in n]
        wanted = {"format": ["Libretro"], "sysID": [system], "gamID": [str(gid)], "codID": [",".join(codes)],
                  "filename": [serial_names[0] if serial_names else filenames[0]], "download": ["true"]}
        if modifier:
            wanted["codMods[455503][0]"] = ["5"]
        if (self.path != "/inc/sub.exportCodes.php" or form != wanted or "sid=abc123" not in cookie
                or f"page={gid}" not in cookie or not self.headers.get("Referer", "").endswith(f"/game/{gid}")
                or self.headers.get("Content-Type") != "application/x-www-form-urlencoded"):
            return self.answer(400, "<html>not as the page's form asks</html>")
        if os.path.exists(os.path.join(CONTROL, f"fail-{gid}")):
            return self.answer(200, "<!DOCTYPE html><html><body>Database error</body></html>")
        return self.answer(200, EXPORTS[gid], kind="application/octet-stream")

    def log_message(self, *args):
        pass


httpd = http.server.HTTPServer(("localhost", PORT), Handler)
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(CERT, KEY)
httpd.socket = context.wrap_socket(httpd.socket, server_side=True)
httpd.serve_forever()
