// PSSwanStation: the PC's test of what is read of GameHacking.org's pages and
// what is sent to it (src/gamehacking.h), and of how a RetroArch cheat file is
// read for the title's engine (src/retroarch_cht.h). The pages are written as
// the site's are: the list and the export form as browsers save them (a
// heading row for each game; Version, Serial, Size, CRC32, Number of Codes;
// the #exportCodes form with its format and filename selects and hidden
// sysID, gamID and download). Names are made up.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gamehacking.h"
#include "retroarch_cht.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace fe::gamehacking;

static int failures = 0, checks = 0;

static void check(bool ok, const char *what)
{
	checks++;
	if (!ok)
	{
		failures++;
		printf("FAIL  %s\n", what);
	}
}

static void same(const std::string& got, const std::string& want, const char *what)
{
	checks++;
	if (got != want)
	{
		failures++;
		printf("FAIL  %s: got \"%s\", wanted \"%s\"\n", what, got.c_str(), want.c_str());
	}
}

static std::string ids(const Match& m)
{
	std::string out;
	for (const Row& r : m.rows)
		out += (out.empty() ? "" : ",") + r.id;
	return out;
}

int main()
{
	// Serials.
	same(normalSerial("SLUS-00594"), "SLUS-00594", "a serial as it is");
	same(normalSerial(" slus_005.94 "), "SLUS-00594", "a serial as a disc's file names it");
	same(normalSerial("SCES00344"), "SCES-00344", "a serial without a dash");
	same(normalSerial("SLUS 00594"), "SLUS-00594", "a serial with a space");
	same(normalSerial("SLUS-0059"), "", "four digits are not a serial");
	same(normalSerial("SLUS-005941"), "", "six digits are not a serial");
	same(normalSerial("XSLUS-00594"), "", "five letters are not a serial");
	{
		const std::vector<std::string> s = serialsIn("SLUS-00594 / SLUS_005.95, SLUS-00594GH, ASLUS-00596");
		check(s.size() == 2 && s[0] == "SLUS-00594" && s[1] == "SLUS-00595", "the serials of a row, once each, whole words only");
	}

	// The titles asked for.
	same(searchTitle("Game Title (USA) [Greatest Hits]"), "Game Title", "brackets left out");
	same(searchTitle("  Two   Spaces  - "), "Two Spaces", "spaces made single, a trailing dash dropped");
	{
		const std::vector<std::string> s = searches({ "Game: The Sequel (USA)", "game: the sequel", "Other - Part" });
		check(s.size() == 2 && s[0] == "Game: The Sequel" && s[1] == "Other - Part", "each title once, at most two");
		const std::vector<std::string> cut = searches({ "Game: The Sequel (USA)" });
		check(cut.size() == 2 && cut[1] == "Game", "the part before a subtitle tried next");
	}
	same(encode("A b/c&d"), "A%20b%2Fc%26d", "an address's part percent-encoded");
	check(searchUrl("A b").find("/system/psx/A%20b") != std::string::npos, "the PlayStation list (psx) is asked");

	// The list, as browsers save it.
	const std::string list =
			"<table><thead><tr><th>Version</th><th class=\"text-center\">Serial</th><th class=\"text-center\">Size</th>"
			"<th class=\"text-center\">CRC32</th><th class=\"text-center\">Number of Codes</th></tr></thead><tbody>"
			"<tr><th class=\"active\" colspan=\"8\">Game Title </th></tr>\n"
			"<tr>\n\t<td><a href=\"/game/88803\">(USA)</a></td>\n\t<td class=\"text-center\">SLUS-00594</td>\n"
			"\t<td class=\"text-center\">512M</td>\n\t<td class=\"text-center\">1A2B3C4D</td>\n\t<td class=\"text-center\">12</td>\n</tr>"
			"<tr><td><a href=\"/game/88805\">(USA) (Rev 1)</a></td><td>SLUS_005.94</td><td>512M</td><td>5E6F7A8B</td><td>3</td></tr>"
			"<tr><td><a href=\"/game/88804\">(Europe) (En,Fr,De)</a></td><td>SLES-00123</td><td>512M</td><td>9C0D1E2F</td><td>2</td></tr>"
			"<tr><td><a href=\"/game/88806?x=SLUS-00594\">(Japan)</a></td><td>SLPS-00777</td><td></td><td></td><td>1</td></tr>"
			"<tr><th class=\"active\" colspan=\"8\">Plain Title &amp; More</th></tr>"
			"<tr><td><a href=\"/game/88810\">(USA)</a></td><td></td><td>512M</td><td>44556677</td><td>1</td></tr>"
			"<tr><td><a href=\"/game/88811\">(Japan)</a></td><td></td><td>512M</td><td>8899AABB</td><td>1</td></tr>"
			"<tr><th class=\"active\" colspan=\"8\">Twin Title</th></tr>"
			"<tr><td><a href=\"/game/88812\">(USA)</a></td><td></td><td></td><td></td><td>1</td></tr>"
			"<tr><td><a href=\"/game/88813\">(USA) (Alt)</a></td><td></td><td></td><td></td><td>1</td></tr>"
			"<tr><td><a href=\"/gameX/1\">not a game</a></td></tr></tbody></table>";
	const std::vector<Row> rows = parseRows(list);
	check(rows.size() == 8, "every release with a game page, the headings not");
	check(!rows.empty() && rows[0].id == "88803" && rows[0].version == "(USA)" && rows[0].title == "Game Title",
			"a release's page, version and its game's title");
	check(!rows.empty() && rows[0].crc == "1A2B3C4D" && rows[0].codes == 12, "its CRC32 and number of codes");
	check(rows.size() > 1 && rows[1].serials.size() == 1 && rows[1].serials[0] == "SLUS-00594",
			"a serial as the site may write it (SLUS_005.94)");
	check(rows.size() > 3 && rows[3].serials.size() == 1 && rows[3].serials[0] == "SLPS-00777" && rows[3].crc.empty(),
			"a serial in an address is not the row's; no CRC32 where none is given");
	check(rows.size() > 4 && rows[4].title == "Plain Title & More" && rows[4].serials.empty(), "a title's entities read");

	// Which releases are the disc's.
	same(ids(match(rows, "SLUS-00594", "Game Title (USA)", { "Game Title" })), "88803",
			"the exact serial, the first release when the disc names no revision");
	same(ids(match(rows, "slus_005.94", "Game Title (USA) (Rev 1)", { "Game Title" })), "88805",
			"the exact serial and the disc's revision");
	same(ids(match(rows, "SLUS-00594", "Game Title (USA) (Rev 2)", { "Game Title" })), "",
			"no release of the disc's revision: none, not another revision's codes");
	check(match(rows, "SLUS-00594", "Game Title (USA) (Rev 2)", {}).why.find("revision") != std::string::npos,
			"which says so");
	same(ids(match(rows, "SLUS-00594", "", { "Game Title" })), "88803,88805",
			"no Redump name to tell revisions apart: the serial's releases, at most two");
	same(ids(match(rows, "SLES-00123", "Game Title (Europe)", { "Game Title" })), "88804", "another region's serial, its own");
	same(ids(match(rows, "SLUS-00999", "Game Title (USA)", { "Game Title" })), "",
			"a serial the game's releases do not have: none, even though the title is there");
	check(match(rows, "SLUS-00999", "", { "Game Title" }).why.find("no release of serial") != std::string::npos,
			"which says the list has the game but not the serial");
	same(ids(match(rows, "SLUS-01000", "Plain Title & More (USA)", { "Plain Title & More" })), "88810",
			"no serial listed for the game: the exact title, the release of the disc's region");
	same(ids(match(rows, "SLPS-01000", "", { "Plain Title & More" })), "88811", "the Japanese release for a Japanese serial");
	same(ids(match(rows, "SCES-01000", "", { "Plain Title & More" })), "", "no release of the disc's region: none");
	same(ids(match(rows, "SLUS-01001", "", { "Plain Title" })), "", "a title only like the game's is not it");
	{
		const Match twin = match(rows, "SLUS-01001", "", { "Twin Title" });
		check(twin.rows.empty() && twin.why.find("several releases") != std::string::npos,
				"two releases of the title in the region and no serial: ambiguous, none");
	}
	check(match(rows, "nonsense", "", { "Game Title" }).rows.empty(), "not a serial: none");

	// A game page's export form, as browsers save it.
	const std::string page =
			"<form id=\"siteSearch\" method=\"get\" action=\"/search.php\"><input type=\"hidden\" name=\"unrelated\" value=\"x\"/></form>"
			"<input id=\"code455501\" type=\"checkbox\" value=\"455501\" name=\"codID[]\" autocomplete=\"off\"/>"
			"<input type=\"checkbox\" name=\"codID[]\" value=\"455502\" />"
			"<input type=\"checkbox\" value=\"455501\" name=\"codID[]\">"
			"<input type=\"checkbox\" value=\"x1\" name=\"codID[]\">"
			"<select name=\"codMods[455502][0]\"><option value=\"1\">One</option><option value=\"5\" selected>Five</option></select>"
			"<input type=\"checkbox\" name=\"codMods[455501][1]\" value=\"9\">"
			"<input type=\"checkbox\" name=\"codMods[455501][2]\" value=\"7\" checked>"
			"<form id=\"exportCodes\" name=\"exportCodes\" method=\"post\" action=\"/inc/sub.exportCodes.php\">"
			"<select id=\"format\" class=\"form-control chosen-select\" name=\"format\">"
			"<option value=\"Gecko\">Gecko  (.gct)</option><option value=\"Libretro\">Libretro  (.cht)</option>"
			"<option value=\"Text\">Plain Text  (.txt)</option></select>"
			"<input id=\"codID\" name=\"codID\" type=\"radio\" value=\"\" checked=\"checked\"/>"
			"<select id=\"filename\" class=\"form-control chosen-select\" name=\"filename\">"
			"<option value=\"Game Title&#39;s (USA)\">Game Title&#39;s (USA)</option><option value=\"SLUS-00594\">SLUS-00594</option></select>"
			"<input type=\"hidden\" name=\"sysID\" value=\"77\"/>"
			"<input type=\"hidden\" name=\"gamID\" value=\"88803\"/>"
			"<input id=\"dlDownload\" type=\"hidden\" name=\"download\" value=\"true\"/></form>";
	{
		ExportForm form;
		check(parseExportForm(page, form), "the export form found, not the search's");
		same(form.system, "77", "its sysID, as the page has it");
		same(form.game, "88803", "its gamID");
		check(form.codes.size() == 2 && form.codes[0] == "455501" && form.codes[1] == "455502", "the code ids, once each, digits only");
		check(form.formats.size() == 3 && form.formats[1].first == "Libretro", "the formats the page offers");
		same(retroArchFormat(form), "Libretro", "RetroArch's format, as the page names it");
		check(form.filenames.size() == 2 && form.filenames[0] == "Game Title's (USA)", "the filename choices, entities read");
		check(form.modifiers.size() == 2 && form.modifiers[0].first == "codMods[455501][2]" && form.modifiers[0].second == "7"
						&& form.modifiers[1].second == "5",
				"the modifiers' chosen values (a checked box, a select's selected option), an unchecked box not");
		same(exportUrl(form), base() + "/inc/sub.exportCodes.php", "sent where the form says");
		same(exportBody(form, retroArchFormat(form), "slus-00594"),
				"format=Libretro&codID=455501%2C455502&filename=SLUS-00594&sysID=77&gamID=88803"
				"&codMods%5B455501%5D%5B2%5D=7&codMods%5B455502%5D%5B0%5D=5&download=true",
				"the export as the page's script sends it");
		ExportForm other;
		parseExportForm("<form id=\"exportCodes\" action=\"/inc/sub.exportCodes.php\"><select name=\"format\">"
				"<option value=\"Gecko\">Gecko</option><option>Text</option></select></form>", other);
		same(retroArchFormat(other), "", "a page without RetroArch's format: none, not a guess");
		same(formatsOffered(other), "Gecko, Text", "the formats it offers, for the message");
		check(!parseExportForm("<form action=\"/search.php\"></form>", other), "a page without the export form");
	}

	// Cloudflare.
	check(blocked(403, "", "<html><head><title>Attention Required! | Cloudflare</title>"), "Cloudflare's block page");
	check(blocked(503, "", "<title>Just a moment...</title>"), "Cloudflare's browser check");
	check(blocked(429, "cloudflare", ""), "Cloudflare's own refusal by its server's name");
	check(!blocked(200, "cloudflare", "<html>the list</html>"), "the site's own page through Cloudflare");
	check(!blocked(404, "nginx", "not found"), "another server's error");

	// The export, a RetroArch cheat file, read for the title's engine.
	const std::string exported =
			"cheats = 8\n\n"
			"cheat0_desc = \"Infinite Health\"\ncheat0_code = \"800A1234+0063\"\ncheat0_enable = false\n\n"
			"cheat1_desc = \"Max Money [Bank\\\\Main]\"\ncheat1_code = \"800b0000+ffff+800B0002+00ff\"\ncheat1_enable = true\n"
			"cheat2_desc = \"One part\"\ncheat2_code = \"800C0000 0001\"\n"
			"cheat3_desc = \"Pick a level\"\ncheat3_code = \"800D0000+00??\"\n"
			"cheat4_desc = \"Encrypted\"\ncheat4_code = \"$1234ABCD\"\n"
			"cheat5_desc = \"Joined\"\ncheat5_code = \"800E00000002\"\n"
			"cheat7_desc = \"Out of order\"\ncheat7_code = \"800F0000:0003\"\n"
			"cheat6_desc = \"\"\ncheat6_code = \"D0010000 1234 80010002 0001\"\n"
			"cheat8_desc = \"No code\"\n"
			"cheat9_desc = \"Quoted \\\"name\\\"\"\ncheat9_code = \"??0A0000+0001\"\n";
	{
		using namespace fe::retroarch;
		const std::vector<Entry> e = read(exported);
		check(e.size() == 9, "every entry with a code, the one without left out");
		check(e.size() == 9 && e[0].desc == "Infinite Health" && e[0].lines.size() == 1 && e[0].lines[0] == "800A1234 0063",
				"an entry and its line");
		check(e.size() > 1 && e[1].lines.size() == 2 && e[1].lines[0] == "800B0000 FFFF" && e[1].lines[1] == "800B0002 00FF",
				"a code of several lines, upper case");
		check(e.size() > 1 && e[1].enable && !e[0].enable, "cheatN_enable read");
		check(e.size() > 3 && e[3].lines.size() == 1 && e[3].lines[0] == "800D0000 00??" && e[3].unknownDigits == 2,
				"a value to fill in kept, with how many digits it has");
		check(e.size() > 4 && e[4].lines.empty() && e[4].code == "$1234ABCD", "an encrypted code kept as written, not lines");
		check(e.size() > 5 && e[5].lines.size() == 1 && e[5].lines[0] == "800E0000 0002", "address and value as one word");
		check(e.size() > 7 && e[6].index == 6 && e[6].lines.size() == 2 && e[7].index == 7 && e[7].lines[0] == "800F0000 0003",
				"entries in the order of their numbers; space-separated pairs; a colon between");
		check(e.size() > 8 && e[8].desc == "Quoted \"name\"" && e[8].lines.empty(), "quotes read; a '?' in a code's type is not a value");
		same(sectionName(e[1]), "Max Money  Bank Main", "\\\\ read as one backslash; brackets and backslashes kept out of a section's name");
		same(sectionName(e[6]), "Code 7", "a code without a name");
		check(isCheatFile(exported), "a cheat file");
		check(!isCheatFile("<!DOCTYPE html><html><body>cheat0_code = \"800A1234+0063\"</body></html>"), "an error page is not");
		check(!isCheatFile("cheats = 0\n"), "an empty export is not");
		check(!isCheatFile(""), "nothing is not");
		check(gameSharkLines("800A1234+006").empty(), "a short value is not a code line");
	}

	// Cookies.
	{
		std::vector<std::pair<std::string, std::string>> jar;
		keepCookies({ { "set-cookie", "sid=abc; Path=/; HttpOnly" }, { "server", "x" }, { "set-cookie", "theme=dark" } }, jar);
		keepCookies({ { "set-cookie", "sid=def; Secure" }, { "set-cookie", "=bad" }, { "set-cookie", "novalue" } }, jar);
		same(cookieHeader(jar), "sid=def; theme=dark", "cookies kept, a new value replacing the old");
	}

	printf("gamehacking logic: %d checks, %d failed\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
