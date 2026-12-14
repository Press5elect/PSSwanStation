// PSSwanStation: the PC's test of what is read of GameHacking.org's pages and
// what is sent to it (src/gamehacking.h), with pages written as the site's are.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gamehacking.h"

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

int main()
{
	// Serials.
	same(normalSerial("SLUS-00594"), "SLUS-00594", "a serial as it is");
	same(normalSerial(" slus_005.94 "), "SLUS-00594", "a serial as a disc's file names it");
	same(normalSerial("SCES00344"), "SCES-00344", "a serial without a dash");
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
	check(searchUrl("A b").size() > 0 && searchUrl("A b").find("/system/psx/A%20b") != std::string::npos,
			"the PlayStation list is asked");

	// The list.
	const std::string list =
			"<table><tr><th class=\"active\" colspan=\"8\">Game Title</th></tr>"
			"<tr><td><a href=\"/game/88803\">(NTSC-U)</a></td><td>SLUS-00594</td><td>12 codes</td></tr>"
			"<tr><td><a href=\"/game/88804\">(PAL)</a></td><td>SLES-00123</td></tr>"
			"<tr><td><a href=\"/game/88805?x=SLUS-00594\">(other)</a></td><td>SLUS-00777</td></tr>"
			"<tr><td><a href=\"/game/88806\">(again)</a></td><td>SLUS_005.94</td></tr>"
			"<tr><td><a href=\"/game/88807\">(third)</a></td><td>SLUS-00594</td></tr>"
			"<tr><td><a href=\"/gameX/1\">not a game</a></td></tr></table>";
	const std::vector<Row> rows = parseRows(list);
	check(rows.size() == 5, "the list's rows with a game page");
	check(!rows.empty() && rows[0].id == "88803" && rows[0].label == "(NTSC-U)", "a row's page and label");
	check(rows.size() > 2 && rows[2].serials.size() == 1 && rows[2].serials[0] == "SLUS-00777",
			"a serial in an address is not the row's");
	{
		const std::vector<std::string> p = pagesFor(rows, "slus-00594");
		check(p.size() == 2 && p[0] == "88803" && p[1] == "88806", "the pages of this very serial, at most two");
		check(pagesFor(rows, "SLUS-00999").empty(), "no page for a serial not there");
		check(pagesFor(rows, "nonsense").empty(), "no page for what is not a serial");
	}

	// The game page.
	const std::string page =
			"<form action=\"/inc/sub.exportCodes.php\" method=\"post\">"
			"<input type=\"hidden\" name=\"sysID\" value=\"7\" />"
			"<input type=\"checkbox\" value=\"455501\" name=\"codID[]\">"
			"<input type=\"checkbox\" name=\"codID[]\" value=\"455502\" />"
			"<input type=\"checkbox\" value=\"455501\" name=\"codID[]\">"
			"<input type=\"checkbox\" value=\"x1\" name=\"codID[]\"></form>";
	{
		const std::vector<std::string> ids = codeIds(page);
		check(ids.size() == 2 && ids[0] == "455501" && ids[1] == "455502", "the code ids, once each, digits only");
	}
	same(systemId(page), "7", "the system's id from the export form");
	same(systemId("<input name=\"gamID\" value=\"1\">"), "", "no system id where the form has none");
	same(exportForm({ "1", "2" }, "SLUS-00594", "7", "88803"),
			"format=libretro&codID=1%2C2&filename=SLUS-00594&sysID=7&gamID=88803&download=true", "the export's form");

	// Cloudflare.
	check(blocked(403, "", "<html><head><title>Attention Required! | Cloudflare</title>"), "Cloudflare's block page");
	check(blocked(503, "", "<title>Just a moment...</title>"), "Cloudflare's browser check");
	check(blocked(429, "cloudflare", ""), "Cloudflare's own refusal by its server's name");
	check(!blocked(200, "cloudflare", "<html>the list</html>"), "the site's own page through Cloudflare");
	check(!blocked(404, "nginx", "not found"), "another server's error");

	// The export, as RetroArch's cheat file.
	const std::string exported =
			"cheats = 7\n\n"
			"cheat0_desc = \"Infinite Health\"\ncheat0_code = \"800A1234+0063\"\ncheat0_enable = false\n\n"
			"cheat1_desc = \"Max Money [Bank\\\\Main]\"\ncheat1_code = \"800b0000+ffff+800B0002+00ff\"\ncheat1_enable = false\n"
			"cheat2_desc = \"One part\"\ncheat2_code = \"800C0000 0001\"\n"
			"cheat3_desc = \"Pick a level\"\ncheat3_code = \"800D0000+00??\"\n"
			"cheat4_desc = \"Encrypted\"\ncheat4_code = \"$1234ABCD\"\n"
			"cheat5_desc = \"Joined\"\ncheat5_code = \"800E00000002\"\n"
			"cheat6_desc = \"\"\ncheat6_code = \"800F0000:0003\"\n";
	{
		const auto entries = parseRetroArch(exported);
		check(entries.size() == 7 && entries[0].first == "Infinite Health" && entries[0].second == "800A1234+0063",
				"RetroArch's pairs, in order");
		const std::vector<std::string> two = codeLines("800b0000+ffff+800B0002+00ff");
		check(two.size() == 2 && two[0] == "800B0000 FFFF" && two[1] == "800B0002 00FF", "address and value, upper case");
		check(codeLines("800D0000+00??").empty(), "a value to fill in left out");
		check(codeLines("$1234ABCD").empty(), "an encrypted code left out");
		check(codeLines("800A1234+006").empty(), "a short value left out");
		check(codeLines("800C0000 0001").size() == 1, "one part with a space");

		unsigned kept = 0, left = 0;
		const std::string cheats = toCheats(exported, "88803", kept, left);
		check(kept == 5 && left == 2, "five codes kept, two left out");
		check(cheats.find("[Infinite Health]\nType = Gameshark\nActivation = EndFrame\n") == 0, "a section in the title's format");
		check(cheats.find("800A1234 0063\n") != std::string::npos, "its code line");
		check(cheats.find("[Max Money  Bank  Main ]") != std::string::npos || cheats.find("[Max Money  Bank") != std::string::npos,
				"brackets and backslashes kept out of a section's name");
		check(cheats.find("[Code]") != std::string::npos, "a code without a name is \"Code\"");
		check(cheats.find("gamehacking.org/game/88803") != std::string::npos, "where it came from");
		check(cheats.find("Pick a level") == std::string::npos && cheats.find("Encrypted") == std::string::npos,
				"what was left out is not written");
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
