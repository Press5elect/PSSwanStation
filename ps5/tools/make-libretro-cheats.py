#!/usr/bin/env python3
"""PSSwanStation - the libretro database's PlayStation cheats, by serial number,
with GameHacking.org's beside them when asked.

  make-libretro-cheats.py LIBRETRO_DATABASE_DIR OUT.zip
        [--gamehacking DIR [--gamehacking-notes NOTES_DIR]]
  make-libretro-cheats.py --fetch-gamehacking DIR --redump DAT
        [--notes NOTES_DIR] [--refresh] [--max N] (SERIAL... | --serials FILE | --update)

From a checkout of github.com/libretro/libretro-database (CC BY-SA 4.0): its
cht/Sony - PlayStation folder, RetroArch's cheat files, one per game and code
device, named by the game's title and regions ("<title> (USA) (GameShark).cht").
The title knows a game by its disc's serial number, so each file is matched to
serials through the database's own Redump list (metadat/redump), by its whole
name where that is a disc's name, else by its title within the regions the file names. Each serial gets
the codes, in the cheat format the title reads (ps5/src/cheats.cpp), as
<serial>.cht in OUT.zip; the title uses them only for a game the chtdb
collection has no codes for.

Left out of the libretro database's files, as before: Xploder files (another
code format), and codes with a value to be filled in ("????"), whose choices a
RetroArch file does not name.

--gamehacking DIR adds GameHacking.org's RetroArch files of DIR (named
<serial>.gamehacking.cht and <serial>.gamehacking.2.cht, as the title keeps
them in its cheats folder, or as --fetch-gamehacking writes them) to the same
serials' files: each entry saying where it came from (the page, from
NOTES_DIR's <serial>.source notes, as the title writes them); an entry the
libretro database has too (same name, same code) once; a name it has with
another code told apart; a value to fill in as a range to pick from
(OptionRange), as the title reads the downloaded files; what is not GameShark
codes (encrypted ones) counted and said, not added (the zip's format cannot
hold a code the title does not run). Nothing of GameHacking.org is in a
release's zip: build.sh does not pass it (the site's codes belong to their
authors and the site gives no licence to pass them on).

--fetch-gamehacking DIR downloads GameHacking.org's RetroArch files into DIR
for the serials named (or every serial DIR has already, with --update), as the
title's "Download cheats for this game" does (src/gamehacking.h): the site's
list searched by the title Redump gives the serial, the release of the exact
serial (and the revision its Redump name says), the game page's own export
form sent with the format it offers for RetroArch, the answer kept only when
it is a cheat file, through a temporary file. Three seconds between requests,
cookies kept, 40 seconds and 4 MB an answer, Cloudflare's check said and
stopping the run, a serial the site has nothing for remembered for a week
(NOTES_DIR/<serial>.none), at most --max serials a run (50): one game at a time,
never the site's whole list.

The zip is written through a temporary file and renamed into place (a run
that fails leaves the one before whole), its entries in order and with a fixed
date: the same files make the same zip.

SPDX-FileCopyrightText: 2026 Press5elect
SPDX-License-Identifier: GPL-3.0-or-later
"""
import argparse
import html.parser
import http.cookiejar
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile

DEVICES = re.compile(r"\s*\((GameShark|Game Buster|Action Replay|Pro Action Replay|Xploder|Code Breaker|CodeBreaker)[^)]*\)\s*$",
                     re.IGNORECASE)
PAIR = re.compile(r"^[0-9A-Fa-f]{8}[ +:]?[0-9A-Fa-f]{4}$")
FIXED_DATE = (1980, 1, 1, 0, 0, 0)


def reduce(name):
    return re.sub(r"[^a-z0-9]", "", name.lower())


def serial_form(serial):
    serial = serial.strip().upper().replace("_", "-").replace(" ", "-").replace(".", "")
    if re.fullmatch(r"[A-Z]{4}\d{5}", serial):
        serial = serial[:4] + "-" + serial[4:]
    return serial if re.fullmatch(r"[A-Z]{4}-\d{5}", serial) else ""


