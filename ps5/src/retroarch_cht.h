/*
	PSSwanStation - RetroArch's cheat files (.cht) read for the title's cheat
	engine, the file itself left as it is.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	A RetroArch cheat file is a list of keys:

	  cheats = 2
	  cheat0_desc = "Infinite Health"
	  cheat0_code = "800B7526+03E7"
	  cheat0_enable = false

	GameHacking.org's export writes the codes so (its "libretro" format), and
	the libretro database's files are the same (tools/make-libretro-cheats.py
	reads them by the same rules, in Python). Each entry is read into what the
	title's engine takes (cheats.cpp: "ADDRESS VALUE" GameShark lines):

	  - "ADDRESS+VALUE+ADDRESS+VALUE...", "ADDRESS VALUE", "ADDRESS:VALUE" or
	    "ADDRESSVALUE", any number of lines;
	  - '?' digits (a value the player picks) kept, with the range their count
	    allows (cheats.cpp puts the chosen value in their place);
	  - anything else (an encrypted code, another device's format) kept as an
	    entry that is listed but cannot be switched on, its code as written:
	    nothing is left out without being shown.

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

namespace fe::retroarch
{
struct Entry
{
	unsigned index = 0;					// cheatN
	std::string desc;					// as the file says
	std::string code;					// as the file says
	bool enable = false;				// cheatN_enable
	std::vector<std::string> lines;		// "800B7526 03E7" each; empty: not GameShark lines
	unsigned unknownDigits = 0;			// the most '?' digits in one word of the code
};

namespace detail
{
inline std::string trim(std::string_view s)
{
	while (!s.empty() && std::isspace((unsigned char)s.front()))
		s.remove_prefix(1);
	while (!s.empty() && std::isspace((unsigned char)s.back()))
		s.remove_suffix(1);
	return std::string(s);
}

inline bool hexOrUnknown(char c)
{
	return std::isxdigit((unsigned char)c) || c == '?';
}

inline bool word(std::string_view s, size_t n)
{
	return s.size() == n && std::all_of(s.begin(), s.end(), hexOrUnknown);
}

// A quoted value's text: \" and \\ as what they stand for.
inline std::string unquote(std::string_view value)
{
	std::string v = trim(value);
	if (v.size() < 2 || v.front() != '"' || v.back() != '"')
		return v;
	std::string out;
	for (size_t i = 1; i + 1 < v.size(); i++)
	{
		if (v[i] == '\\' && i + 2 < v.size() && (v[i + 1] == '"' || v[i + 1] == '\\'))
			i++;
		out.push_back(v[i]);
	}
	return out;
}

// "cheat12_desc" -> 12 and "desc"; false for any other key.
inline bool cheatKey(std::string_view key, unsigned& index, std::string& field)
{
	if (key.compare(0, 5, "cheat") != 0)
		return false;
	size_t i = 5;
	std::string digits;
	while (i < key.size() && std::isdigit((unsigned char)key[i]))
		digits.push_back(key[i++]);
	if (digits.empty() || digits.size() > 6 || i >= key.size() || key[i] != '_')
		return false;
	index = (unsigned)std::strtoul(digits.c_str(), nullptr, 10);
	field = std::string(key.substr(i + 1));
	return true;
}
}

// The code as GameShark lines ("ADDRESS VALUE", upper case, '?' kept); empty
// when it is not plain address and value pairs.
inline std::vector<std::string> gameSharkLines(std::string_view code, unsigned *unknownDigits = nullptr)
{
	std::vector<std::string> tokens;
	std::string token;
	const auto flush = [&] {
		if (!token.empty())
			tokens.push_back(token);
		token.clear();
	};
	for (char c : code)
	{
		if (c == '+' || c == '\n' || c == '\r' || c == ' ' || c == '\t' || c == ',')
			flush();
		else
			token.push_back(c);
	}
	flush();
	std::vector<std::string> lines;
	unsigned most = 0;
	for (size_t i = 0; i < tokens.size();)
	{
		std::string address, value;
		const std::string& t = tokens[i];
		if (detail::word(t, 8) && i + 1 < tokens.size() && detail::word(tokens[i + 1], 4))
		{
			address = t, value = tokens[i + 1];
			i += 2;
		}
		else if (detail::word(t, 12))
		{
			address = t.substr(0, 8), value = t.substr(8);
			i++;
		}
		else if (t.size() == 13 && t[8] == ':' && detail::word(t.substr(0, 8), 8) && detail::word(t.substr(9), 4))
		{
			address = t.substr(0, 8), value = t.substr(9);
			i++;
		}
		else
			return {};
		// (The code's type, its first two digits, is never a value to fill in.)
		if (address[0] == '?' || address[1] == '?')
			return {};
		for (const std::string *w : { &address, &value })
			most = std::max(most, (unsigned)std::count(w->begin(), w->end(), '?'));
		std::string line = address + " " + value;
		for (char& c : line)
			c = (char)std::toupper((unsigned char)c);
		lines.push_back(line);
	}
	if (unknownDigits != nullptr)
		*unknownDigits = most;
	return lines;
}

// The entries of a RetroArch cheat file, in the order of their numbers. A
// file with none (an error page, an empty export) gives none.
inline std::vector<Entry> read(std::string_view text)
{
	std::vector<Entry> entries;
	size_t at = 0;
	const auto entryOf = [&entries](unsigned index) -> Entry& {
		for (Entry& e : entries)
			if (e.index == index)
				return e;
		entries.push_back(Entry());
		entries.back().index = index;
		return entries.back();
	};
	while (at < text.size())
	{
		size_t end = text.find('\n', at);
		if (end == std::string_view::npos)
			end = text.size();
		const std::string line = detail::trim(text.substr(at, end - at));
		at = end + 1;
		const size_t eq = line.find('=');
		if (eq == std::string::npos || line[0] == '#')
			continue;
		unsigned index = 0;
		std::string field;
		if (!detail::cheatKey(detail::trim(std::string_view(line).substr(0, eq)), index, field))
			continue;
		const std::string value = detail::unquote(std::string_view(line).substr(eq + 1));
		if (field != "desc" && field != "code" && field != "enable")
			continue;
		if (entries.size() >= 4096 && std::none_of(entries.begin(), entries.end(), [&](const Entry& e) { return e.index == index; }))
			continue;
		Entry& e = entryOf(index);
		if (field == "desc")
			e.desc = value;
		else if (field == "code")
			e.code = value;
		else
			e.enable = value == "true" || value == "1";
	}
	std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.index < b.index; });
	entries.erase(std::remove_if(entries.begin(), entries.end(), [](const Entry& e) { return detail::trim(e.code).empty(); }),
			entries.end());
	for (Entry& e : entries)
		e.lines = gameSharkLines(e.code, &e.unknownDigits);
	return entries;
}

// Whether a downloaded answer is a RetroArch cheat file with at least one
// code: not a page, not an empty export.
inline bool isCheatFile(std::string_view text)
{
	const std::string head = detail::trim(text.substr(0, 512));
	if (head.empty() || head[0] == '<')
		return false;
	return !read(text).empty();
}

// A name for an entry in a section header: no brackets, no backslash (the
// title's format has group\name), one line; "Code N" when it has none.
inline std::string sectionName(const Entry& e)
{
	std::string out;
	for (char c : e.desc)
		out.push_back(c == '[' || c == ']' || c == '\\' || c == '\r' || c == '\n' || c == '\t' ? ' ' : c);
	out = detail::trim(out);
	return out.empty() ? "Code " + std::to_string(e.index + 1) : out;
}
}
