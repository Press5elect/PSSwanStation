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
	     (gamehacking.org/system/psx/<title>): rows of a game page and its
	     serial;
	  2. keeps the rows whose serial is the game's, exactly;
	  3. reads that game page for the ids of its codes (the checkboxes
	     "codID[]") and the site's id of the system (its form's "sysID");
	  4. asks the export (/inc/sub.exportCodes.php) for them as RetroArch's
	     cheat file ("libretro"), as leonkasovan's gamehacking.lua does for
	     PlayStation games,

	and the codes are written in the title's own cheat format (cheats.cpp),
	with the rules tools/make-libretro-cheats.py has for the libretro
	database's files: GameShark pairs only, nothing with a value to be filled
	in, nothing encrypted.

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
inline std::string exportUrl() { return base() + "/inc/sub.exportCodes.php"; }

// One row of the list: a game page and the serials written in its row.
struct Row
{
	std::string id;						// "88803" (gamehacking.org/game/88803)
	std::string label;					// what its link says
	std::vector<std::string> serials;	// "SLUS-00594"
};

// The rows of a list page (<tr> ... <a href="/game/ID"> ... a serial ... </tr>).
inline std::vector<Row> parseRows(std::string_view html)
{
	std::vector<Row> rows;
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
			continue;
		size_t i = href + 12;
		std::string id;
		while (i < tr.size() && detail::isDigit(tr[i]))
			id.push_back(tr[i++]);
		if (id.empty() || i >= tr.size() || (tr[i] != '"' && tr[i] != '/' && tr[i] != '?' && tr[i] != '#'))
			continue;
		Row row;
		row.id = id;
		size_t close = 0;
		if (const size_t gt = tr.find('>', i); gt != std::string_view::npos)
		{
			if (const size_t lt = tr.find('<', gt); lt != std::string_view::npos)
				row.label = detail::trim(tr.substr(gt + 1, lt - gt - 1));
			close = gt;
		}
		// (Only what is not in a tag: a serial in an address or an attribute is
		// not the row's.)
		std::string text;
		bool inTag = false;
		for (size_t k = close; k < tr.size(); k++)
		{
			if (tr[k] == '<')
				inTag = true, text.push_back(' ');
			else if (tr[k] == '>')
				inTag = false;
			else if (!inTag)
				text.push_back(tr[k]);
		}
		row.serials = serialsIn(text);
		rows.push_back(std::move(row));
	}
	return rows;
}

// The game pages of the rows that have the serial, in order, once each, at
// most MostPages.
inline std::vector<std::string> pagesFor(const std::vector<Row>& rows, std::string_view serial)
{
	const std::string want = normalSerial(serial);
	std::vector<std::string> out;
	if (want.empty())
		return out;
	for (const Row& r : rows)
		if (std::find(r.serials.begin(), r.serials.end(), want) != r.serials.end()
				&& std::find(out.begin(), out.end(), r.id) == out.end() && out.size() < MostPages)
			out.push_back(r.id);
	return out;
}

namespace detail
{
// The value="..." of the tag around `at` (the tag that holds it).
inline std::string valueOfTag(std::string_view html, size_t at, bool digitsOnly)
{
	const size_t open = html.rfind('<', at);
	const size_t close = html.find('>', at);
	if (open == std::string_view::npos || close == std::string_view::npos)
		return std::string();
	const std::string_view tag = html.substr(open, close - open);
	const size_t value = tag.find("value=\"");
	if (value == std::string_view::npos)
		return std::string();
	std::string out;
	for (size_t i = value + 7; i < tag.size() && tag[i] != '"'; i++)
	{
		if (digitsOnly && !isDigit(tag[i]))
			return std::string();
		out.push_back(tag[i]);
	}
	return out;
}
}

// The ids of the codes on a game page (<input ... value="455501" name="codID[]" ...>), once each.
inline std::vector<std::string> codeIds(std::string_view html)
{
	std::vector<std::string> out;
	size_t at = 0;
	for (;;)
	{
		const size_t name = html.find("name=\"codID[]\"", at);
		if (name == std::string_view::npos)
			break;
		at = name + 1;
		const std::string id = detail::valueOfTag(html, name, true);
		if (!id.empty() && std::find(out.begin(), out.end(), id) == out.end())
			out.push_back(id);
	}
	return out;
}

// The site's id of the game's system, from the page's export form
// (<input type="hidden" name="sysID" value="..." />); empty when not there.
inline std::string systemId(std::string_view html)
{
	const size_t name = html.find("name=\"sysID\"");
	return name == std::string_view::npos ? std::string() : detail::valueOfTag(html, name, true);
}