def redump_serials(path):
    """By whole name and by title alone: the serials of the discs so named; and
    each serial's disc names."""
    by_name, by_title, names = {}, {}, {}
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    for block in text.split("\ngame (")[1:]:
        name = re.search(r'\bname "([^"]+)"', block)
        serials = {s for s in (serial_form(x) for x in re.findall(r'serial "([^"]+)"', block)) if s}
        if not name or not serials:
            continue
        by_name.setdefault(reduce(name.group(1)), set()).update(serials)
        by_title.setdefault(reduce(re.sub(r"\s*\(.*$", "", name.group(1))), set()).update(serials)
        for s in serials:
            names.setdefault(s, []).append(name.group(1))
    return by_name, by_title, names


REGION_PREFIXES = {
    "usa": ("SLUS", "SCUS", "PAPX", "LSP"), "canada": ("SLUS", "SCUS"),
    "europe": ("SLES", "SCES", "SCED", "SLED"), "uk": ("SLES", "SCES"), "germany": ("SLES", "SCES"),
    "france": ("SLES", "SCES"), "italy": ("SLES", "SCES"), "spain": ("SLES", "SCES"), "australia": ("SLES", "SCES"),
    "japan": ("SLPS", "SCPS", "SLPM", "SCPM", "SIPS", "PCPX"), "asia": ("SLPS", "SCPS", "SLPM", "SCPM"),
    "korea": ("SLKA", "SCKA"),
}


def same_regions(serials, title_regions):
    """A title-only match keeps the discs of the regions the cheat file names."""
    m = re.search(r"\(([^)]*)\)", title_regions)
    if not m:
        return serials
    prefixes = set()
    for region in m.group(1).split(","):
        prefixes.update(REGION_PREFIXES.get(region.strip().lower(), ()))
    if not prefixes:
        return serials
    return {s for s in serials if s[:4] in prefixes or s[:3] in prefixes}


def parse_cht(text):
    """RetroArch's cheatN_desc / cheatN_code pairs, in order."""
    values = {}
    for line in text.splitlines():
        m = re.match(r'\s*(cheat\d+_(?:desc|code))\s*=\s*"(.*)"\s*$', line)
        if m:
            values[m.group(1)] = m.group(2)
    entries = []
    i = 0
    while f"cheat{i}_code" in values or f"cheat{i}_desc" in values:
        entries.append((values.get(f"cheat{i}_desc", "").strip(), values.get(f"cheat{i}_code", "").strip()))
        i += 1
    return entries


def convert(desc, code):
    """The code as the title's lines (address and value, one pair a line), or None."""
    if "?" in code or not code:
        return None
    # RetroArch writes "ADDRESS+VALUE+ADDRESS+VALUE..." (sometimes "ADDRESS VALUE" or
    # "ADDRESSVALUE" as one part); encrypted codes ("$...") are another format.
    tokens = [t.strip() for t in re.split(r"[+\n]", code) if t.strip()]
    lines = []
    i = 0
    while i < len(tokens):
        part = tokens[i]
        if PAIR.match(part):
            digits = re.sub(r"[ +:]", "", part)
            i += 1
        elif (re.fullmatch(r"[0-9A-Fa-f]{8}", part) and i + 1 < len(tokens)
              and re.fullmatch(r"[0-9A-Fa-f]{4}", tokens[i + 1])):
            digits = part + tokens[i + 1]
            i += 2
        else:
            return None
        lines.append(digits[:8].upper() + " " + digits[8:].upper())
    return lines or None


# ---- GameHacking.org's RetroArch files, read as the title reads them
# (src/retroarch_cht.h): the same rules, in Python.

