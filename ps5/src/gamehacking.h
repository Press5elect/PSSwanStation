/*
	PSSwanStation - cheats from GameHacking.org, for one game: what is read of
	its pages and what is sent to it (gamehacking.cpp asks).

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	From Crux2 (ps5/frontend/ps5_gamehacking_logic.h, "Crux2 by Press5elect",
	GPL-3.0-or-later), for the PlayStation's list instead of the PS2's.

	GameHacking.org keeps the codes of the old cheat devices. It has no API:
	for one game, when its player asks (never for all games at once), the
	title

	  1. asks the PlayStation list for the game's title
	     (gamehacking.org/system/psx/<title>; "psx" is the site's name of the
	     PlayStation, as ManicEMU's and luax's GameHacking.org pages use it):
	     a heading row for each game, a row for each release (its game page,
	     serial, CRC32, number of codes);
	  2. keeps the releases that are the disc's (match(): the serial first);
	  3. reads that game page's export form as the page has it: its hidden
	     sysID and gamID, the formats it offers, the filename choices, and the
	     ids of the page's codes (the checkboxes "codID[]") with the values
	     their modifiers have ("codMods...");
	  4. sends that form (/inc/sub.exportCodes.php) with the format the page
	     offers for RetroArch ("libretro"), as the page's own Export does,

	and keeps the RetroArch cheat file the site writes as it is
	(retroarch_cht.h reads it for the title's engine). Crux2 writes the PS2's
	sysID and format into its form; here nothing of the form is assumed: what
	the page does not offer is said, not guessed.

	A few seconds between requests: this is someone's server. The site is
	behind Cloudflare, which can answer a program with a browser check
	instead of the page: that is told apart (blocked()) and said plainly.

	Nothing of the console here: ps5/tests/gamehacking runs it on a PC.
*/
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fe::gamehacking
{
// The site; on a PC, SWANSTATION_GAMEHACKING_BASE (the tests' stand-in) instead.
inline std::string base()
{
#if defined(SWANSTATION_HOST)
	if (const char *other = std::getenv("SWANSTATION_GAMEHACKING_BASE"); other != nullptr && *other != 0)
		return other;
#endif
	return "https://gamehacking.org";
}
inline constexpr unsigned MostPages = 2;	// game pages read (and exports asked) for one game
inline constexpr unsigned MostSearches = 2;	// spellings of the title asked for

namespace detail
{
inline bool isDigit(char c) { return c >= '0' && c <= '9'; }
inline bool isHex(char c) { return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
inline char up(char c) { return (char)std::toupper((unsigned char)c); }

inline std::string lower(std::string_view s)
{
	std::string out(s);
	for (char& c : out)
		c = (char)std::tolower((unsigned char)c);
	return out;
}

inline std::string trim(std::string_view s)
{
	while (!s.empty() && std::isspace((unsigned char)s.front()))
		s.remove_prefix(1);
	while (!s.empty() && std::isspace((unsigned char)s.back()))
		s.remove_suffix(1);
	return std::string(s);
}

// A serial at `at` ("SLUS-00594", "SLUS_005.94", "slus00594"): its length, 0
// when none is there; `out` gets it as "SLUS-00594".
inline size_t serialAt(std::string_view s, size_t at, std::string *out)
{
	size_t i = at;
	std::string letters;
	while (i < s.size() && letters.size() < 4 && std::isalpha((unsigned char)s[i]))
		letters.push_back(up(s[i++]));
	if (letters.size() != 4 || (i < s.size() && std::isalpha((unsigned char)s[i])))
		return 0;
	if (i < s.size() && (s[i] == '-' || s[i] == '_' || s[i] == ' '))
		i++;
	std::string digits;
	while (i < s.size() && digits.size() < 5)
	{
		if (isDigit(s[i]))
			digits.push_back(s[i++]);
		else if (s[i] == '.' && digits.size() == 3)
			i++;
		else
			break;
	}
	// (Not one followed by more of a word: "SLUS-00594GH" is another entry's.)
	if (digits.size() != 5 || (i < s.size() && std::isalnum((unsigned char)s[i])))
		return 0;
	*out = letters + "-" + digits;
	return i - at;
}
}

// "SLUS-00594" of "slus_005.94" and the like; empty when it is not a serial.
inline std::string normalSerial(std::string_view s)
{
	const std::string t = detail::trim(s);
	std::string out;
	return !t.empty() && detail::serialAt(t, 0, &out) == t.size() ? out : std::string();
}

// Every serial written in a piece of text, in order, once each.
inline std::vector<std::string> serialsIn(std::string_view text)
{
	std::vector<std::string> out;
	for (size_t i = 0; i < text.size(); i++)
	{
		if (!std::isalpha((unsigned char)text[i]) || (i > 0 && std::isalnum((unsigned char)text[i - 1])))
			continue;
		std::string serial;
		if (const size_t n = detail::serialAt(text, i, &serial); n > 0)
		{
			if (std::find(out.begin(), out.end(), serial) == out.end())
				out.push_back(serial);
			i += n - 1;
		}
	}
	return out;
}

// The title as the search is asked it: without what is in brackets ("(USA)",
// "[Greatest Hits]"), spaces made single; empty when nothing is left.
inline std::string searchTitle(std::string_view title)
{
	std::string out;
	int depth = 0;
	for (char c : title)
	{
		if (c == '(' || c == '[')
			depth++;
		else if ((c == ')' || c == ']') && depth > 0)
			depth--;
		else if (depth == 0)
			out.push_back(std::isspace((unsigned char)c) ? ' ' : c);
	}
	std::string single;
	for (char c : out)
	{
		if (c == ' ' && (single.empty() || single.back() == ' '))
			continue;
		single.push_back(c);
	}
	while (!single.empty() && (single.back() == ' ' || single.back() == '-'))
		single.pop_back();
	return single;
}

// The spellings to search for, best first, at most MostSearches: each title
// given, then the part before a subtitle (": ", " - ").
inline std::vector<std::string> searches(const std::vector<std::string>& titles)
{
	std::vector<std::string> out;
	const auto add = [&out](const std::string& t) {
		if (t.size() >= 2 && std::none_of(out.begin(), out.end(),
				[&](const std::string& o) { return detail::lower(o) == detail::lower(t); }))
			out.push_back(t);
	};
	for (const std::string& t : titles)
		add(searchTitle(t));
	for (const std::string& t : titles)
	{
		const std::string s = searchTitle(t);
		for (const char *cut : { ": ", " - " })
			if (const size_t at = s.find(cut); at != std::string::npos && at >= 3)
				add(s.substr(0, at));
	}
	if (out.size() > MostSearches)
		out.resize(MostSearches);
	return out;
}

// An address's part, percent-encoded (letters, digits and -._~ as they are).
inline std::string encode(std::string_view s)
{
	static const char *const hex = "0123456789ABCDEF";
	std::string out;
	for (unsigned char c : s)
	{
		if (std::isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~')
			out.push_back((char)c);
		else
		{
			out.push_back('%');
			out.push_back(hex[c >> 4]);
			out.push_back(hex[c & 15]);
		}
	}
	return out;
}

inline std::string searchUrl(std::string_view title) { return base() + "/system/psx/" + encode(title); }
inline std::string gameUrl(std::string_view id) { return base() + "/game/" + std::string(id); }

namespace detail
{
// "&#39;", "&amp;", "&quot;", "&lt;", "&gt;", "&nbsp;" as what they stand for.
inline std::string entities(std::string_view s)
{
	std::string out;
	for (size_t i = 0; i < s.size(); i++)
	{
		if (s[i] != '&')
		{
			out.push_back(s[i]);
			continue;
		}
		const size_t semi = s.find(';', i);
		if (semi == std::string_view::npos || semi - i > 8)
		{
			out.push_back('&');
			continue;
		}
		const std::string_view name = s.substr(i + 1, semi - i - 1);
		std::string got;
		if (name == "amp")
			got = "&";
		else if (name == "quot")
			got = "\"";
		else if (name == "apos")
			got = "'";
		else if (name == "lt")
			got = "<";
		else if (name == "gt")
			got = ">";
		else if (name == "nbsp")
			got = " ";
		else if (name.size() >= 2 && name[0] == '#')
		{
			const bool hex = name[1] == 'x' || name[1] == 'X';
			const unsigned long c = std::strtoul(std::string(name.substr(hex ? 2 : 1)).c_str(), nullptr, hex ? 16 : 10);
			if (c > 0 && c < 0x80)
				got = std::string(1, (char)c);
		}
		if (got.empty())
		{
			out.push_back('&');
			continue;
		}
		out += got;
		i = semi;
	}
	return out;
}

// What is not in a tag, entities read, spaces made single.
inline std::string text(std::string_view html)
{
	std::string out;
	bool inTag = false;
	for (char c : html)
	{
		if (c == '<')
			inTag = true, out.push_back(' ');
		else if (c == '>')
			inTag = false;
		else if (!inTag)
			out.push_back(std::isspace((unsigned char)c) ? ' ' : c);
	}
	out = entities(out);
	std::string single;
	for (char c : out)
		if (!(c == ' ' && (single.empty() || single.back() == ' ')))
			single.push_back(c);
	return trim(single);
}

// The attribute's value in one tag ("<input name="sysID" value="13"/>"), its
// entities read; empty when the tag has none.
inline std::string attribute(std::string_view tag, std::string_view name)
{
	const std::string low = lower(tag);
	const std::string want = lower(name);
	size_t at = 0;
	while ((at = low.find(want, at)) != std::string::npos)
	{
		const bool startsWord = at > 0 && (std::isspace((unsigned char)low[at - 1]));
		size_t i = at + want.size();
		at = i;
		if (!startsWord)
			continue;
		while (i < low.size() && std::isspace((unsigned char)low[i]))
			i++;
		if (i >= low.size() || low[i] != '=')
			continue;
		i++;
		while (i < low.size() && std::isspace((unsigned char)low[i]))
			i++;
		if (i >= low.size())
			return std::string();
		const char quote = tag[i];
		if (quote == '"' || quote == '\'')
		{
			const size_t end = tag.find(quote, i + 1);
			return end == std::string_view::npos ? std::string() : entities(tag.substr(i + 1, end - i - 1));
		}
		size_t end = i;
		while (end < tag.size() && !std::isspace((unsigned char)tag[end]) && tag[end] != '>' && tag[end] != '/')
			end++;
		return entities(tag.substr(i, end - i));
	}
	return std::string();
}

// Each tag of a kind ("<input", "<option") in a piece of HTML, as "<...>".
inline std::vector<std::string_view> tags(std::string_view html, std::string_view kind)
{
	std::vector<std::string_view> out;
	const std::string low = lower(html);
	const std::string want = lower(kind);
	size_t at = 0;
	while ((at = low.find(want, at)) != std::string::npos)
	{
		const size_t after = at + want.size();
		if (after < low.size() && !std::isspace((unsigned char)low[after]) && low[after] != '>' && low[after] != '/')
		{
			at = after;
			continue;
		}
		const size_t end = html.find('>', at);
		if (end == std::string_view::npos)
			break;
		out.push_back(html.substr(at, end - at + 1));
		at = end + 1;
	}
	return out;
}

inline bool allDigits(std::string_view s)
{
	return !s.empty() && s.size() <= 12 && std::all_of(s.begin(), s.end(), isDigit);
}

// The regions a serial's prefix is sold in, as the list's version labels
// name them ("(USA)", "(Europe)", "(Japan)"); empty for a prefix not known.
inline std::vector<std::string> regionsOf(std::string_view serial)
{
	const std::string p = std::string(serial.substr(0, 4));
	if (p == "SLUS" || p == "SCUS" || p == "PAPX" || p == "LSPS")
		return { "usa", "canada", "world" };
	if (p == "SLES" || p == "SCES" || p == "SCED" || p == "SLED")
		return { "europe", "uk", "germany", "france", "italy", "spain", "australia", "netherlands", "sweden", "world" };
	if (p == "SLPS" || p == "SCPS" || p == "SLPM" || p == "SCPM" || p == "SIPS" || p == "PCPX" || p == "SCZS")
		return { "japan", "asia", "world" };
	if (p == "SLKA" || p == "SCKA")
		return { "korea", "asia", "world" };
	return {};
}

// The bracketed parts of a name ("(USA) (Rev 1)" -> "usa", "rev 1"), each
// lower case; "(En,Fr,De)" parts split at their commas.
inline std::vector<std::string> bracketed(std::string_view name)
{
	std::vector<std::string> out;
	size_t at = 0;
	while ((at = name.find('(', at)) != std::string_view::npos)
	{
		const size_t end = name.find(')', at);
		if (end == std::string_view::npos)
			break;
		const std::string inside = lower(name.substr(at + 1, end - at - 1));
		size_t from = 0;
		for (;;)
		{
			const size_t comma = inside.find(',', from);
			const std::string part = trim(std::string_view(inside).substr(from, comma == std::string::npos ? std::string::npos : comma - from));
			if (!part.empty())
				out.push_back(part);
			if (comma == std::string::npos)
				break;
			from = comma + 1;
		}
		at = end + 1;
	}
	return out;
}

// A release's revision in a name: "(Rev 1)", "(v1.1)"; "" for the first.
inline std::string revisionOf(std::string_view name)
{
	for (const std::string& part : bracketed(name))
		if (part.compare(0, 4, "rev ") == 0 || (part.size() >= 2 && part[0] == 'v' && isDigit(part[1])))
			return part;
	return std::string();
}

// A title made comparable: letters and digits only, lower case.
inline std::string comparable(std::string_view title)
{
	std::string out;
	for (char c : title)
		if (std::isalnum((unsigned char)c))
			out.push_back((char)std::tolower((unsigned char)c));
	return out;
}
}

// One release in the list: its game page, under its game's title.
struct Row
{
	std::string id;						// "88803" (gamehacking.org/game/88803)
	std::string title;					// the game's heading above its releases
	std::string version;				// what its link says: "(USA) (Rev 1)"
	std::vector<std::string> serials;	// "SLUS-00594", as many as its row names
	std::string crc;					// its CRC32 column, when the row has one
	int codes = -1;						// its "Number of Codes" column; -1: not given
};

// The releases of a list page. The site's list (as browsers save it) is one
// table: a heading row for each game (<th class="active" colspan="8">Title</th>),
// then a row for each of its releases: Version (a link to /game/ID), Serial,
// Size, CRC32, Number of Codes.
inline std::vector<Row> parseRows(std::string_view html)
{
	std::vector<Row> rows;
	std::string title;
	size_t at = 0;
	for (;;)
	{
		const size_t start = html.find("<tr", at);
		if (start == std::string_view::npos)
			break;
		size_t end = html.find("</tr>", start);
		if (end == std::string_view::npos)
			end = html.size();
		const std::string_view tr = html.substr(start, end - start);
		at = end;
		const size_t href = tr.find("href=\"/game/");
		if (href == std::string_view::npos)
		{
			// A game's heading: one cell, not the table's own head.
			if (tr.find("<th") != std::string_view::npos && tr.find("<td") == std::string_view::npos
					&& detail::tags(tr, "<th").size() == 1)
				title = detail::text(tr);
			continue;
		}
		size_t i = href + 12;
		std::string id;
		while (i < tr.size() && detail::isDigit(tr[i]))
			id.push_back(tr[i++]);
		if (id.empty() || i >= tr.size() || (tr[i] != '"' && tr[i] != '/' && tr[i] != '?' && tr[i] != '#'))
			continue;
		Row row;
		row.id = id;
		row.title = title;
		// The cells, as text.
		std::vector<std::string> cells;
		size_t c = 0;
		while ((c = tr.find("<td", c)) != std::string_view::npos)
		{
			const size_t open = tr.find('>', c);
			size_t close = tr.find("</td>", c);
			if (open == std::string_view::npos)
				break;
			if (close == std::string_view::npos)
				close = tr.size();
			cells.push_back(detail::text(tr.substr(open + 1, close - open - 1)));
			c = close;
		}
		if (const size_t gt = tr.find('>', i); gt != std::string_view::npos)
			if (const size_t lt = tr.find("</a>", gt); lt != std::string_view::npos)
				row.version = detail::text(tr.substr(gt + 1, lt - gt - 1));
		// (Only what is not in a tag: a serial in an address or an attribute is
		// not the row's. The version cell is left out: a name is not a serial.)
		std::string rest;
		for (size_t k = 1; k < cells.size(); k++)
			rest += cells[k] + " | ";
		row.serials = serialsIn(cells.empty() ? detail::text(tr) : rest);
		for (size_t k = 1; k < cells.size(); k++)
		{
			const std::string& cell = cells[k];
			if (cell.size() == 8 && std::all_of(cell.begin(), cell.end(), detail::isHex) && row.crc.empty()
					&& serialsIn(cell).empty())
				row.crc = cell;
		}
		if (cells.size() >= 2 && detail::allDigits(cells.back()))
			row.codes = std::atoi(cells.back().c_str());
		rows.push_back(std::move(row));
	}
	return rows;
}

// Which releases of the list are the disc's, and how that was decided.
struct Match
{
	std::vector<Row> rows;				// at most MostPages
	std::string how;					// for the log and the file's source note
	std::string why;					// when none: why, for the player
};

// The releases that are the disc's, by (1) its exact serial, (2) its region
// (a serial's prefix is its region), (3) its revision, when the disc's Redump
// name says one ("(Rev 1)") and the list tells releases apart by it; and, only
// when the list gives no serial for any release of the game, (4) the exact
// title, of a single release in the disc's region. The site's CRC32 is of
// its own dump; the title does not read the disc's image whole for a CRC, so
// it is kept in the source note and not compared.
inline Match match(const std::vector<Row>& rows, std::string_view serialIn, std::string_view discName,
		const std::vector<std::string>& titles)
{
	Match m;
	const std::string serial = normalSerial(serialIn);
	if (serial.empty())
	{
		m.why = "this disc has no serial";
		return m;
	}
	const std::string revision = detail::revisionOf(discName);
	std::vector<Row> exact;
	for (const Row& r : rows)
		if (std::find(r.serials.begin(), r.serials.end(), serial) != r.serials.end()
				&& std::none_of(exact.begin(), exact.end(), [&](const Row& e) { return e.id == r.id; }))
			exact.push_back(r);
	if (!exact.empty())
	{
		m.how = "its serial";
		// Revisions: when the releases of the serial differ by them, the disc's.
		std::vector<Row> same;
		for (const Row& r : exact)
			if (detail::revisionOf(r.version) == revision)
				same.push_back(r);
		// (Without the disc's Redump name its revision is not known: every
		// release of the serial is kept, not the first assumed.)
		const bool told = !discName.empty() && std::any_of(exact.begin(), exact.end(), [&](const Row& r) {
			return detail::revisionOf(r.version) != detail::revisionOf(exact.front().version);
		});
		if (told && !same.empty())
		{
			exact = same;
			m.how += revision.empty() ? ", the first release (no revision)" : ", revision \"" + revision + "\"";
		}
		else if (told && !discName.empty())
		{
			m.why = "the list has releases of " + serial + " that differ by revision, and none is this disc's ("
					+ (revision.empty() ? std::string("its first release") : revision) + ")";
			return m;
		}
		if (exact.size() > MostPages)
			exact.resize(MostPages);
		m.rows = exact;
		return m;
	}
	// The exact title, only when the game's releases name no serial at all.
	std::vector<std::string> wanted;
	for (const std::string& t : titles)
		if (const std::string c = detail::comparable(searchTitle(t)); !c.empty())
			wanted.push_back(c);
	const std::vector<std::string> regions = detail::regionsOf(serial);
	std::vector<Row> byTitle;
	bool titleHasSerials = false;
	for (const Row& r : rows)
	{
		if (std::find(wanted.begin(), wanted.end(), detail::comparable(r.title)) == wanted.end())
			continue;
		if (!r.serials.empty())
		{
			titleHasSerials = true;
			continue;
		}
		const std::vector<std::string> parts = detail::bracketed(r.version);
		const bool inRegion = std::any_of(parts.begin(), parts.end(), [&](const std::string& p) {
			return std::find(regions.begin(), regions.end(), p) != regions.end();
		});
		if (inRegion && detail::revisionOf(r.version) == revision)
			byTitle.push_back(r);
	}
	if (titleHasSerials)
	{
		m.why = "the list has the game, but no release of serial " + serial;
		return m;
	}
	if (byTitle.size() == 1)
	{
		m.how = "its exact title and region (the list names no serial for the game)";
		m.rows = byTitle;
		return m;
	}
	m.why = byTitle.empty() ? "no game of serial " + serial + " in its list"
			: "the list has several releases of the title in this region and no serial to tell them apart";
	return m;
}

// The game page's export form ("exportCodes": action /inc/sub.exportCodes.php),
// as it is on the page: nothing of it is assumed.
struct ExportForm
{
	std::string action;					// where it is sent
	std::string system, game;			// its hidden sysID and gamID
	std::vector<std::pair<std::string, std::string>> formats;	// value, label
	std::vector<std::string> filenames;	// the filename choices' values
	std::vector<std::pair<std::string, std::string>> extra;		// other hidden fields, as sent
	std::vector<std::pair<std::string, std::string>> modifiers;	// codMods...: the page's chosen values
	std::vector<std::string> codes;		// codID[] of the page's codes, once each
};

namespace detail
{
// The options of a <select name="...">: value (or text) and label; the one
// selected first.
inline std::vector<std::pair<std::string, std::string>> options(std::string_view html, std::string_view name)
{
	std::vector<std::pair<std::string, std::string>> out;
	for (std::string_view tag : tags(html, "<select"))
	{
		if (attribute(tag, "name") != name)
			continue;
		const size_t from = (size_t)(tag.data() - html.data()) + tag.size();
		size_t to = lower(html.substr(from)).find("</select");
		to = to == std::string::npos ? html.size() : from + to;
		const std::string_view body = html.substr(from, to - from);
		const std::string low = lower(body);
		size_t at = 0;
		while ((at = low.find("<option", at)) != std::string::npos)
		{
			const size_t gt = body.find('>', at);
			if (gt == std::string_view::npos)
				break;
			const std::string_view tag2 = body.substr(at, gt - at + 1);
			size_t next = low.find("<", gt + 1);
			next = next == std::string::npos ? body.size() : next;
			const std::string label = text(body.substr(gt + 1, next - gt - 1));
			const std::string value = lower(tag2).find("value") != std::string::npos ? attribute(tag2, "value") : label;
			const bool selected = lower(tag2).find("selected") != std::string::npos;
			if (selected)
				out.insert(out.begin(), { value, label });
			else
				out.push_back({ value, label });
			at = gt + 1;
		}
		break;
	}
	return out;
}
}

// Reads the export form of a game page; false when the page has none.
inline bool parseExportForm(std::string_view html, ExportForm& form)
{
	form = ExportForm();
	std::string_view inside;
	for (std::string_view tag : detail::tags(html, "<form"))
	{
		const std::string action = detail::attribute(tag, "action");
		if (detail::attribute(tag, "id") != "exportCodes" && detail::attribute(tag, "name") != "exportCodes"
				&& action.find("exportCodes") == std::string::npos)
			continue;
		form.action = action;
		const size_t from = (size_t)(tag.data() - html.data()) + tag.size();
		size_t to = detail::lower(html.substr(from)).find("</form");
		to = to == std::string::npos ? html.size() : from + to;
		inside = html.substr(from, to - from);
		break;
	}
	if (inside.data() == nullptr)
		return false;
	for (std::string_view tag : detail::tags(inside, "<input"))
	{
		const std::string type = detail::lower(detail::attribute(tag, "type"));
		const std::string name = detail::attribute(tag, "name");
		const std::string value = detail::attribute(tag, "value");
		if (type != "hidden" || name.empty())
			continue;
		if (name == "sysID")
			form.system = value;
		else if (name == "gamID")
			form.game = value;
		else if (name != "download" && name != "format" && name != "filename" && name != "codID"
				&& name.compare(0, 7, "codMods") != 0 && form.extra.size() < 16)
			form.extra.push_back({ name, value });
	}
	form.formats = detail::options(inside, "format");
	for (const auto& [value, label] : detail::options(inside, "filename"))
		form.filenames.push_back(value);
	// The codes' checkboxes and their modifiers are on the page, around the form.
	for (std::string_view tag : detail::tags(html, "<input"))
	{
		const std::string name = detail::attribute(tag, "name");
		if (name == "codID[]")
		{
			const std::string id = detail::attribute(tag, "value");
			if (detail::allDigits(id) && std::find(form.codes.begin(), form.codes.end(), id) == form.codes.end())
				form.codes.push_back(id);
		}
		else if (name.compare(0, 7, "codMods") == 0 && form.modifiers.size() < 512)
		{
			const std::string type = detail::lower(detail::attribute(tag, "type"));
			if ((type == "checkbox" || type == "radio") && detail::lower(tag).find("checked") == std::string::npos)
				continue;
			form.modifiers.push_back({ name, detail::attribute(tag, "value") });
		}
	}
	for (std::string_view tag : detail::tags(html, "<select"))
	{
		const std::string name = detail::attribute(tag, "name");
		if (name.compare(0, 7, "codMods") != 0 || form.modifiers.size() >= 512)
			continue;
		const auto choices = detail::options(html.substr((size_t)(tag.data() - html.data())), name);
		if (!choices.empty())
			form.modifiers.push_back({ name, choices.front().first });
	}
	return true;
}

// The form's RetroArch format, as the page offers it: the option whose value
// or label names libretro or RetroArch; empty when it offers none.
inline std::string retroArchFormat(const ExportForm& form)
{
	for (const auto& [value, label] : form.formats)
	{
		const std::string v = detail::lower(value), l = detail::lower(label);
		if (v.find("libretro") != std::string::npos || v.find("retroarch") != std::string::npos
				|| l.find("libretro") != std::string::npos || l.find("retroarch") != std::string::npos)
			return value;
	}
	return std::string();
}

// The formats the page offers, for a message: "Gecko, Mednafen, Text".
inline std::string formatsOffered(const ExportForm& form)
{
	std::string out;
	for (const auto& [value, label] : form.formats)
		out += (out.empty() ? "" : ", ") + value;
	return out.empty() ? std::string("none") : out;
}

// Where the form is sent: its action on the site, else the export's address.
inline std::string exportUrl(const ExportForm& form)
{
	const std::string& a = form.action;
	if (a.compare(0, 1, "/") == 0 && a.compare(0, 2, "//") != 0 && a.find("exportCodes") != std::string::npos)
		return base() + a;
	return base() + "/inc/sub.exportCodes.php";
}

// The form's body, as the page's own Export sends it (its script puts the
// codes' ids in "codID", joined by commas, and sends the modifiers' values):
// every code of the page, the format given, the filename choice of the
// serial when there is one (else the page's first), sysID and gamID as the
// page has them.
inline std::string exportBody(const ExportForm& form, std::string_view format, std::string_view serial)
{
	std::string joined;
	for (const std::string& id : form.codes)
		joined += (joined.empty() ? "" : ",") + id;
	std::string filename = form.filenames.empty() ? std::string(serial) : form.filenames.front();
	for (const std::string& f : form.filenames)
		if (normalSerial(f) == normalSerial(serial) && !normalSerial(f).empty())
			filename = f;
	std::string body = "format=" + encode(format) + "&codID=" + encode(joined) + "&filename=" + encode(filename);
	for (const auto& [name, value] : form.extra)
		body += "&" + encode(name) + "=" + encode(value);
	body += "&sysID=" + encode(form.system) + "&gamID=" + encode(form.game);
	for (const auto& [name, value] : form.modifiers)
		body += "&" + encode(name) + "=" + encode(value);
	return body + "&download=true";
}

// Whether an answer is Cloudflare's browser check or block page instead of the site's.
inline bool blocked(long status, std::string_view server, std::string_view body)
{
	const std::string head = detail::lower(body.substr(0, 4096));
	if (head.find("<title>just a moment") != std::string::npos || head.find("<title>attention required") != std::string::npos
			|| head.find("/cdn-cgi/challenge-platform/") != std::string::npos
			|| head.find("cf-error-details") != std::string::npos || head.find("_cf_chl_opt") != std::string::npos)
		return true;
	return (status == 403 || status == 503 || status == 429) && detail::lower(server).find("cloudflare") != std::string::npos;
}


// A cookie jar: what the site's answers set (Set-Cookie) sent back with the
// next requests, as a browser would.
inline void keepCookies(const std::vector<std::pair<std::string, std::string>>& headers,
		std::vector<std::pair<std::string, std::string>>& jar)
{
	for (const auto& [name, value] : headers)
	{
		if (name != "set-cookie")
			continue;
		const std::string pair = detail::trim(std::string_view(value).substr(0, value.find(';')));
		const size_t eq = pair.find('=');
		if (eq == std::string::npos || eq == 0)
			continue;
		const std::string key = pair.substr(0, eq), val = pair.substr(eq + 1);
		auto it = std::find_if(jar.begin(), jar.end(), [&](const auto& kv) { return kv.first == key; });
		if (it != jar.end())
			it->second = val;
		else if (jar.size() < 32)
			jar.emplace_back(key, val);
	}
}

inline std::string cookieHeader(const std::vector<std::pair<std::string, std::string>>& jar)
{
	std::string out;
	for (const auto& [key, value] : jar)
		out += (out.empty() ? "" : "; ") + key + "=" + value;
	return out;
}
}