// The export's form, as the game page's "Export" sends it
// (application/x-www-form-urlencoded).
inline std::string exportForm(const std::vector<std::string>& ids, std::string_view serial, std::string_view system,
		std::string_view gameId)
{
	std::string joined;
	for (const std::string& id : ids)
		joined += (joined.empty() ? "" : ",") + id;
	return "format=libretro&codID=" + encode(joined) + "&filename=" + encode(serial) + "&sysID=" + encode(system)
			+ "&gamID=" + encode(gameId) + "&download=true";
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

// RetroArch's cheatN_desc / cheatN_code pairs of a cheat file, in order.
inline std::vector<std::pair<std::string, std::string>> parseRetroArch(std::string_view text)
{
	std::vector<std::pair<std::string, std::string>> found;	// key, value
	size_t at = 0;
	while (at < text.size())
	{
		size_t end = text.find('\n', at);
		if (end == std::string_view::npos)
			end = text.size();
		const std::string line = detail::trim(text.substr(at, end - at));
		at = end + 1;
		const size_t eq = line.find('=');
		if (line.compare(0, 5, "cheat") != 0 || eq == std::string::npos)
			continue;
		const std::string key = detail::trim(std::string_view(line).substr(0, eq));
		std::string value = detail::trim(std::string_view(line).substr(eq + 1));
		if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
			value = value.substr(1, value.size() - 2);
		found.emplace_back(key, value);
	}
	std::vector<std::pair<std::string, std::string>> entries;
	for (unsigned n = 0;; n++)
	{
		const std::string desc = "cheat" + std::to_string(n) + "_desc", code = "cheat" + std::to_string(n) + "_code";
		bool any = false;
		std::pair<std::string, std::string> entry;
		for (const auto& [key, value] : found)
		{
			if (key == desc)
				entry.first = value, any = true;
			else if (key == code)
				entry.second = value, any = true;
		}
		if (!any)
			break;
		entries.push_back(std::move(entry));
	}
	return entries;
}

// A RetroArch code as the title's lines ("80012345 0063" each), empty when it
// is not plain GameShark pairs: RetroArch writes "ADDRESS+VALUE+ADDRESS+VALUE"
// (sometimes "ADDRESS VALUE" or "ADDRESSVALUE" as one part); a value to be
// filled in ("?") or an encrypted code is left out.
inline std::vector<std::string> codeLines(std::string_view code)
{
	std::vector<std::string> tokens;
	std::string token;
	for (char c : code)
	{
		if (c == '+' || c == '\n' || c == '\r')
		{
			if (!detail::trim(token).empty())
				tokens.push_back(detail::trim(token));
			token.clear();
		}
		else
			token.push_back(c);
	}
	if (!detail::trim(token).empty())
		tokens.push_back(detail::trim(token));
	const auto allHex = [](std::string_view s, size_t n) {
		return s.size() == n && std::all_of(s.begin(), s.end(), detail::isHex);
	};
	std::vector<std::string> lines;
	for (size_t i = 0; i < tokens.size();)
	{
		std::string digits;
		const std::string& part = tokens[i];
		// One part: 8 and 4 hex digits, with a space or a colon between them or none.
		std::string joined;
		for (char c : part)
			if (c != ' ' && c != ':')
				joined.push_back(c);
		if (allHex(joined, 12) && (part.size() == 12 || (part.size() == 13 && (part[8] == ' ' || part[8] == ':'))))
		{
			digits = joined;
			i++;
		}
		else if (allHex(part, 8) && i + 1 < tokens.size() && allHex(tokens[i + 1], 4))
		{
			digits = part + tokens[i + 1];
			i += 2;
		}
		else
			return {};
		for (char& c : digits)
			c = detail::up(c);
		lines.push_back(digits.substr(0, 8) + " " + digits.substr(8));
	}
	return lines;
}

// The export of one game page in the title's cheat format: a section for each
// code it can run, saying where it came from. `kept` and `left` count them.
inline std::string toCheats(std::string_view exported, std::string_view gameId, unsigned& kept, unsigned& left)
{
	std::string out;
	for (const auto& [desc, code] : parseRetroArch(exported))
	{
		const std::vector<std::string> lines = codeLines(code);
		if (lines.empty())
		{
			left++;
			continue;
		}
		std::string title;
		for (char c : desc)
			title.push_back(c == '[' || c == ']' || c == '\\' || c == '\r' || c == '\n' ? ' ' : c);
		title = detail::trim(title);
		if (title.empty())
			title = "Code";
		if (!out.empty())
			out += "\n";
		out += "[" + title + "]\nType = Gameshark\nActivation = EndFrame\nDescription = From GameHacking.org (gamehacking.org/game/"
				+ std::string(gameId) + "), for the disc of this serial.\n";
		for (const std::string& line : lines)
			out += line + "\n";
		kept++;
	}
	return out;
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