def read_retroarch(text):
    """[(index, desc, code)] of a RetroArch cheat file, by their numbers; quoted
    values with \\" and \\\\ read; entries without a code left out."""
    entries = {}
    for line in text.splitlines():
        line = line.strip()
        m = re.match(r'cheat(\d{1,6})_(desc|code|enable)\s*=\s*(.*)$', line)
        if not m:
            continue
        value = m.group(3).strip()
        if len(value) >= 2 and value[0] == '"' and value[-1] == '"':
            value = re.sub(r'\\(["\\])', r"\1", value[1:-1])
        entry = entries.setdefault(int(m.group(1)), {"desc": "", "code": ""})
        if m.group(2) in ("desc", "code"):
            entry[m.group(2)] = value
    return [(i, e["desc"], e["code"]) for i, e in sorted(entries.items()) if e["code"].strip()]


def word(s, n):
    return len(s) == n and re.fullmatch(r"[0-9A-Fa-f?]+", s) is not None


def gameshark_lines(code):
    """(lines, most '?' digits in a word) of a code, or (None, 0) when it is not
    address and value pairs."""
    tokens = [t for t in re.split(r"[+\s,]+", code) if t]
    lines, most, i = [], 0, 0
    while i < len(tokens):
        t = tokens[i]
        if word(t, 8) and i + 1 < len(tokens) and word(tokens[i + 1], 4):
            address, value = t, tokens[i + 1]
            i += 2
        elif word(t, 12):
            address, value = t[:8], t[8:]
            i += 1
        elif len(t) == 13 and t[8] == ":" and word(t[:8], 8) and word(t[9:], 4):
            address, value = t[:8], t[9:]
            i += 1
        else:
            return None, 0
        if "?" in address[:2]:
            return None, 0
        most = max(most, address.count("?"), value.count("?"))
        lines.append((address + " " + value).upper())
    return (lines or None), most


def section_name(index, desc):
    name = re.sub(r"[\[\]\\\r\n\t]", " ", desc).strip()
    return name or f"Code {index + 1}"


def is_cheat_file(text):
    head = text[:512].strip()
    return bool(head) and not head.startswith("<") and bool(read_retroarch(text))


def notes_pages(notes_dir, serial):
    """The game page of each downloaded file of a serial, from its .source note."""
    pages = {}
    path = os.path.join(notes_dir, serial + ".source") if notes_dir else ""
    if not path or not os.path.exists(path):
        return pages
    current = None
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith("file "):
                current = line[5:].strip()
            elif line.startswith("page ") and current:
                pages[current] = re.sub(r"^https?://[^/]+", "gamehacking.org", line[5:].strip())
    return pages


def gamehacking_sections(directory, notes_dir, existing):
    """{serial: [section]} of DIR's downloads, and the counts of what was added,
    left out (not GameShark codes) and already there."""
    added = left = twice = 0
    per_serial = {}
    # The names a serial's file has, across its downloads (.gamehacking.cht and
    # .gamehacking.2.cht): no two sections of one file named the same.
    used = {}
    if not os.path.isdir(directory):
        raise SystemExit(f"make-libretro-cheats.py: {directory}: no such folder")
    for name in sorted(os.listdir(directory)):
        m = re.fullmatch(r"(.+?)\.gamehacking(?:\.(\d))?\.cht", name)
        if not m or not serial_form(m.group(1)):
            continue
        serial = serial_form(m.group(1))
        with open(os.path.join(directory, name), encoding="utf-8", errors="replace") as f:
            text = f.read()
        if not is_cheat_file(text):
            print(f"make-libretro-cheats.py: {name}: not a cheat file, left out", file=sys.stderr)
            continue
        page = notes_pages(notes_dir, serial).get(name, "")
        have = existing.get(serial, {})
        names = used.setdefault(serial, set(have))
        for index, desc, code in read_retroarch(text):
            lines, unknown = gameshark_lines(code)
            if lines is None:
                left += 1
                continue
            title = section_name(index, desc)
            if have.get(title) == lines:
                twice += 1
                continue
            if title in names:
                base = title + " (GameHacking.org)"
                title, n = base, 2
                while title in names:
                    title = f"{base[:-1]} {n})"
                    n += 1
            names.add(title)
            where = page or "gamehacking.org"
            section = (f"[{title}]\nType = Gameshark\nActivation = EndFrame\n"
                       f"Description = From GameHacking.org ({where}), for the release of this serial.\n")
            if unknown:
                section += f"OptionRange = 0:{min((1 << (4 * unknown)) - 1, 0xFFFFFFFF)}\n"
            section += "\n".join(lines) + "\n"
            per_serial.setdefault(serial, []).append(section)
            added += 1
    return per_serial, added, left, twice


def section_codes(sections):
    """{name: [lines]} of sections in the title's format."""
    out = {}
    for s in sections:
        m = re.match(r"\[(.*)\]\n", s)
        if m:
            out[m.group(1)] = [l for l in s.splitlines() if re.fullmatch(r"[0-9A-F]{8} [0-9A-F?]{4}", l)]
    return out


def write_zip(out, per_serial):
    tmp = out + ".tmp"
    try:
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for serial in sorted(per_serial):
                info = zipfile.ZipInfo(serial + ".cht", FIXED_DATE)
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = 0o644 << 16
                z.writestr(info, "\n".join(per_serial[serial]), compresslevel=9)
        os.replace(tmp, out)
    finally:
        if os.path.exists(tmp):
            os.remove(tmp)


def build(args):
    database, out = args.database, args.out
    by_name, by_title, _ = redump_serials(os.path.join(database, "metadat", "redump", "Sony - PlayStation.dat"))
    folder = os.path.join(database, "cht", "Sony - PlayStation")
    per_serial = {}
    files = matched = 0
    for name in sorted(os.listdir(folder)):
        if not name.lower().endswith(".cht"):
            continue
        files += 1
        stem = name[:-4]
        device = DEVICES.search(stem)
        if device and device.group(1).lower() == "xploder":
            continue
        title_regions = DEVICES.sub("", stem)
        serials = by_name.get(reduce(title_regions))
        how = "by its name"
        if not serials:
            serials = same_regions(by_title.get(reduce(re.sub(r"\s*\(.*$", "", title_regions)), set()), title_regions)
            how = "by its title and region"
        if not serials:
            continue
        with open(os.path.join(folder, name), encoding="utf-8", errors="replace") as f:
            entries = parse_cht(f.read())
        sections = []
        for desc, code in entries:
            lines = convert(desc, code)
            if lines is None:
                continue
            title = re.sub(r"[\[\]\\\r\n]", " ", desc).strip() or "Code"
            sections.append(f"[{title}]\nType = Gameshark\nActivation = EndFrame\n"
                            f"Description = From the libretro database ({stem}), matched to this disc {how}: it may not "
                            f"fit this version of the game.\n" + "\n".join(lines) + "\n")
        if not sections:
            continue
        matched += 1
        for serial in sorted(serials):
            per_serial.setdefault(serial, []).extend(sections)
    summary = ""
    if args.gamehacking:
        existing = {s: section_codes(v) for s, v in per_serial.items()}
        extra, added, left, twice = gamehacking_sections(args.gamehacking, args.gamehacking_notes, existing)
        for serial, sections in extra.items():
            per_serial.setdefault(serial, []).extend(sections)
        summary = (f"; GameHacking.org: {added} entries added for {len(extra)} serials, {twice} the libretro database "
                   f"has already, not GameShark codes: {left} (not added)")
    write_zip(out, per_serial)
    print(f"libretro-cheats.zip: {matched} of {files} cheat files used, {len(per_serial)} serials, "
          f"{os.path.getsize(out) // 1024} KiB{summary}")
    return 0


# ---- --fetch-gamehacking: the title's download (src/gamehacking.h), in Python.

BASE = os.environ.get("SWANSTATION_GAMEHACKING_BASE", "https://gamehacking.org")
PAUSE, TIMEOUT, MOST_BYTES, MOST_PAGES, NOTHING_KEPT = 3.0, 40, 4 << 20, 2, 7 * 24 * 3600
REGIONS = {
    "SLUS": {"usa", "canada", "world"}, "SCUS": {"usa", "canada", "world"}, "PAPX": {"usa", "world"},
    "LSPS": {"usa", "world"}, "SLES": {"europe", "uk", "germany", "france", "italy", "spain", "australia", "world"},
    "SCES": {"europe", "uk", "germany", "france", "italy", "spain", "australia", "world"},
    "SCED": {"europe", "world"}, "SLED": {"europe", "world"}, "SLPS": {"japan", "asia", "world"},
    "SCPS": {"japan", "asia", "world"}, "SLPM": {"japan", "asia", "world"}, "SCPM": {"japan", "asia", "world"},
    "SIPS": {"japan", "world"}, "PCPX": {"japan", "world"}, "SLKA": {"korea", "asia", "world"},
    "SCKA": {"korea", "asia", "world"},
}


class Blocked(Exception):
    pass


def bracketed(name):
    parts = []
    for inside in re.findall(r"\(([^)]*)\)", name):
        parts += [p.strip().lower() for p in inside.split(",") if p.strip()]
    return parts


def revision(name):
    for p in bracketed(name):
        if p.startswith("rev ") or re.fullmatch(r"v\d.*", p):
            return p
    return ""


def search_title(title):
    depth, out = 0, ""
    for c in title:
        if c in "([":
            depth += 1
        elif c in ")]" and depth:
            depth -= 1
        elif not depth:
            out += c
    return re.sub(r"[\s-]+$", "", re.sub(r"\s+", " ", out).strip())


class ListPage(html.parser.HTMLParser):
    """The releases of a list page: (id, title, version, serials, crc)."""

    def __init__(self):
        super().__init__()
        self.rows, self.title, self.row, self.cell, self.cells, self.in_th, self.th = [], "", None, None, [], False, ""
        self.ths = 0

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == "tr":
            self.row, self.cells, self.ths, self.th = {"id": None, "version": ""}, [], 0, ""
        elif tag == "th" and self.row is not None:
            self.in_th, self.ths = True, self.ths + 1
        elif tag == "td" and self.row is not None:
            self.cell = ""
        elif tag == "a" and self.row is not None and self.row["id"] is None:
            m = re.fullmatch(r"/game/(\d+)(?:[\"/?#].*)?", a.get("href", ""))
            if m:
                self.row["id"] = m.group(1)

    def handle_data(self, data):
        if self.in_th:
            self.th += data
        if self.cell is not None:
            self.cell += data

    def handle_endtag(self, tag):
        if tag == "th":
            self.in_th = False
        elif tag == "td" and self.cell is not None:
            self.cells.append(re.sub(r"\s+", " ", self.cell).strip())
            self.cell = None
        elif tag == "tr" and self.row is not None:
            if self.row["id"]:
                rest = " | ".join(self.cells[1:])
                serials = []
                for s in re.findall(r"(?<![A-Za-z0-9])[A-Za-z]{4}[-_ ]?\d{3}\.?\d{2}(?![A-Za-z0-9])", rest):
                    s = serial_form(s)
                    if s and s not in serials:
                        serials.append(s)
                crc = next((c for c in self.cells[1:] if re.fullmatch(r"[0-9A-Fa-f]{8}", c) and not serial_form(c)), "")
                self.rows.append({"id": self.row["id"], "title": self.title, "version": self.cells[0] if self.cells else "",
                                  "serials": serials, "crc": crc})
            elif self.ths == 1 and not self.cells:
                self.title = re.sub(r"\s+", " ", self.th).strip()
            self.row = None


def match(rows, serial, disc_name, titles):
    """The releases that are the disc's, as src/gamehacking.h's match()."""
    rev = revision(disc_name)
    exact = []
    for r in rows:
        if serial in r["serials"] and r["id"] not in [e["id"] for e in exact]:
            exact.append(r)
    if exact:
        told = bool(disc_name) and len({revision(r["version"]) for r in exact}) > 1
        if told:
            exact = [r for r in exact if revision(r["version"]) == rev]
            if not exact:
                return [], f"releases of {serial} differ by revision, and none is this disc's"
        return exact[:MOST_PAGES], "its serial"
    wanted = {reduce(search_title(t)) for t in titles if reduce(search_title(t))}
    regions = REGIONS.get(serial[:4], set())
    candidates, has_serials = [], False
    for r in rows:
        if reduce(r["title"]) not in wanted:
            continue
        if r["serials"]:
            has_serials = True
        elif set(bracketed(r["version"])) & regions and revision(r["version"]) == rev:
            candidates.append(r)
    if has_serials:
        return [], f"the list has the game, but no release of serial {serial}"
    if len(candidates) == 1:
        return candidates, "its exact title and region"
    return [], ("several releases of the title in this region" if candidates else f"no game of serial {serial} in its list")


class GamePage(html.parser.HTMLParser):
    """A game page's export form, as it is on the page."""

    def __init__(self):
        super().__init__()
        self.found, self.in_form, self.action = False, False, ""
        self.system = self.game = ""
        self.formats, self.filenames, self.codes, self.modifiers, self.extra = [], [], [], [], []
        self.select, self.option, self.option_text, self.select_choices = None, None, "", []

    def handle_starttag(self, tag, attrs):
        a = {k: (v or "") for k, v in attrs}
        if tag == "form" and ("exportCodes" in (a.get("id"), a.get("name")) or "exportCodes" in a.get("action", "")):
            self.found, self.in_form, self.action = True, True, a.get("action", "")
        elif tag == "input":
            name, kind = a.get("name", ""), a.get("type", "").lower()
            if name == "codID[]" and re.fullmatch(r"\d{1,12}", a.get("value", "")) and a["value"] not in self.codes:
                self.codes.append(a["value"])
            elif name.startswith("codMods") and (kind not in ("checkbox", "radio") or "checked" in a):
                self.modifiers.append((name, a.get("value", "")))
            elif self.in_form and kind == "hidden" and name:
                if name == "sysID":
                    self.system = a.get("value", "")
                elif name == "gamID":
                    self.game = a.get("value", "")
                elif name not in ("download", "format", "filename", "codID"):
                    self.extra.append((name, a.get("value", "")))
        elif tag == "select":
            self.select, self.select_choices = a.get("name", ""), []
        elif tag == "option" and self.select is not None:
            self.option, self.option_text = (a.get("value"), "selected" in a), ""

    def handle_data(self, data):
        if self.option is not None:
            self.option_text += data

    def handle_endtag(self, tag):
        if tag == "option" and self.option is not None:
            value, selected = self.option
            label = re.sub(r"\s+", " ", self.option_text).strip()
            choice = (label if value is None else value, label)
            if selected:
                self.select_choices.insert(0, choice)
            else:
                self.select_choices.append(choice)
            self.option = None
        elif tag == "select" and self.select is not None:
            if self.in_form and self.select == "format":
                self.formats = self.select_choices
            elif self.in_form and self.select == "filename":
                self.filenames = [v for v, _ in self.select_choices]
            elif self.select.startswith("codMods") and self.select_choices:
                self.modifiers.append((self.select, self.select_choices[0][0]))
            self.select = None
        elif tag == "form":
            self.in_form = False


def blocked(status, server, body):
    head = body[:4096].lower()
    if any(m in head for m in ("<title>just a moment", "<title>attention required", "/cdn-cgi/challenge-platform/",
                               "cf-error-details", "_cf_chl_opt")):
        return True
    return status in (403, 429, 503) and "cloudflare" in server.lower()


class Session:
    last = 0.0

    def __init__(self):
        self.opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()))
        self.opener.addheaders = [("User-Agent", "PSSwanStation's make-libretro-cheats.py (one game's cheats at a time)")]

    def ask(self, url, form=None, referer=None):
        wait = Session.last + PAUSE - time.monotonic()
        if wait > 0:
            time.sleep(wait)
        Session.last = time.monotonic()
        headers = {}
        if referer:
            headers.update({"Referer": referer, "Origin": BASE})
        data = None
        if form is not None:
            data = form.encode()
            headers["Content-Type"] = "application/x-www-form-urlencoded"
        request = urllib.request.Request(url, data=data, headers=headers)
        try:
            with self.opener.open(request, timeout=TIMEOUT) as r:
                status, server, body = r.status, r.headers.get("Server", ""), r.read(MOST_BYTES + 1)
        except urllib.error.HTTPError as e:
            status, server, body = e.code, e.headers.get("Server", ""), e.read(MOST_BYTES + 1)
        if len(body) > MOST_BYTES:
            raise OSError(f"{url}: more than {MOST_BYTES} bytes")
        text = body.decode("utf-8", errors="replace")
        if blocked(status, server, text):
            raise Blocked(f"Cloudflare's browser check (HTTP {status}) instead of the site's page")
        return status, text


def export_body(page, fmt, serial):
    filename = page.filenames[0] if page.filenames else serial
    for f in page.filenames:
        if serial_form(f) == serial:
            filename = f
    fields = [("format", fmt), ("codID", ",".join(page.codes)), ("filename", filename)] + page.extra
    fields += [("sysID", page.system), ("gamID", page.game)] + page.modifiers + [("download", "true")]
    return urllib.parse.urlencode(fields, quote_via=urllib.parse.quote)


def fetch_one(session, serial, names, directory, notes, refresh):
    """What came of one serial, one line."""
    nothing = os.path.join(notes, serial + ".none")
    if not refresh and os.path.exists(nothing) and time.time() - os.path.getmtime(nothing) < NOTHING_KEPT:
        return "nothing there, asked this week"
    disc_name = names[0] if names else ""
    titles = [search_title(n) for n in names]
    searches = []
    for t in titles:
        if t and t.lower() not in [s.lower() for s in searches]:
            searches.append(t)
    if not searches:
        return "no title for it in the Redump list: not asked"
    found, why = [], ""
    for title in searches[:2]:
        status, text = session.ask(BASE + "/system/psx/" + urllib.parse.quote(title, safe=""))
        parser = ListPage()
        parser.feed(text if status == 200 else "")
        found, why = match(parser.rows, serial, disc_name, titles)
        if found:
            break
    if not found:
        with open(nothing, "w") as f:
            f.write(why + "\n")
        return why
    got = []
    for row in found:
        status, text = session.ask(f"{BASE}/game/{row['id']}")
        page = GamePage()
        page.feed(text if status == 200 else "")
        if not page.found:
            return f"game {row['id']}: no export form on its page (HTTP {status})"
        if not page.codes:
            continue
        fmt = next((v for v, l in page.formats if re.search(r"libretro|retroarch", v + " " + l, re.I)), "")
        if not fmt:
            return f"game {row['id']}: its export offers no RetroArch format (it offers: {', '.join(v for v, _ in page.formats) or 'none'})"
        action = page.action if page.action.startswith("/") and "exportCodes" in page.action else "/inc/sub.exportCodes.php"
        status, text = session.ask(BASE + action, export_body(page, fmt, serial), f"{BASE}/game/{row['id']}")
        if status != 200 or not is_cheat_file(text):
            return f"game {row['id']}: its export is not a cheat file (HTTP {status})"
        got.append((row, fmt, text))
    if not got:
        with open(nothing, "w") as f:
            f.write("its page has no codes\n")
        return "its page has no codes"
    note = f"From GameHacking.org, {time.strftime('%Y-%m-%d %H:%M UTC', time.gmtime())}, for {serial}, by make-libretro-cheats.py.\n"
    for n, (row, fmt, text) in enumerate(got):
        name = f"{serial}.gamehacking.cht" if n == 0 else f"{serial}.gamehacking.{n + 1}.cht"
        path = os.path.join(directory, name)
        with open(path + ".tmp", "w", encoding="utf-8") as f:
            f.write(text)
        os.replace(path + ".tmp", path)
        note += (f"file {name}\npage {BASE}/game/{row['id']}\nrelease {row['title']} {row['version']}\n"
                 f"serials {', '.join(row['serials']) or 'none listed'}\ncrc32 {row['crc'] or 'not listed'}\nformat {fmt}\n")
    second = os.path.join(directory, f"{serial}.gamehacking.2.cht")
    if len(got) < 2 and os.path.exists(second):
        os.remove(second)
    with open(os.path.join(notes, serial + ".source.tmp"), "w", encoding="utf-8") as f:
        f.write(note)
    os.replace(os.path.join(notes, serial + ".source.tmp"), os.path.join(notes, serial + ".source"))
    if os.path.exists(nothing):
        os.remove(nothing)
    return f"saved, {sum(len(read_retroarch(t)) for _, _, t in got)} entries"


def fetch(args):
    directory = args.fetch_gamehacking
    notes = args.notes or directory
    os.makedirs(directory, exist_ok=True)
    os.makedirs(notes, exist_ok=True)
    _, _, names = redump_serials(args.redump)
    serials = [serial_form(s) for s in args.serial]
    if args.serials:
        with open(args.serials, encoding="utf-8") as f:
            serials += [serial_form(l.split()[0]) for l in f if l.strip() and not l.startswith("#")]
    if args.update:
        serials += [serial_form(m.group(1)) for m in (re.fullmatch(r"(.+?)\.gamehacking\.cht", n)
                                                     for n in sorted(os.listdir(directory))) if m]
    serials = list(dict.fromkeys(s for s in serials if s))
    if len(serials) > args.max:
        print(f"make-libretro-cheats.py: {len(serials)} serials, the first {args.max} asked (--max)")
        serials = serials[:args.max]
    session, failed = Session(), 0
    for serial in serials:
        try:
            result = fetch_one(session, serial, names.get(serial, []), directory, notes, args.refresh or args.update)
        except Blocked as e:
            print(f"{serial}: {e}; stopped")
            return 1
        except (OSError, urllib.error.URLError) as e:
            result, failed = f"not reached: {e}", failed + 1
        print(f"{serial}: {result}")
    return 1 if failed else 0


def main():
    p = argparse.ArgumentParser(usage=__doc__.split("\n\n")[1])
    p.add_argument("database", nargs="?")
    p.add_argument("out", nargs="?")
    p.add_argument("--gamehacking")
    p.add_argument("--gamehacking-notes")
    p.add_argument("--fetch-gamehacking")
    p.add_argument("--redump")
    p.add_argument("--notes")
    p.add_argument("--serials")
    p.add_argument("--update", action="store_true")
    p.add_argument("--refresh", action="store_true")
    p.add_argument("--max", type=int, default=50)
    p.add_argument("serial", nargs="*", default=[])
    if "--fetch-gamehacking" in sys.argv:
        args = p.parse_args(sys.argv[1:])
        # (Serials come as positionals: database/out are not used in this mode.)
        args.serial = [a for a in (args.database, args.out) if a] + args.serial
        if not args.redump:
            p.error("--fetch-gamehacking needs --redump")
        return fetch(args)
    args = p.parse_args(sys.argv[1:])
    if not args.database or not args.out or args.serial:
        print(__doc__, file=sys.stderr)
        return 2
    return build(args)


if __name__ == "__main__":
    sys.exit(main())
