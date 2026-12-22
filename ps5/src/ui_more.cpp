/*
	PSSwanStation - the interface's later pages, and what is drawn over a game.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	The pages here are made of the same parts as ui.cpp's (ui_internal.h): a
	list worked with the pad, a panel, hints along the bottom. They are the
	keyboard, how the library is sorted and what it shows, choosing a cover,
	the memory cards, the button map, RetroAchievements, netplay, the updater,
	the safe start and the list of shortcuts.

	Over a running game this file has the shortcuts (OPTIONS held with another
	button), the marks for fast forward and rewind, a light gun's aim, the
	notices with a picture, the scanlines and what fills the screen beside a
	picture that does not.
*/
#include "ui_internal.h"
#include "ui_board.h"
#include "folders.h"
#include "achievements.h"
#include "display.h"
#include "memcard.h"
#include "memsearch.h"
#include "netplay.h"
#include "recorder.h"
#include "speedrun.h"
#include "web.h"
#include "slangimport.h"
#include "sinden.h"
#include "qrcodegen.hpp"
#include "cloud.h"
#include "update.h"
#include "tuning.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>

namespace fe::ui
{

using namespace platform;

// A list in a panel in the middle of the screen, over whatever is behind.
const Item *panelList(Frame& f, const std::string& title, std::vector<Item>& items, float panelW, float rowsHigh,
		const std::string& note)
{
	const Theme& t = theme();
	const float W = unitsWide(), H = unitsHigh();
	const float noteH = note.empty() ? 0 : fontsHeight(note, panelW - 80, 21) + 22;
	const float panelH = 96 + rowsHigh + noteH + 22;
	const float x0 = (W - panelW) * 0.5f, y0 = std::max((H - panelH) * 0.5f, 70.f);
	draw()->AddRectFilled(ImVec2(0, 0), ImVec2(width(), height()), IM_COL32(4, 6, 12, 150));
	panel(at(x0, y0), at(x0 + panelW, y0 + panelH), theme().panel, 20);
	outline(at(x0, y0), at(x0 + panelW, y0 + panelH), IM_COL32(255, 255, 255, 24), 20, 1.5f);
	textFit(at(x0 + 36, y0 + 28), px(panelW - 72), t.text, title, Bold, 32);
	// (A row's list of choices, while it is open, is over this panel: the note
	// is not drawn across it.)
	const bool choosing = f.picker >= 0;
	const Item *focused = runList(f, items, x0 + 14, y0 + 84, x0 + panelW - 22, y0 + 84 + rowsHigh);
	if (!note.empty() && !choosing)
		textWrapped(at(x0 + 40, y0 + 96 + rowsHigh), px(panelW - 80), t.faint, note, Body, 21);
	return focused;
}

namespace
{

std::vector<std::string> filesIn(const std::string& folder)
{
	std::vector<std::string> names;
	if (DIR *dir = opendir(folder.c_str()))
	{
		while (const dirent *entry = readdir(dir))
			if (entry->d_name[0] != '.')
				names.push_back(entry->d_name);
		closedir(dir);
	}
	std::sort(names.begin(), names.end());
	return names;
}

uint64_t fileSize(const std::string& path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) ? (uint64_t)st.st_size : 0;
}

// Text from elsewhere (a release's notes) without what the fonts cannot draw:
// the pictures of four bytes (emoji) go, with the space before them.
std::string drawable(const std::string& text)
{
	std::string out;
	for (size_t i = 0; i < text.size();)
	{
		const unsigned char c = (unsigned char)text[i];
		const size_t length = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
		if (length == 4)
		{
			if (!out.empty() && out.back() == ' ')
				out.pop_back();
		}
		else
			out.append(text, i, length);
		i += length;
	}
	return out;
}

std::string dayAndTime(time_t when)
{
	char text[64];
	const time_t local = when + localTimeOffset();
	struct tm tm;
	gmtime_r(&local, &tm);
	strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &tm);
	return text;
}

}

// ------------------------------------------------------------- the keyboard

namespace
{
struct TextState
{
	std::string text;
	int row = 1, column = 0;
	int layer = 0;				// 0 small letters, 1 capitals, 2 signs
	std::function<void(const std::string&)> done;
	double typedAt = -10;		// when the last letter was typed (a hidden text shows it for a moment)
} textState;

constexpr int KeyColumns = 10, KeyRows = 4;
const char *const keyLayers[3][KeyRows] = {
	{ "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._@" },
	{ "1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._@" },
	{ "1234567890", "!#$%&*()+=", "[]{};:'\"/\\", "<>,?|~^`-_" },
};
// For an address: the digits, the dot and the colon.
const char *const addressKeys[KeyRows] = { "123", "456", "789", ".0:" };
// For a GameShark code: the sixteen hexadecimal digits.
const char *const codeKeys[KeyRows] = { "0123", "4567", "89AB", "CDEF" };

// The codes typed so far, laid out as they are written: 8 digits, a space, 4,
// a line for each code.
std::string layoutCode(const std::string& digitsAndBreaks)
{
	std::string out;
	int inLine = 0;
	for (char c : digitsAndBreaks)
	{
		if (c == '\n')
		{
			if (inLine > 0)
			{
				out += '\n';
				inLine = 0;
			}
			continue;
		}
		if (inLine == 12)
		{
			out += '\n';
			inLine = 0;
		}
		if (inLine == 8)
			out += ' ';
		out += c;
		inLine++;
	}
	return out;
}

// GameShark codes on the pad: the sixteen digits, a line for each code
// (begun by itself after twelve digits), delete and done.
void codePage(Frame& f)
{
	const Theme& t = theme();
	const float W = unitsWide();
	TextState& s = textState;
	const float key = 96, gap = 10;
	const float padW = 4 * key + 3 * gap;
	const float boxW = 760;
	const float total = boxW + 48 + padW;
	const float x0 = (W - total) * 0.5f, y0 = 150;
	const float padX = x0 + boxW + 48;

	text(at(x0, y0 - 70), t.text, f.s, Title, 40);
	// What was typed, a line a code; the last lines when there are many.
	const std::string shown = layoutCode(s.text);
	std::vector<std::string> lines;
	{
		size_t start = 0;
		while (start <= shown.size())
		{
			size_t end = shown.find('\n', start);
			if (end == std::string::npos)
				end = shown.size();
			lines.push_back(shown.substr(start, end - start));
			start = end + 1;
		}
	}
	const int visible = 8;
	const float lineH = 46;
	panel(at(x0, y0), at(x0 + boxW, y0 + 40 + visible * lineH), t.panel, 14);
	outline(at(x0, y0), at(x0 + boxW, y0 + 40 + visible * lineH), withAlpha(t.accent, 0.7f), 14, 2);
	const size_t first = lines.size() > (size_t)visible ? lines.size() - visible : 0;
	for (size_t i = first; i < lines.size(); i++)
	{
		const float y = y0 + 20 + (float)(i - first) * lineH;
		text(at(x0 + 28, y), t.dim, format("%zu", i + 1), Body, 24);
		const float end = textFit(at(x0 + 80, y), px(boxW - 120), t.text, lines[i], Bold, 32);
		if (i + 1 == lines.size() && (motion() == MotionOff || std::fmod(clock(), 1.0) < 0.6))
			draw()->AddRectFilled(ImVec2(px(x0 + 80) + end + px(3), px(y)), ImVec2(px(x0 + 80) + end + px(6), px(y + 36)),
					t.accent);
	}
	textWrapped(at(x0, y0 + 60 + visible * lineH), px(boxW), t.dim, "A code is 8 digits, a space and 4 more: "
			"80012345 0063. A new line begins by itself after twelve digits. A code of several lines is typed line "
			"after line.", Body, 22);

	// The keys, and under them: a new line, delete, done.
	const int actionRow = KeyRows;
	static const char *const actions[3] = { "New line", "Delete", "Done" };
	s.row = std::clamp(s.row, 0, actionRow);
	s.column = std::clamp(s.column, 0, 3);
	for (int r = 0; r < KeyRows; r++)
		for (int c = 0; c < 4; c++)
		{
			const float x = padX + (float)c * (key + gap), y = y0 + (float)r * (key + gap);
			const bool focused = s.row == r && s.column == c;
			panel(at(x, y), at(x + key, y + key), focused ? t.accent : t.panelHigh, 12);
			textCentred(at(x + key * 0.5f, y + 26), focused ? theme().onAccent : t.text, std::string(1, codeKeys[r][c]),
					Bold, 34);
		}
	const float actionW = (padW - 2 * gap) / 3;
	const int focusedAction = std::clamp(s.column * 3 / 4, 0, 2);
	for (int c = 0; c < 3; c++)
	{
		const float x = padX + (float)c * (actionW + gap), y = y0 + (float)actionRow * (key + gap);
		const bool focused = s.row == actionRow && focusedAction == c;
		panel(at(x, y), at(x + actionW, y + key - 20), focused ? t.accent : t.panelHigh, 12);
		textCentred(at(x + actionW * 0.5f, y + 24), focused ? theme().onAccent : t.text, actions[c], Bold, 22);
	}

	const auto type = [&](char c) {
		if (s.text.size() < 1200)
		{
			s.text.push_back(c);
			sound::play(sound::Key);
		}
	};
	const auto erase = [&] {
		if (!s.text.empty())
		{
			s.text.pop_back();
			sound::play(sound::Key);
		}
	};
	const auto finish = [&] {
		const std::string result = layoutCode(s.text);
		const std::function<void(const std::string&)> done = s.done;
		deferred = [result, done] {
			pop();
			if (done)
				done(result);
		};
	};
	if (nav(Left) && s.column > 0)
		s.column--;
	if (nav(Right) && s.column < 3)
		s.column++;
	if (nav(Down) && s.row < actionRow)
		s.row++;
	if (nav(Up) && s.row > 0)
		s.row--;
	if (hit(confirmButton))
	{
		if (s.row < actionRow)
			type(codeKeys[s.row][s.column]);
		else if (focusedAction == 0)
			type('\n');
		else if (focusedAction == 1)
			erase();
		else
			finish();
	}
	else if (hit(Square))
		erase();
	else if (hit(Triangle))
		type('\n');
	else if (hit(Options))
		finish();
	else if (hit(cancelButton))
	{
		deferred = [] { pop(); };
		consumeInput();
	}
	hintBar({ { confirmButton, "Type" }, { Square, "Delete" }, { Triangle, "New line" }, { Options, "Done" },
			{ cancelButton, "Cancel" } });
}
}

void askCode(const std::string& title, const std::string& initial, std::function<void(const std::string&)> done)
{
	textState = TextState();
	// Kept as digits and line breaks; laid out again as they are shown.
	for (char c : initial)
		if (isxdigit((unsigned char)c))
			textState.text += (char)toupper((unsigned char)c);
		else if (c == '\n' || c == '+')
			textState.text += '\n';
	textState.row = 0;
	textState.done = std::move(done);
	push(Page::Text, 0, 2, title);
}

void askText(const std::string& title, const std::string& initial, bool hidden, bool address,
		std::function<void(const std::string&)> done)
{
	textState = TextState();
	textState.text = initial;
	textState.done = std::move(done);
	push(Page::Text, hidden ? 1 : 0, address ? 1 : 0, title);
}

void textPage(Frame& f)
{
	if (f.b == 2)
	{
		codePage(f);
		return;
	}
	const Theme& t = theme();
	const float W = unitsWide(), H = unitsHigh();
	TextState& s = textState;
	const bool hidden = f.a != 0, address = f.b != 0;
	const int columns = address ? 3 : KeyColumns;
	const float key = 84, gap = 8;
	const float kw = KeyColumns * key + (KeyColumns - 1) * gap;
	const float x0 = (W - kw) * 0.5f, y0 = 150;

	text(at(x0, y0 - 70), t.text, f.s, Title, 40);
	// What was typed. A hidden text is dots, but for the letter just typed.
	panel(at(x0, y0), at(x0 + kw, y0 + 76), t.panel, 14);
	outline(at(x0, y0), at(x0 + kw, y0 + 76), withAlpha(t.accent, 0.7f), 14, 2);
	std::string shown = s.text;
	if (hidden)
	{
		shown.clear();
		for (size_t i = 0; i < s.text.size(); i++)
			shown += i + 1 == s.text.size() && clock() - s.typedAt < 0.9 ? std::string(1, s.text[i]) : std::string("\xe2\x80\xa2");
	}
	const float end = textFit(at(x0 + 24, y0 + 20), px(kw - 60), t.text, shown, Bold, 30);
	if (motion() == MotionOff || std::fmod(clock(), 1.0) < 0.6)
		draw()->AddRectFilled(ImVec2(px(x0 + 24) + end + px(3), px(y0 + 20)), ImVec2(px(x0 + 24) + end + px(6), px(y0 + 56)),
				t.accent);

	// The keys.
	const float keysY = y0 + 104;
	const float keysX = address ? x0 + (kw - (3 * key + 2 * gap)) * 0.5f : x0;
	s.row = std::clamp(s.row, 0, KeyRows);
	const int actionRow = KeyRows;
	// The row under the keys: what changes the letters, a space, delete, done.
	static const char *const actions[5] = { "Capitals", "Signs", "Space", "Delete", "Done" };
	const int actionCount = address ? 2 : 5;
	const float actionW = (kw - (actionCount - 1) * gap) / actionCount;
	for (int r = 0; r < KeyRows; r++)
		for (int c = 0; c < columns; c++)
		{
			const float x = keysX + (float)c * (key + gap), y = keysY + (float)r * (key - 10 + gap);
			const bool focused = s.row == r && s.column == c;
			panel(at(x, y), at(x + key, y + key - 10), focused ? t.accent : t.panelHigh, 12);
			const char letter = address ? addressKeys[r][c] : keyLayers[s.layer][r][c];
			textCentred(at(x + key * 0.5f, y + 18), focused ? theme().onAccent : t.text, std::string(1, letter), Bold, 30);
		}
	for (int c = 0; c < actionCount; c++)
	{
		const float x = x0 + (float)c * (actionW + gap), y = keysY + (float)actionRow * (key - 10 + gap);
		const int which = address ? c + 3 : c;
		const bool focused = s.row == actionRow && std::clamp(s.column * actionCount / columns, 0, actionCount - 1) == c;
		const bool lit = (which == 0 && s.layer == 1) || (which == 1 && s.layer == 2);
		panel(at(x, y), at(x + actionW, y + key - 10), focused ? t.accent : lit ? t.accentSoft : t.panelHigh, 12);
		textCentred(at(x + actionW * 0.5f, y + 22), focused ? theme().onAccent : t.text, actions[which], Bold, 24);
	}

	// The pad.
	const auto type = [&](char letter) {
		if (s.text.size() < 64)
		{
			s.text.push_back(letter);
			s.typedAt = clock();
			sound::play(sound::Key);
		}
	};
	const auto erase = [&] {
		if (!s.text.empty())
		{
			s.text.pop_back();
			sound::play(sound::Key);
		}
	};
	const auto finish = [&] {
		const std::string result = s.text;
		const std::function<void(const std::string&)> done = s.done;
		deferred = [result, done] {
			pop();
			if (done)
				done(result);
		};
	};
	if (nav(Left) && s.column > 0)
		s.column--;
	if (nav(Right) && s.column + 1 < columns)
		s.column++;
	if (nav(Down) && s.row < actionRow)
		s.row++;
	if (nav(Up) && s.row > 0)
		s.row--;
	s.column = std::clamp(s.column, 0, columns - 1);
	if (hit(confirmButton))
	{
		if (s.row < actionRow)
			type(address ? addressKeys[s.row][s.column] : keyLayers[s.layer][s.row][s.column]);
		else
		{
			const int which = std::clamp(s.column * actionCount / columns, 0, actionCount - 1) + (address ? 3 : 0);
			if (which == 0)
				s.layer = s.layer == 1 ? 0 : 1;
			else if (which == 1)
				s.layer = s.layer == 2 ? 0 : 2;
			else if (which == 2)
				type(' ');
			else if (which == 3)
				erase();
			else
				finish();
		}
	}
	else if (hit(Square))
		erase();
	else if (hit(Triangle) && !address)
		type(' ');
	else if (hit(L1) && !address)
		s.layer = s.layer == 1 ? 0 : 1;
	else if (hit(R1) && !address)
		s.layer = s.layer == 2 ? 0 : 2;
	else if (hit(Options))
		finish();
	else if (hit(cancelButton))
	{
		deferred = [] { pop(); };
		consumeInput();
	}
	std::vector<Hint> hints = { { confirmButton, "Type" }, { Square, "Delete" } };
	if (!address)
	{
		hints.push_back({ Triangle, "Space" });
		hints.push_back({ L1, "Capitals" });
		hints.push_back({ R1, "Signs" });
	}
	hints.push_back({ Options, "Done" });
	hints.push_back({ cancelButton, "Cancel" });
	hintBar(hints);
}

// ---------------------------------------------------- the library's options

void libraryOptionsPage(Frame& f)
{
	options::Frontend& o = options::frontend();
	std::vector<Item> items;
	items.push_back(choice("Sort By", o.sort, { "Name", "Last played", "Most played", "Year", "Size" },
			"", [](int i) {
				options::frontend().sort = i;
				libraryChanged();
			}));
	items.push_back(choice("Show", o.filter, { "All games", "Favourites", "Not played yet", "Hidden games" },
			"", [](int i) {
				options::frontend().filter = i;
				libraryChanged();
			}));
	items.push_back(choice("Region", o.regionFilter, { "All", "USA", "Europe", "Japan" },
			"", [](int i) {
				options::frontend().regionFilter = i;
				libraryChanged();
			}));
	{
		// The grid, the list, and the views in space: this title's own and
		// any Aurora layout files in the layouts folder.
		if (f.fresh)
			flowRescan();
		if (f.fresh)
			esdeRescan();
		const std::vector<std::string> names = libraryViewNames();
		Item item = choice("Library View", libraryViewChoice(), names, "", [](int i) { chooseLibraryView(i); });
		items.push_back(item);
	}
	if (o.view == EsdeView)
		items.push_back(action(icon::Paint, "ES-DE Theme Options", "", [] { push(Page::Themes); }));
	items.push_back(toggle("Video Previews", &o.videos, "", [] {
		if (!options::frontend().videos)
			video::stop();
	}));
	items.push_back(action(icon::Sync, "Scan For Games", "", [] {
		scanEverything();
		pop();
	}));
	items.push_back(action(icon::Gear, "Library Settings", "", [] { push(Page::Settings, board::LibraryArea, 0, "area"); }));
	const Item *focused = panelList(f, "Sort and Filter", items, 760, (float)std::min((int)items.size(), 8) * 60 + 10,
			"Favourite or hide a game in its details (Triangle, More); hidden games come back with Show, Hidden "
			"games. Aurora layouts (.cfljson) go in the layouts folder, ES-DE themes in the themes folder.");
	standardHints(focused);
}

// --------------------------------------------------------- choosing a cover

void coverPage(Frame& f)
{
	const library::Game game = detailsGame();
	std::vector<Item> items;
	std::string note;
	static const char *const kinds[covers::KindCount] = { "The box", "The title screen", "A moment of the game" };
	const covers::ChooseState state = covers::chooseState();
	for (int kind = 0; kind < covers::KindCount; kind++)
	{
		Item item = action(icon::Download, kinds[kind], "", [game, kind] { covers::choose(game, kind); },
				state != covers::ChooseWorking && httpAvailable());
		item.confirmHint = "Fetch";
		items.push_back(item);
	}
	items.push_back(action(icon::Undo, "Back to the automatic cover", "", [game] {
		covers::remove(game);
		pop();
	}));
	// What the fetching came to, said once it was asked for from this page.
	static bool asked;
	if (f.fresh)
		asked = false;
	if (state == covers::ChooseWorking)
		asked = true;
	note = !httpAvailable() ? "The console is not on a network: pictures cannot be fetched."
			: state == covers::ChooseWorking ? "Fetching the picture\xe2\x80\xa6"
			: !asked ? "The three pictures are from the libretro thumbnails collection, by the game's file name. A "
			"picture of your own goes in the covers folder as <file name>.png or .jpg."
			: state == covers::ChooseDone ? "The picture is the game's cover now."
			: state == covers::ChooseNotFound ? "The collection has no such picture for this game."
			: "The collection did not answer.";
	const Item *focused = panelList(f, "Cover", items, 760, 4 * 60 + 10, note);
	standardHints(focused);
}

// ------------------------------------------------------------ memory cards

namespace
{
// A card read from its file, kept while the manager looks at it.
struct OpenCard
{
	std::string path;
	memcard::Card card;
	bool ok = false;
	std::string error;
	time_t modified = 0;
};
std::map<std::string, OpenCard> openCards;

OpenCard& openCard(const std::string& path)
{
	OpenCard& entry = openCards[path];
	struct stat st{};
	const bool exists = stat(path.c_str(), &st) == 0;
	if (entry.path.empty() || entry.modified != st.st_mtime)
	{
		entry.path = path;
		entry.modified = exists ? st.st_mtime : 0;
		entry.error.clear();
		entry.ok = memcard::load(path, entry.card, &entry.error);
	}
	return entry;
}

std::string savesDir()
{
	return host::cardsFolder();
}

std::string importDir()
{
	return rootDir + "memcards/import/";
}

std::string exportDir()
{
	return rootDir + "memcards/export/";
}

// The emulator's cards: one for each game that saved, named after the game.
std::vector<std::string> cardFiles()
{
	std::vector<std::string> cards;
	for (const std::string& name : filesIn(savesDir()))
		if (extension(name) == ".mcd")
			cards.push_back(name);
	return cards;
}

// "Some Game (Europe)_1.mcd" is "Some Game (Europe)", in slot 1.
std::string cardLabel(const std::string& file)
{
	std::string name = fileTitle(file);
	if (name.size() > 2 && name[name.size() - 2] == '_' && (name.back() == '1' || name.back() == '2'))
		name = name.substr(0, name.size() - 2) + (name.back() == '2' ? "  (slot 2)" : "");
	return name;
}

std::string cardSummary(const OpenCard& open)
{
	if (!open.ok)
		return "Not a card";
	const int saves = (int)open.card.saves.size();
	return format("%d save%s  \xc2\xb7  %d of 15 blocks free", saves, saves == 1 ? "" : "s", open.card.freeBlocks);
}

// A name for a file put out, with nothing in it a file name cannot have.
std::string safeName(std::string name)
{
	for (char& c : name)
		if (c == '/' || c == '\\' || c == ':' || c == '?' || c == '*' || c == '"' || c == '<' || c == '>' || c == '|'
				|| (unsigned char)c < 32)
			c = '_';
	return name;
}

Image saveIcon(const std::string& cardPath, const memcard::Save& save)
{
	if (save.icon.empty() || save.icon[0].size() != 256)
		return {};
	// The frames of its icon, a few a second, as the PlayStation shows them.
	const size_t frame = motion() == MotionOff ? 0 : (size_t)(clock() * 3.0) % save.icon.size();
	if (save.icon[frame].size() != 256)
		return {};
	return imageFromPixels(format("%s#%d#%d", cardPath.c_str(), save.firstBlock, (int)frame), save.icon[frame].data(), 16,
			16, 4);
}

// A new copy's name in a card's backups folder (ending in '/'): the time, and
// a number after it when a copy of that second is there already (two changes
// in one second kept one copy, the other written over it).
std::string newCopyPath(const std::string& folder)
{
	char stamp[32];
	const time_t t = time(nullptr) + localTimeOffset();
	struct tm tm;
	gmtime_r(&t, &tm);
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
	std::string path = folder + stamp + ".mcd";
	struct stat st;
	for (int n = 2; stat(path.c_str(), &st) == 0 && n < 100; n++)
		path = folder + stamp + "_" + std::to_string(n) + ".mcd";	// after the first in order
	return path;
}

// The copies kept of a card, the newest first.
std::vector<std::string> cardCopies(const std::string& cardPath)
{
	std::vector<std::string> copies;
	for (const std::string& name : filesIn(savesDir() + "backups/" + fileTitle(cardPath)))
		if (extension(name) == ".mcd")
			copies.push_back(name);
	std::reverse(copies.begin(), copies.end());
	return copies;
}

// "20261006-183000.mcd" for the screen.
std::string copyLabel(const std::string& name)
{
	if (name.size() >= 15 && name[8] == '-')
		return name.substr(0, 4) + "-" + name.substr(4, 2) + "-" + name.substr(6, 2) + "  " + name.substr(9, 2) + ":"
				+ name.substr(11, 2);
	return fileTitle(name);
}
}

void cardsPage(Frame& f)
{
	std::vector<Item> items;
	const std::vector<std::string> cards = cardFiles();
	if (!cards.empty())
		items.push_back(header("MEMORY CARDS"));
	for (const std::string& name : cards)
	{
		const std::string path = savesDir() + name;
		const OpenCard& open = openCard(path);
		Item item;
		item.icon = icon::Card;
		item.label = cardLabel(name);
		item.value = cardSummary(open);
		item.info = name + "\n\nThe card of this game: the emulator keeps one for each game, in " + shownRoot()
				+ "data/saves, and makes it when the game first runs.";
		if (!open.ok)
			item.info += "\n\n" + open.error;
		item.enabled = open.ok;
		item.confirmHint = "Open";
		item.activate = [path] { push(Page::Card, 0, 0, path); };
		items.push_back(item);
	}
	// What was put in the import folder: whole cards, and single saves.
	std::vector<Item> incoming;
	for (const std::string& name : filesIn(importDir()))
	{
		const std::string path = importDir() + name;
		const int kind = memcard::kindOf(path, fileSize(path));
		if (kind == 0)
			continue;
		Item item;
		item.icon = kind == 1 ? icon::Card : icon::Save;
		item.label = name;
		if (kind == 1)
		{
			const OpenCard& open = openCard(path);
			item.value = cardSummary(open);
			item.enabled = open.ok;
			item.info = "A memory card from somewhere else. Open it to copy its saves to your cards.";
			if (!open.ok)
				item.info += "\n\n" + open.error;
			item.confirmHint = "Open";
			item.activate = [path] { push(Page::Card, 1, 0, path); };
		}
		else
		{
			item.value = "A single save";
			item.info = "One save as a file. Choose the card it goes on.";
			item.confirmHint = "Put on a card";
			item.activate = [path] { push(Page::CardPick, 0, 1, path); };
			item.enabled = !cards.empty();
		}
		incoming.push_back(item);
	}
	if (!incoming.empty())
	{
		items.push_back(header("TO BRING IN"));
		items.insert(items.end(), incoming.begin(), incoming.end());
	}
	if (items.empty())
	{
		const Theme& t = theme();
		const float W = unitsWide(), H = unitsHigh();
		text(at(64, 40), t.text, "Memory cards", Title, 44);
		panel(at(64, 128), at(W - 64, H - 88), t.panel, 16);
		textCentred(at(W * 0.5f, H * 0.36f), withAlpha(t.accent, 0.8f), icon::Card, Title, 72);
		textCentred(at(W * 0.5f, H * 0.36f + 110), t.text, "No memory card yet", Bold, 32);
		const std::string hint = "A game's card is made when the game first runs. Cards and saves from elsewhere go in "
				+ shownRoot() + "memcards/import, and are then listed here.";
		const float w = std::min(toUnits(measure(hint, Body, 24).x), 1100.f);
		textWrapped(at((W - w) * 0.5f, H * 0.36f + 170), px(1100), t.dim, hint, Body, 24);
		hintBar({ { cancelButton, "Back" } });
		return;
	}
	const Item *focused = menuPage(f, "Memory cards", "", items, 1000);
	standardHints(focused);
}

void cardPage(Frame& f)
{
	const std::string path = f.s;
	const bool incoming = f.a == 1;
	OpenCard& open = openCard(path);
	std::vector<Item> items;
	if (!open.ok)
	{
		deferred = [error = open.error] {
			pop();
			message("The card could not be read", error);
		};
		return;
	}
	if (!open.card.saves.empty())
		items.push_back(header(format("SAVES   %d of 15 blocks free", open.card.freeBlocks)));
	for (const memcard::Save& save : open.card.saves)
	{
		Item item;
		item.picture = saveIcon(path, save);
		item.label = save.title.empty() ? save.fileName : save.title;
		item.value = format("%d block%s", save.blocks, save.blocks == 1 ? "" : "s");
		item.info = (save.serial.empty() ? save.fileName : save.serial + "\n" + save.fileName)
				+ format("\n\n%d of the card's 15 blocks.", save.blocks);
		const int block = save.firstBlock;
		const std::string fileName = safeName(save.fileName);
		item.menu = true;
		item.choices = { "Copy to another card", "Put out as a file" };
		if (!incoming)
			item.choices.push_back("Delete");
		item.confirmHint = "Copy, put out" + std::string(incoming ? "" : ", delete");
		item.choose = [path, block, fileName, title = item.label](int what) {
			if (what == 0)
				push(Page::CardPick, block, 0, path);
			else if (what == 1)
			{
				makeDir(exportDir());
				OpenCard& card = openCard(path);
				const std::string out = exportDir() + fileName + ".mcs";
				if (card.ok && memcard::exportSave(card.card, block, out))
					inform("Put out as a file", title + " is in " + shownRoot() + "memcards/export as " + fileName
							+ ".mcs, a form other emulators and card tools read.");
				else
					message("The save was not put out", "The file could not be written.");
			}
			else
				push(Page::Confirm, 0, 0, "Delete this save?", title + " is removed from the card. A copy of the card as it "
						"is now is kept first (Settings, Console, Memory Card Backups).", [path, block] {
					OpenCard& card = openCard(path);
					if (!card.ok)
						return;
					// The card as it was, among its copies; without that copy
					// nothing is deleted.
					const std::string folder = savesDir() + "backups/" + fileTitle(path);
					makeDir(folder);
					if (!memcard::save(newCopyPath(folder + "/"), card.card))
					{
						message("The save was not deleted", "A copy of the card could not be kept first (" + folder + ").");
						return;
					}
					if (!memcard::remove(card.card, block) || !memcard::save(path, card.card))
						message("The save was not deleted", "The card could not be written.");
					openCards.erase(path);
				});
		};
		items.push_back(item);
	}
	if (open.card.saves.empty())
		items.push_back(fact("Nothing is saved on this card", "", "The card is empty."));
	if (!incoming)
	{
		items.push_back(header("THE CARD"));
		const std::vector<std::string> copies = cardCopies(path);
		{
			Item item;
			item.icon = icon::Undo;
			item.label = "Go back to an earlier copy";
			item.info = "A copy of the card is kept each time it has changed when its game closes, and before a save is "
					"deleted here. Going back to one replaces the card with it; the card as it is now is kept as a copy "
					"first.";
			item.enabled = !copies.empty();
			item.value = copies.empty() ? "None kept" : format("%d kept", (int)copies.size());
			item.menu = true;
			for (const std::string& copy : copies)
				item.choices.push_back(copyLabel(copy));
			item.choose = [path, copies](int index) {
				if (index < 0 || index >= (int)copies.size())
					return;
				const std::string folder = savesDir() + "backups/" + fileTitle(path) + "/";
				memcard::Card earlier;
				std::string error;
				if (!memcard::load(folder + copies[(size_t)index], earlier, &error))
				{
					message("The copy could not be read", error);
					return;
				}
				OpenCard& card = openCard(path);
				if (card.ok && !memcard::save(newCopyPath(folder), card.card))
				{
					message("The card was not changed", "A copy of the card as it is now could not be kept first.");
					return;
				}
				if (!memcard::save(path, earlier))
					message("The card was not changed", "The card could not be written.");
				openCards.erase(path);
			};
			items.push_back(item);
		}
		items.push_back(action(icon::Upload, "Put the whole card out as a file", "A copy of the card in " + shownRoot()
				+ "memcards/export, to take to another emulator or to keep.", [path] {
					makeDir(exportDir());
					OpenCard& card = openCard(path);
					const std::string name = safeName(fileTitle(path)) + ".mcd";
					if (card.ok && memcard::save(exportDir() + name, card.card))
						inform("Put out as a file", "The card is in " + shownRoot() + "memcards/export as " + name + ".");
					else
						message("The card was not put out", "The file could not be written.");
				}));
	}
	const Item *focused = menuPage(f, incoming ? baseName(path) : cardLabel(baseName(path)), cardSummary(open), items, 1000);
	standardHints(focused);
}

void cardPickPage(Frame& f)
{
	const std::string from = f.s;
	const int block = f.a;
	const bool single = f.b == 1;
	std::vector<Item> items;
	for (const std::string& name : cardFiles())
	{
		const std::string path = savesDir() + name;
		if (path == from)
			continue;
		const OpenCard& open = openCard(path);
		Item item;
		item.icon = icon::Card;
		item.label = cardLabel(name);
		item.value = cardSummary(open);
		item.enabled = open.ok;
		item.confirmHint = "Put it here";
		item.activate = [from, path, block, single] {
			OpenCard& target = openCard(path);
			std::string error;
			bool ok = false;
			if (!target.ok)
				error = "The card could not be read.";
			else if (single)
				ok = memcard::importSave(target.card, from, &error);
			else
			{
				OpenCard& source = openCard(from);
				ok = source.ok && memcard::copy(source.card, block, target.card, &error);
			}
			if (ok && !memcard::save(path, target.card))
			{
				ok = false;
				error = "The card could not be written.";
			}
			openCards.erase(path);
			pop();
			if (ok)
				inform("The save is on the card", "It is on " + cardLabel(baseName(path)) + " now.");
			else
				message("The save was not copied", error.empty() ? std::string("It could not be copied.") : error);
		};
		items.push_back(item);
	}
	if (items.empty())
		items.push_back(fact("There is no other card", "", "A game's card is made when the game first runs."));
	const Item *focused = menuPage(f, "Which card?", single ? baseName(from) : "", items, 1000);
	standardHints(focused);
}

// ------------------------------------------------------------ the button map

namespace
{
const char *const playStationButtons[16] = { "Cross", "Square", "Select", "Start", "D-pad up", "D-pad down", "D-pad left",
		"D-pad right", "Circle", "Triangle", "L1", "R1", "L2", "R2", "L3", "R3" };
const char *const padButtonNames[17] = { "Cross", "Square", "Touch pad, left half", "Touch pad, right half", "D-pad up",
		"D-pad down", "D-pad left", "D-pad right", "Circle", "Triangle", "L1", "R1", "L2", "R2", "L3", "R3", "OPTIONS" };
// The names of what can open the menu (options::Frontend::menuKey).
const char *const menuKeyNames[4] = { "OPTIONS", "Touch pad, left half", "Touch pad, right half", "OPTIONS, held" };
// The order they are listed in: the four shapes, the shoulders, the rest.
const int buttonOrder[16] = { 0, 8, 1, 9, 10, 11, 12, 13, 14, 15, 2, 3, 4, 5, 6, 7 };
}

void buttonsPage(Frame& f)
{
	options::Frontend& o = options::frontend();
	std::vector<Item> items;
	items.push_back(header("THE PLAYSTATION'S BUTTONS"));
	for (const int target : buttonOrder)
	{
		Item item;
		item.label = playStationButtons[target];
		for (int source = 0; source < 17; source++)
			item.choices.push_back(padButtonNames[source]);
		item.choices.push_back("Nothing");
		item.current = o.remap[target] < 0 ? 17 : o.remap[target];
		const bool turbo = (o.turbo & (1u << target)) != 0;
		item.value = item.choices[(size_t)item.current] + (turbo ? "   \xc2\xb7   turbo" : "");
		item.mark = o.remap[target] != target ? 1 : 0;
		item.info = std::string("Which button of the pad presses the PlayStation's ") + playStationButtons[target]
				+ ". Square switches turbo for it: held, it is then pressed again and again by itself. The button that "
				"opens the menu (" + menuKeyNames[std::clamp(o.menuKey, 0, 3)] + ", \"The menu opens with\" below) "
				"is the menu's only, unless it is OPTIONS held.";
		item.choose = [target](int index) {
			options::frontend().remap[target] = index >= 17 ? -1 : index;
			options::saveFrontend();
		};
		// Turbo is for buttons a game wants hammered, not for directions.
		if (target < 4 || target > 7)
		{
			item.alt = [target] {
				options::frontend().turbo ^= 1u << target;
				options::saveFrontend();
			};
			item.altHint = turbo ? "Turbo off" : "Turbo on";
		}
		items.push_back(item);
	}
	items.push_back(header("THE MENU"));
	items.push_back(choice("The menu opens with", o.menuKey, { menuKeyNames[0], menuKeyNames[1], menuKeyNames[2],
			"OPTIONS, held for a second" },
			"The button that opens PSSwanStation's menu over a game and, held, is the shortcuts' key; the game does not "
			"see it, so OPTIONS can press a PlayStation button once a half of the touch pad opens the menu. Held for a "
			"second: OPTIONS stays a button the game can have too, and there are no shortcuts. A USB controller's "
			"PS or Guide button is its OPTIONS, and its Select and Start the touch pad's halves.",
			[](int i) { options::frontend().menuKey = i; }));
	items.push_back(header("TURBO"));
	items.push_back(choice("Turbo speed", o.turboRate, { "7 a second", "10 a second", "15 a second" },
			"How fast a button with turbo is pressed while it is held.", [](int i) { options::frontend().turboRate = i; }));
	items.push_back(action(icon::Undo, "Back to the usual", "Every button is itself again, none has turbo, and OPTIONS "
			"opens the menu.", [] {
		options::Frontend& o = options::frontend();
		for (int i = 0; i < 16; i++)
			o.remap[i] = i;
		o.turbo = 0;
		o.menuKey = 0;
		options::saveFrontend();
	}));
	const Item *focused = menuPage(f, "Buttons", "for every player, in every game", items, 900);
	standardHints(focused);
}

// ---------------------------------------------------------- RetroAchievements

void achievementsPage(Frame& f)
{
	const achievements::Summary summary = achievements::summary();
	std::vector<Item> items;
	if (!summary.loggedIn)
		items.push_back(fact(summary.loggingIn ? "Signing in\xe2\x80\xa6" : "Not signed in", "",
				"Sign in under Settings, RetroAchievements, Account."));
	else if (summary.gameLoading)
		items.push_back(fact("Asking RetroAchievements about this disc\xe2\x80\xa6", "", ""));
	else if (!summary.gameLoaded)
		items.push_back(fact("This disc has no achievements", "", summary.lastError.empty()
				? std::string("RetroAchievements does not know this disc: achievements are made for particular "
				"releases of a game, and this may be another one, or a changed image.") : summary.lastError));
	else
	{
		const std::vector<achievements::Achievement> list = achievements::list();
		for (int pass = 0; pass < 2; pass++)
		{
			const bool earned = pass == 1;
			bool any = false;
			for (const achievements::Achievement& a : list)
				any = any || a.unlocked == earned;
			if (!any)
				continue;
			items.push_back(header(earned ? "EARNED" : "TO EARN"));
			for (const achievements::Achievement& a : list)
			{
				if (a.unlocked != earned)
					continue;
				Item item;
				if (!a.badge.empty())
					item.picture = image(a.badge);
				if (item.picture.id == nullptr)
					item.icon = earned ? icon::Trophy : icon::Lock;
				item.label = a.title + (a.unofficial ? "   (unofficial)" : "");
				item.value = !a.progress.empty() && !earned ? a.progress : format("%d", a.points);
				item.info = a.description + format("\n\n%d point%s", a.points, a.points == 1 ? "" : "s");
				if (!a.progress.empty() && !earned)
					item.info += "  \xc2\xb7  " + a.progress;
				if (earned && !a.unlockedWhen.empty())
					item.info += "  \xc2\xb7  earned " + a.unlockedWhen;
				items.push_back(item);
			}
		}
		const std::vector<achievements::Leaderboard> boards = achievements::leaderboards();
		if (!boards.empty())
			items.push_back(header("LEADERBOARDS"));
		for (const achievements::Leaderboard& board : boards)
		{
			Item item;
			item.icon = icon::List;
			item.label = board.title;
			item.value = board.tracking ? board.value : board.best;
			item.info = board.description + (board.tracking ? "\n\nAn attempt is running." : "");
			items.push_back(item);
		}
	}
	std::string subtitle;
	if (summary.gameLoaded)
		subtitle = format("%d of %d  \xc2\xb7  %d of %d points", summary.unlocked, summary.total, summary.points,
				summary.totalPoints) + (summary.hardcore ? "  \xc2\xb7  hardcore" : "");
	const Item *focused = menuPage(f, "Achievements", subtitle, items, 1000);
	if (summary.gameLoaded && !summary.richPresence.empty())
	{
		const Theme& t = theme();
		textFit(at(64, unitsHigh() - 82), px(1000), t.faint, summary.richPresence, Body, 20);
	}
	hintBar({ { cancelButton, "Back" } });
	(void)focused;
}

namespace
{
// What was typed for signing in; the password is forgotten once it is sent.
std::string accountUser, accountPassword;
}

void accountPage(Frame& f)
{
	const achievements::Summary summary = achievements::summary();
	std::vector<Item> items;
	if (f.fresh && accountUser.empty())
		accountUser = host::achievementsUser();
	if (summary.loggedIn)
	{
		items.push_back(fact("Signed in as", summary.user, format("%s, with %d points.", summary.user.c_str(),
				summary.userPoints)));
		items.push_back(action(icon::Power, "Sign out", "This console forgets the account. Signing in again needs "
				"the password.", [] {
					host::achievementsLogout();
					accountPassword.clear();
				}));
	}
	else
	{
		Item user = action(icon::User, "User name", "Your name at retroachievements.org.", [] {
			askText("User name", accountUser, false, false, [](const std::string& text) { accountUser = trim(text); });
		});
		user.value = accountUser.empty() ? "Not set" : accountUser;
		user.confirmHint = "Type";
		items.push_back(user);
		Item password = action(icon::Lock, "Password", "Typed once: the server answers with a key, and the key is what "
				"this console keeps (" + shownRoot() + "data/retroachievements.cfg), not the password.", [] {
			askText("Password", "", true, false, [](const std::string& text) { accountPassword = text; });
		});
		password.value = accountPassword.empty() ? "Not typed" : std::string(accountPassword.size(), '*');
		password.confirmHint = "Type";
		items.push_back(password);
		Item sign = action(icon::Check, summary.loggingIn ? "Signing in\xe2\x80\xa6" : "Sign in",
				!httpAvailable() ? "The console is not on a network."
				: summary.lastError.empty() ? "Asks RetroAchievements with the name and the password above."
				: summary.lastError, [] {
					host::achievementsLogin(accountUser, accountPassword);
					accountPassword.clear();
				}, !summary.loggingIn && !accountUser.empty() && !accountPassword.empty() && httpAvailable());
		items.push_back(sign);
	}
	const Item *focused = menuPage(f, "RetroAchievements account", "", items, 900);
	standardHints(focused);
}

// ------------------------------------------------------------------ netplay

void netplayPage(Frame& f)
{
	const Theme& t = theme();
	const netplay::State state = netplay::state();
	const bool busy = netplay::active();
	// Both are there and the host's state is on its way: back to the game,
	// where the rest happens.
	if (busy && (state == netplay::State::Syncing || state == netplay::State::Playing) && f.a == 1)
	{
		deferred = [] { resume(); };
		return;
	}
	std::vector<Item> items;
	std::string subtitle;
	if (!busy)
	{
		f.a = 0;
		const std::string why = state == netplay::State::Failed || state == netplay::State::Ended ? netplay::error() : "";
		items.push_back(action(icon::Server, "Host this game", "This console waits for the other player, who joins it by "
				"its address. The host is player 1.", [] {
					if (host::netplayHost())
					{
						if (!stack.empty())
							stack.back().a = 1;
					}
					else
						message("Netplay did not start", netplay::error().empty()
								? std::string("The game has no serial number to tell the other console.") : netplay::error());
				}, !host::game().serial.empty()));
		items.push_back(action(icon::Network, "Join a game", "Type the address the hosting console shows. This console "
				"is player 2.", [] {
					askText("The host's address", "192.168.", false, true, [](const std::string& address) {
						if (address.empty())
							return;
						if (host::netplayJoin(address))
						{
							if (!stack.empty())
								stack.back().a = 1;
						}
						else
							message("Netplay did not start", netplay::error().empty() ? std::string("That is not an address.")
									: netplay::error());
					});
				}, !host::game().serial.empty()));
		items.push_back(choice("Input delay", options::frontend().netplayDelay - 1,
				{ "1 frame", "2 frames", "3 frames", "4 frames", "5 frames", "6 frames" },
				"How long after a button is pressed the game sees it. Both consoles wait this long so that each has "
				"the other's buttons in time: two frames suit a home network, more a slower one. The host's is used.",
				[](int i) { options::frontend().netplayDelay = i + 1; }));
		items.push_back(fact("How it works", "", "Both consoles run the same game, from the same state, and send each "
				"other only what the players press. For that they need the same disc (the same serial number), the same "
				"BIOS, and this build of PSSwanStation; the host's emulator settings are used on both. Memory cards "
				"and cheats are out while it lasts, and so are save states, fast forward and rewind. Should the two "
				"drift apart, the host's state is sent again.\n\nAn experiment: tried between two PCs, not yet "
				"between two consoles."));
		if (!why.empty())
			subtitle = why;
	}
	else if (state == netplay::State::Playing || state == netplay::State::Syncing)
	{
		items.push_back(fact("Playing", netplay::hosting() ? "You are player 1 (host)" : "You are player 2",
				"The game goes on when this menu is closed; the other player waits meanwhile."));
		const int ping = netplay::ping();
		items.push_back(fact("There and back", ping >= 0 ? format("%d ms", ping) : "Not known yet"));
		items.push_back(fact("Brought back in step", format("%u time%s", netplay::resyncs(), netplay::resyncs() == 1 ? "" : "s"),
				"How often the two consoles had drifted apart and the host's state was sent again."));
		items.push_back(action(icon::Power, "Leave netplay", "The game goes on, on this console alone.", [] {
			host::netplayStop();
			pop();
		}));
	}
	else
	{
		const std::string address = netplay::localAddress();
		if (state == netplay::State::Listening)
			items.push_back(fact("Waiting for the other player", address.empty() ? "Address not known" : address,
					address.empty() ? std::string("This console's address on the network could not be found: look it up in the "
					"console's network settings and tell it to the other player.")
					: "Tell the other player this address: " + address + ". They choose Join a game and type it."));
		else
			items.push_back(fact(state == netplay::State::Connecting ? "Reaching the host\xe2\x80\xa6"
					: "Comparing the two games\xe2\x80\xa6", "", ""));
		items.push_back(action(icon::Cross, "Stop", "", [] { host::netplayStop(); }));
	}
	const Item *focused = menuPage(f, "Netplay", subtitle, items, 800);
	if (busy && state == netplay::State::Listening)
	{
		// The address, large, for reading out.
		const std::string address = netplay::localAddress();
		const float left = 64 + 800 + 24;
		if (!address.empty())
			textCentred(at(left + (unitsWide() - 64 - left) * 0.5f, 300), t.accent, address, Huge, 72);
	}
	standardHints(focused);
	if (f.picker < 0 && hit(cancelButton))
	{
		// Stepping back from a session that has not begun ends it.
		if (busy && state != netplay::State::Playing && state != netplay::State::Syncing)
			host::netplayStop();
		deferred = [] { pop(); };
		consumeInput();
	}
	else if (hit(Options) && host::running())
		deferred = [] { resume(); };
}

// ------------------------------------------------------------- what's new

namespace
{
// Moves a box of text `contentH` units high, shown between y0 and y1, with the
// pad: Up and Down (or the left stick) and the right stick scroll it smoothly,
// L1 and R1 by a page. Draws a bar at x1 when it does not all fit. The offset,
// in units.
float scrollBox(Frame& f, float y0, float y1, float x1, float contentH)
{
	const float viewH = y1 - y0;
	const float most = std::max(contentH - viewH, 0.f);
	static double last;
	const double t = clock();
	const float dt = std::clamp((float)(t - last), 0.f, 0.1f);
	last = t;
	float speed = 0;
	if (in.held & Down)
		speed += 900;
	if (in.held & Up)
		speed -= 900;
	for (int i = 0; i < MaxPads; i++)
	{
		const Pad& p = pad(i);
		if (p.connected && std::fabs(p.ry) > 0.2f)
			speed += p.ry * 1400;
	}
	float target = f.scrollTarget + speed * dt;
	if (hit(R1))
		target += viewH * 0.85f;
	if (hit(L1))
		target -= viewH * 0.85f;
	f.scrollTarget = std::clamp(target, 0.f, most);
	f.scroll = f.fresh ? f.scrollTarget : approach(f.scroll, f.scrollTarget, 20.f);
	f.fresh = false;
	if (most > 0)
	{
		const Theme& th = theme();
		const float barH = std::max(viewH * viewH / contentH, 40.f);
		const float barY = y0 + (viewH - barH) * (f.scroll / most);
		panel(at(x1 - 8, y0), at(x1, y1), withAlpha(th.faint, 0.35f), 4);
		panel(at(x1 - 8, barY), at(x1, barY + barH), th.accent, 4);
	}
	return f.scroll;
}

// CHANGELOG.txt, as the title folder has it, read into lines to draw.
struct News
{
	enum Kind { Build, Section, Bullet, Note };
	struct Line
	{
		Kind kind;
		std::string text;
		int section = 0;	// 1 added, 2 changed, 3 fixed
	};
	std::vector<Line> lines;
	int builds = 0, added = 0, changed = 0, fixed = 0, other = 0;
};

// The builds after `after` (every build when it is 0), up to this one.
News readNews(int after)
{
	News news;
	std::vector<uint8_t> bytes;
	if (!readFile(appDir + "CHANGELOG.txt", bytes))
		return news;
	const std::string all(bytes.begin(), bytes.end());
	bool keep = false;
	int section = 0;
	size_t at = 0;
	while (at < all.size())
	{
		size_t end = all.find('\n', at);
		if (end == std::string::npos)
			end = all.size();
		std::string line = all.substr(at, end - at);
		at = end + 1;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.compare(0, 6, "Build ") == 0)
		{
			const int build = atoi(line.c_str() + 6);
			keep = build > 0 && build <= BuildNumber && (after <= 0 || build > after);
			section = 0;
			if (keep)
			{
				news.lines.push_back({ News::Build, line });
				news.builds++;
			}
			continue;
		}
		const std::string bare = trim(line);
		if (!keep || bare.empty())
			continue;
		if (line.compare(0, 4, "    ") == 0 && !news.lines.empty() && news.lines.back().kind == News::Bullet)
			news.lines.back().text += " " + bare;
		else if (bare == "Added" || bare == "Changed" || bare == "Fixed")
		{
			section = bare == "Added" ? 1 : bare == "Changed" ? 2 : 3;
			news.lines.push_back({ News::Section, bare, section });
		}
		else if (bare.compare(0, 2, "- ") == 0)
		{
			news.lines.push_back({ News::Bullet, bare.substr(2), section });
			(section == 1 ? news.added : section == 2 ? news.changed : section == 3 ? news.fixed : news.other)++;
		}
		else
			news.lines.push_back({ News::Note, bare });
	}
	return news;
}

std::string newsSummary(const News& news)
{
	std::string summary;
	const auto add = [&summary](int count, const char *what) {
		if (count == 0)
			return;
		if (!summary.empty())
			summary += "  \xc2\xb7  ";
		summary += format("%d %s", count, what);
	};
	add(news.added, "added");
	add(news.changed, "changed");
	add(news.fixed, "fixed");
	add(news.other, news.added + news.changed + news.fixed != 0 ? "more" : "changes");
	return summary;
}
}

void whatsNewPage(Frame& f)
{
	const Theme& t = theme();
	const float W = unitsWide(), H = unitsHigh();
	static News news;
	static int readFor = -1;
	if (readFor != f.a)
	{
		news = readNews(f.a);
		readFor = f.a;
	}
	text(at(64, 40), t.text, "What's new", Title, 44);
	std::string subtitle;
	if (f.a > 0)
		subtitle = BuildNumber - f.a == 1 ? format("Build %d, since build %d", BuildNumber, f.a)
				: format("Builds %d to %d, since build %d", f.a + 1, BuildNumber, f.a);
	else
		subtitle = format("Every build, newest first. This is build %d.", BuildNumber);
	const std::string summary = newsSummary(news);
	if (!summary.empty())
		subtitle += "  \xe2\x80\x94  " + summary;
	textFit(at(66, 100), px(W - 140), t.dim, subtitle, Body, 24);

	const float x0 = 64, x1 = W - 64, top = 150, bottom = H - 88;
	panel(at(x0, top), at(x1, bottom), t.panel, 16);
	const float inset = 28, y0 = top + inset, y1 = bottom - inset;
	const float tx = x0 + 48, bulletX = tx + 34, tw = x1 - 40 - bulletX;
	const ImU32 sectionColour[4] = { t.accent, t.good, t.accent, IM_COL32(240, 190, 90, 255) };
	const ImU32 body = theme().text;

	// Heights first, in units, so the box knows how far it scrolls.
	std::vector<float> heights(news.lines.size());
	float total = 0;
	for (size_t i = 0; i < news.lines.size(); i++)
	{
		const News::Line& line = news.lines[i];
		float h = 0;
		switch (line.kind)
		{
		case News::Build: h = (i == 0 ? 0 : 30) + 52; break;
		case News::Section: h = 40; break;
		case News::Bullet: h = toUnits(wrappedHeight(line.text, px(tw), Body, 24)) + 12; break;
		case News::Note: h = toUnits(wrappedHeight(line.text, px(tw + 34), Body, 22)) + 14; break;
		}
		heights[i] = h;
		total += h;
	}
	const float scroll = scrollBox(f, y0, y1, x1 - 20, total);

	draw()->PushClipRect(at(x0, y0), at(x1 - 24, y1), true);
	if (news.lines.empty())
		textWrapped(at(tx, y0 + 16), px(x1 - x0 - 96), t.dim, f.a > 0 ? "Nothing is listed for this build."
				: "The list of changes (CHANGELOG.txt) is missing from the title's folder.", Body, 24);
	float y = y0 - scroll;
	for (size_t i = 0; i < news.lines.size(); i++)
	{
		const News::Line& line = news.lines[i];
		const float h = heights[i];
		if (y + h >= y0 && y <= y1)
			switch (line.kind)
			{
			case News::Build:
			{
				const float ly = y + (i == 0 ? 0 : 30);
				text(at(tx, ly), t.text, line.text, Bold, 34);
				if (i != 0)
					panel(at(tx, y + 10), at(x1 - 72, y + 12), withAlpha(t.faint, 0.4f), 1);
				break;
			}
			case News::Section:
				panel(at(tx, y + 12), at(tx + 6, y + 30), sectionColour[line.section], 3);
				text(at(tx + 18, y + 10), sectionColour[line.section], line.text == "Added" ? "ADDED"
						: line.text == "Changed" ? "CHANGED" : "FIXED", Bold, 20);
				break;
			case News::Bullet:
				text(at(tx + 10, y), sectionColour[line.section], "\xe2\x80\xa2", Bold, 24);
				textWrapped(at(bulletX, y), px(tw), body, line.text, Body, 24);
				break;
			case News::Note:
				textWrapped(at(tx, y + 2), px(tw + 34), t.dim, line.text, Body, 22);
				break;
			}
		y += h;
	}
	draw()->PopClipRect();

	std::vector<Hint> hints = { { confirmButton, "OK" } };
	hintBar(hints, total > y1 - y0 ? "Up and Down, or a stick: scroll  \xc2\xb7  L1, R1: a page" : "");
	if (hit(confirmButton))
	{
		deferred = [] { pop(); };
		consumeInput();
	}
}

// ------------------------------------------------------------------ updates

void updatePage(Frame& f)
{
	const Theme& t = theme();
	const float W = unitsWide(), H = unitsHigh();
	const update::Status status = update::status();
	if (f.fresh)
	{
		f.fresh = false;
		if (status.state == update::State::Idle || status.state == update::State::UpToDate
				|| status.state == update::State::NoRelease || status.state == update::State::Failed)
			update::check();
	}
	text(at(64, 40), t.text, "Update", Title, 44);
	const float x0 = 64, x1 = W - 64, top = 128, bottom = H - 88;
	panel(at(x0, top), at(x1, bottom), t.panel, 16);
	const float tx = x0 + 48, tw = x1 - x0 - 96;
	float y = top + 44;
	const auto line = [&](const std::string& value, ImU32 colour, Font font, float size) {
		y += toUnits(textWrapped(at(tx, y), px(tw), colour, value, font, size)) + 14;
	};
	std::vector<Hint> hints;
	std::string hintText = format("Releases: github.com/%s/PSSwanStation", Developer);
	bool leave = hit(cancelButton);
	switch (status.state)
	{
	case update::State::Idle:
	case update::State::Checking:
		line("Asking the releases page\xe2\x80\xa6", t.text, Bold, 30);
		progressBar(at(tx, y + 10), at(tx + std::min(tw, 600.f), y + 22), -1.f);
		break;
	case update::State::UpToDate:
		line(format("This is the newest build (%d).", BuildNumber), t.text, Bold, 30);
		line(status.reinstall ? "Nothing to do. Should the title's files have come to harm, Square fetches this build "
				"again and puts it in place; your games, saves, states, covers and settings stay as they are."
				: "Nothing to do.", t.dim, Body, 24);
		if (status.reinstall)
		{
			hints.push_back({ Square, "Install again" });
			if (hit(Square))
				update::reinstall();
		}
		break;
	case update::State::NoRelease:
		line("The releases page has no build to fetch yet.", t.text, Bold, 30);
		line(std::string("Builds are published at github.com/Press5elect/PSSwanStation, under Releases. This is build ")
				+ std::to_string(BuildNumber) + ".", t.dim, Body, 24);
		break;
	case update::State::Available:
		line(status.name.empty() ? format("Build %d is out", status.build) : drawable(status.name), t.text, Bold, 30);
		line(format("You have build %d. Updating replaces the program's files only: your games, saves, states, covers "
				"and settings stay as they are.", BuildNumber), t.dim, Body, 24);
		if (status.skipped)
			line("You chose to skip this build: it is not shown in the library's header. It can still be downloaded "
					"here, and a newer build is shown again.", t.dim, Body, 22);
		if (!status.notes.empty())
		{
			y += 10;
			text(at(tx, y), t.accent, "WHAT IS NEW", Bold, 20);
			y += 36;
			// The release's notes are long: they scroll.
			const std::string notes = drawable(status.notes);
			const float boxTop = y, boxBottom = bottom - 30;
			const float notesH = toUnits(wrappedHeight(notes, px(tw - 24), Body, 22));
			const float scroll = scrollBox(f, boxTop, boxBottom, x1 - 24, notesH);
			draw()->PushClipRect(at(tx, boxTop), at(x1 - 30, boxBottom), true);
			textWrapped(at(tx, boxTop - scroll), px(tw - 24), theme().text, notes, Body, 22);
			draw()->PopClipRect();
			if (notesH > boxBottom - boxTop)
				hintText = "Up and Down, or a stick: scroll";
		}
		hints.push_back({ confirmButton, "Download" });
		if (hit(confirmButton))
			update::download();
		// Build 30 (after OGBox 4bd791d): not shown at a start again; a newer
		// build is.
		if (!status.skipped)
		{
			hints.push_back({ Square, "Skip this build" });
			if (hit(Square))
				update::skip();
		}
		break;
	case update::State::Downloading:
	{
		line(format("Downloading build %d", status.build), t.text, Bold, 30);
		const float fraction = status.total != 0 ? (float)((double)status.done / (double)status.total) : -1.f;
		progressBar(at(tx, y + 10), at(tx + std::min(tw, 900.f), y + 26), fraction);
		y += 50;
		std::string how = status.total != 0 ? format("%.1f of %.1f MB", status.done / 1048576.0, status.total / 1048576.0)
				: format("%.1f MB", status.done / 1048576.0);
		if (status.speed > 16384)
			how += format("  \xc2\xb7  %.1f MB/s", status.speed / 1048576.0);
		line(how, t.dim, Body, 24);
		if (leave)
		{
			update::cancel();
			leave = false;
		}
		break;
	}
	case update::State::Verifying:
		line(format(status.rollback ? "Checking the kept build %d\xe2\x80\xa6" : "Checking and unpacking build %d\xe2\x80\xa6",
				status.build), t.text, Bold, 30);
		progressBar(at(tx, y + 10), at(tx + std::min(tw, 600.f), y + 22), -1.f);
		leave = false;
		break;
	case update::State::Ready:
		line(format("Build %d is ready to be put in place", status.build), t.text, Bold, 30);
		line("PSSwanStation closes when it is done. Start it again from the home screen: it is then the new build.",
				t.dim, Body, 24);
		hints.push_back({ confirmButton, "Install and close" });
		if (hit(confirmButton))
		{
			if (update::install())
				f.b = 1;
		}
		break;
	case update::State::Installed:
		line(format(status.rollback ? "Build %d is back in place." : "Build %d is in place.", status.build), t.text, Bold,
				30);
		line("Closing. Start PSSwanStation again from the home screen.", t.dim, Body, 24);
		// The line is on the screen for a moment, then the title closes.
		if (f.b++ > 90)
			quit = true;
		leave = false;
		break;
	case update::State::Failed:
		line(status.rollback ? "Going back did not go through" : "The update did not go through", t.text, Bold, 30);
		// (An error that says what it removed or kept says the rest itself.)
		line(status.error.empty() ? std::string("Nothing was changed.")
				: status.error.find("removed.") != std::string::npos || status.error.find("still kept.") != std::string::npos
				? status.error : status.error + " Nothing was changed.", t.dim,
				Body, 24);
		hints.push_back({ confirmButton, "Ask again" });
		if (hit(confirmButton))
			update::check();
		break;
	}
	// The build kept from before the last update (build 30, after OGBox
	// 4bd791d; the keeping idea after ProsperoEden): put back, asked first.
	if (status.previous > 0 && (status.state == update::State::UpToDate || status.state == update::State::NoRelease
			|| status.state == update::State::Available || status.state == update::State::Failed))
	{
		hints.push_back({ Triangle, format("Go back to build %d", status.previous) });
		if (hit(Triangle))
		{
			const int previous = status.previous;
			const double megabytes = (double)status.previousBytes / 1048576.0;
			deferred = [previous, megabytes] {
				push(Page::Confirm, 0, 0, format("Go back to build %d?", previous),
						format("PSSwanStation puts back build %d, the build it was before the last update (kept in its "
								"folder, %.0f MB), and then closes: start it again from the home screen. Your games, "
								"saves, states, covers and settings stay as they are. The newer build is offered again; "
								"Skip this build keeps it from the header.", previous, megabytes),
						[] { update::goBack(); });
			};
			consumeInput();
		}
	}
	if (status.state != update::State::Installed && status.state != update::State::Verifying)
		hints.push_back({ cancelButton, status.state == update::State::Downloading ? "Stop" : "Back" });
	hintBar(hints, hintText);
	if (leave)
	{
		deferred = [] { pop(); };
		consumeInput();
	}
}

// --------------------------------------------------------------- safe start

void safeStartPage(Frame& f)
{
	std::vector<Item> items;
	items.push_back(action(icon::Play, "Go on as usual", "Nothing is changed.", [] { pop(); }));
	items.push_back(action(icon::Screen, "Display Mode Back To 60 Hz", "Should the screen have stayed dark, or flickered, "
			"after another output was chosen: the console is asked for 59.94 Hz again from the next start, and black "
			"frame insertion is switched off.", [] {
				options::Frontend& o = options::frontend();
				o.displayMode = 0;
				o.blackFrames = false;
				o.pacing = 0;
				options::saveFrontend();
				storage::syncDisplayMode(appDir + "sce_sys/param.json", 0);
				inform("Done", "From the next start the display output is 59.94 Hz. Close PSSwanStation and start it again.");
			}));
	items.push_back(action(icon::Shield, "Stay in the sandbox", "Switches off USB drives, the USB disc drive, USB controllers "
			"and keeping your files outside the title folder, which are what make PSSwanStation leave its sandbox when it "
			"starts. Your files outside stay where they are.", [] {
				options::Frontend& o = options::frontend();
				o.usb = false;
				o.discDrive = false;
				o.usbPads = 0;	// USB controllers too, as the text says: each one makes it leave
				o.sinden = 0;	// and the Sinden Lightgun, read over USB the same way
				o.filesAt = 0;
				options::saveFrontend();
				inform("Done", "From the next start PSSwanStation stays in its sandbox and uses the files in its own folder.");
			}));
	items.push_back(action(icon::Paint, "The interface's settings back to the usual", "Everything under Library, Look, Picture, "
			"Sound and Controls as it was at first: sizes, colours, the button map, the picture's "
			"filters. The emulator's settings and your games' own are kept.", [] {
				const options::Frontend before = options::frontend();
				options::resetFrontend();
				// Where the files are is not an interface setting.
				options::frontend().usb = before.usb;
				options::frontend().discDrive = before.discDrive;
				options::frontend().filesAt = before.filesAt;
				options::frontend().cardsOnShare = before.cardsOnShare;
				options::frontend().coversFromShare = before.coversFromShare;
				options::saveFrontend();
				storage::syncDisplayMode(appDir + "sce_sys/param.json", 0);
				audio::setVolume(options::frontend().volume);
				inform("Done", "The interface's settings are as they were at first.");
			}));
	items.push_back(action(icon::Chip, "The emulator's settings back to the usual", "Every setting of the emulator for all "
			"games (renderer, resolution, enhancements, the console's) as it was at first. What is set for a single "
			"game is kept.", [] {
				options::resetGlobal();
				inform("Done", "The emulator's settings are as they were at first.");
			}));
	standardHints(menuPage(f, "Safe start", f.a == 1 ? "The display output is 60 Hz again from the next start: close "
			"PSSwanStation and start it again" : "L1 and R1 were held while PSSwanStation started", items, 900));
}

// ---------------------------------------------------------- the shortcuts

// ------------------------------------------------- values in the game's memory

namespace
{
uint32_t memoryValue;

// A value typed: decimal, or hexadecimal after 0x.
void askNumber(const std::string& title, uint32_t initial, std::function<void(uint32_t)> done)
{
	askText(title, std::to_string(initial), false, false, [done](const std::string& typed) {
		const std::string clean = trim(typed);
		if (clean.empty())
			return;
		char *end = nullptr;
		const unsigned long value = strtoul(clean.c_str(), &end, 0);
		if (end == clean.c_str())
			return;
		done((uint32_t)value);
	});
}

std::string valueText(uint32_t value, int bytes)
{
	const int digits = bytes * 2;
	return format("%u (0x%0*X)", value, digits, value);
}

// The value kept at the address as an entry of the game's own cheat file,
// switched on.
void makeCheat(uint32_t address, int bytes, uint32_t value, const std::string& name)
{
	const std::string serial = host::game().serial;
	if (serial.empty())
	{
		message("No cheat was made", "This game has no serial number to name its cheat file by.");
		return;
	}
	const std::string folder = rootDir + "cheats";
	makeDir(folder);
	const std::string path = folder + "/" + serial + ".cht";
	std::vector<uint8_t> old;
	readFile(path, old);
	std::string text(old.begin(), old.end());
	if (!text.empty() && text.back() != '\n')
		text += "\n";
	const std::string title = name.empty() ? memsearch::addressText(address) + " = " + std::to_string(value) : name;
	text += "\n[" + title + "]\nType = Gameshark\nActivation = EndFrame\nDescription = Found in the game's memory with "
			"PSSwanStation: " + memsearch::addressText(address) + " kept at " + valueText(value, bytes) + ".\n"
			+ memsearch::gameSharkCode(address, bytes, value) + "\n";
	if (!writeFile(path, text.data(), text.size()))
	{
		message("No cheat was made", "The cheat file " + path + " could not be written.");
		return;
	}
	cheats::loadFor(serial);
	std::vector<cheats::Cheat>& list = cheats::list();
	for (size_t i = 0; i < list.size(); i++)
		if (list[i].name == title && !list[i].patch)
		{
			cheats::setEnabled(i, true);
			break;
		}
	host::addMessage("Cheat made and switched on: " + title, 4.0);
}
}

void memoryPage(Frame& f)
{
	std::vector<Item> items;
	if (!host::running())
	{
		pop();
		return;
	}
	if (host::restricted() || netplay::active())
	{
		items.push_back(fact("Not now", "", host::restricted() ? "RetroAchievements' hardcore mode allows no changes to the "
				"game's memory." : "Netplay keeps both consoles' memory the same, so nothing is changed in it meanwhile."));
		standardHints(menuPage(f, "Memory Search", host::game().title, items, 900));
		return;
	}
	const int bytes = memsearch::size();
	items.push_back(header("Search"));
	items.push_back(choice("Size of the value", bytes == 4 ? 2 : bytes == 2 ? 1 : 0,
			{ "1 byte (0 to 255)", "2 bytes (0 to 65535)", "4 bytes" },
			"How large the number looked for is. Most games keep lives, health and money in one or two bytes. Changing "
			"it starts the search again.", [](int i) { memsearch::setSize(i == 2 ? 4 : i == 1 ? 2 : 1); }));
	{
		Item item;
		item.label = "Value";
		item.value = valueText(memoryValue, bytes);
		item.info = "The number the steps that compare with a value use. Left and Right change it by one; Cross types "
				"it (0x before it for hexadecimal).";
		item.adjust = [](int step) { memoryValue = (uint32_t)((int64_t)memoryValue + step); };
		item.activate = [] { askNumber("The value", memoryValue, [](uint32_t value) { memoryValue = value; }); };
		items.push_back(item);
	}
	items.push_back(action(icon::Search, memsearch::searching() ? "Start again" : "Start a search",
			"Every place in the game's memory becomes a candidate, as it is now. Then play on, and come back to narrow "
			"them: by a value you know (the lives shown), or by what happened (it went down, it stayed the same).",
			[] { memsearch::begin(); }));
	for (int how = 0; how < memsearch::CompareCount; how++)
	{
		const memsearch::Compare compare = (memsearch::Compare)how;
		const bool value = memsearch::compareNeedsValue(compare);
		items.push_back(action(icon::Check, memsearch::compareName(compare),
				value ? "Keeps the candidates that are so against the value above, now."
				: "Keeps the candidates that are so against what they were at the last step (when the search began, or "
				"was last narrowed).", [compare] { memsearch::narrow(compare, memoryValue); },
				memsearch::searching() || value));
	}
	items.push_back(fact("Candidates", memsearch::searching() ? format("%llu", (unsigned long long)memsearch::count())
			: std::string("No search yet"), memsearch::searching() ? format("After %d step%s. A handful left is when to "
			"look at them: each can be watched, set or made a cheat.", memsearch::steps(), memsearch::steps() == 1 ? "" : "s")
			: std::string("Start a search first.")));
	if (memsearch::searching() && memsearch::count() > 0)
	{
		const size_t most = 40;
		items.push_back(header(memsearch::count() > most ? format("The first %zu of them", most) : std::string("Found")));
		for (const memsearch::Result& result : memsearch::results(most))
		{
			Item item;
			item.label = memsearch::addressText(result.address);
			item.value = format("%u  (was %u)", result.value, result.previous);
			item.info = item.label + " holds " + valueText(result.value, bytes) + "; at the last step it held "
					+ valueText(result.previous, bytes) + ".";
			item.menu = true;
			item.choices = { "Watch it", "Set a value", "Make a cheat that keeps this value" };
			const uint32_t address = result.address, now = result.value;
			item.choose = [address, bytes, now](int what) {
				if (what == 0)
					memsearch::addWatch(address, bytes);
				else if (what == 1)
					askNumber("The new value", now, [address, bytes](uint32_t value) { memsearch::write(address, bytes, value); });
				else
					makeCheat(address, bytes, now, "");
			};
			items.push_back(item);
		}
	}
	std::vector<memsearch::Watch>& watches = memsearch::watches();
	items.push_back(header("Watched"));
	if (watches.empty())
		items.push_back(fact("Nothing yet", "", "A value found above can be watched: it is then shown here and, if you "
				"want, over the game, and can be frozen (held at one value). The list is kept for this game."));
	for (size_t i = 0; i < watches.size(); i++)
	{
		const memsearch::Watch& watch = watches[i];
		const uint32_t now = memsearch::read(watch.address, watch.size);
		Item item;
		item.icon = watch.frozen ? icon::Lock : nullptr;
		item.label = watch.name.empty() ? memsearch::addressText(watch.address) : watch.name;
		item.value = valueText(now, watch.size) + (watch.frozen ? "  frozen" : "");
		item.info = memsearch::addressText(watch.address) + format(", %d byte%s. ", watch.size, watch.size == 1 ? "" : "s")
				+ (watch.frozen ? "Frozen: written back as " + valueText(watch.frozenValue, watch.size)
				+ " every frame, so the game cannot change it." : std::string("Not frozen."));
		item.menu = true;
		item.choices = { watch.frozen ? "Unfreeze" : "Freeze at this value", "Set a value",
			"Make a cheat that keeps this value", "Name it", "Stop watching" };
		item.choose = [i, now](int what) {
			std::vector<memsearch::Watch>& list = memsearch::watches();
			if (i >= list.size())
				return;
			if (what == 0)
				memsearch::setFrozen(i, !list[i].frozen);
			else if (what == 1)
				askNumber("The new value", now, [i](uint32_t value) { memsearch::setWatchValue(i, value); });
			else if (what == 2)
				makeCheat(list[i].address, list[i].size, now, list[i].name);
			else if (what == 3)
				askText("A name for it", list[i].name, false, false, [i](const std::string& name) {
					std::vector<memsearch::Watch>& again = memsearch::watches();
					if (i < again.size())
					{
						again[i].name = trim(name);
						memsearch::save();
					}
				});
			else
				memsearch::removeWatch(i);
		};
		items.push_back(item);
	}
	items.push_back(toggle("Show them over the game", &options::frontend().watchOverlay,
			"The watched values, in a corner over the running game."));
	standardHints(menuPage(f, "Memory Search", host::game().title, items, 900));
}

// ---------------------------------------------------------- the speedrun timer

namespace
{
// A condition from one of the watched values: "<address> u<bits> == <value>".
std::string conditionFromWatch(const memsearch::Watch& watch, uint32_t value)
{
	return memsearch::addressText(watch.address) + format(" u%d == %u", watch.size * 8, value);
}

}

void speedrunPage(Frame& f)
{
	if (!host::running())
	{
		pop();
		return;
	}
	options::Frontend& settings = options::frontend();
	std::vector<Item> items;
	items.push_back(toggle("Timer over the game", &settings.speedrun,
			"A timer with the game's splits in the top right corner while it runs, and the shortcuts below. A split "
			"turns green when it is ahead of your personal best, red when behind, gold when that segment was the "
			"fastest ever done."));
	items.push_back(choice("Clock", settings.speedrunClock, { "Game time", "Real time" },
			"Game time counts the emulator's frames: it is the same on every console and stops while a menu is open. "
			"Real time is the clock's, menus and all.", [](int i) { options::frontend().speedrunClock = i; }));
	if (settings.hotkeys)
		items.push_back(fact("Shortcuts", "OPTIONS held, and",
				"Cross starts the run, then splits. Square takes the last split back. Triangle passes a split by. Circle "
				"stops the run, ready to start again."));
	const speedrun::State state = speedrun::state();
	items.push_back(action(icon::Play, state == speedrun::Running ? "Split" : "Start", "The same as OPTIONS and Cross.",
			[] { speedrun::startOrSplit(); }, settings.speedrun));
	items.push_back(action(icon::Undo, "Take the last split back", "", [] { speedrun::undo(); },
			settings.speedrun && state != speedrun::Idle));
	items.push_back(action(icon::Power, "Stop and reset", "", [] { speedrun::reset(); },
			settings.speedrun && state != speedrun::Idle));
	items.push_back(fact("Time", speedrun::timeText(speedrun::elapsed()) + (speedrun::practice() ? "  practice" : ""),
			"A run in which a state is loaded, or rewind or fast forward is used, is practice: it sets no record."));
	std::vector<speedrun::Split>& splits = speedrun::splits();
	items.push_back(header("Splits"));
	const std::vector<memsearch::Watch>& watches = memsearch::watches();
	for (size_t i = 0; i < splits.size(); i++)
	{
		const speedrun::Split& split = splits[i];
		Item item;
		item.label = split.name;
		item.value = (split.when.empty() ? std::string() : "auto  ") + "best " + speedrun::timeText(split.best);
		item.info = (split.when.empty() ? std::string("Split by hand.") : "Splits by itself when " + split.when + ".")
				+ "\n\nPersonal best at this split: " + speedrun::timeText(split.best) + ". Fastest this segment was done: "
				+ speedrun::timeText(split.gold) + ".";
		item.menu = true;
		item.choices = { "Rename it", "Remove it", "Split by hand only" };
		for (const memsearch::Watch& watch : watches)
			item.choices.push_back("Split when " + (watch.name.empty() ? memsearch::addressText(watch.address) : watch.name)
					+ " becomesâ¦");
		item.choose = [i](int what) {
			if (what == 0)
			{
				const std::vector<speedrun::Split>& list = speedrun::splits();
				askText("The split's name", i < list.size() ? list[i].name : "", false, false,
						[i](const std::string& name) { speedrun::renameSplit(i, name); });
			}
			else if (what == 1)
				speedrun::removeSplit(i);
			else if (what == 2)
				speedrun::setWhen(i, "");
			else
			{
				const size_t w = (size_t)(what - 3);
				const std::vector<memsearch::Watch>& list = memsearch::watches();
				if (w >= list.size())
					return;
				const memsearch::Watch watch = list[w];
				askNumber("Split when it becomes", memsearch::read(watch.address, watch.size), [i, watch](uint32_t value) {
					speedrun::setWhen(i, conditionFromWatch(watch, value));
				});
			}
		};
		items.push_back(item);
	}
	items.push_back(action(icon::List, "Add a split", "A new split at the end, named as you type it.", [] {
		askText("The new split's name", "", false, false, [](const std::string& name) { speedrun::addSplit(name); });
	}));
	{
		Item item;
		item.label = "Start by itself";
		item.icon = icon::Bolt;
		item.value = speedrun::startWhen().empty() ? "By hand" : speedrun::startWhen();
		item.info = "The run can start when a watched value becomes a number (a new game's first frame of play), "
				"instead of with the shortcut.";
		item.menu = true;
		item.choices = { "By hand only" };
		for (const memsearch::Watch& watch : watches)
			item.choices.push_back("When " + (watch.name.empty() ? memsearch::addressText(watch.address) : watch.name)
					+ " becomesâ¦");
		item.choose = [](int what) {
			if (what == 0)
			{
				speedrun::setStartWhen("");
				return;
			}
			const size_t w = (size_t)(what - 1);
			const std::vector<memsearch::Watch>& list = memsearch::watches();
			if (w >= list.size())
				return;
			const memsearch::Watch watch = list[w];
			askNumber("Start when it becomes", memsearch::read(watch.address, watch.size), [watch](uint32_t value) {
				speedrun::setStartWhen(conditionFromWatch(watch, value));
			});
		};
		items.push_back(item);
	}
	items.push_back(action(icon::Trash, "Forget the personal best", "The best times and the fastest segments go; the "
			"splits stay.", [] { speedrun::forgetBest(); }, !splits.empty()));
	const std::string file = speedrun::file();
	items.push_back(fact("The splits file", file.compare(0, rootDir.size(), rootDir) == 0
			? shownRoot() + file.substr(rootDir.size()) : file,
			"The splits are kept here, and can be written by hand: \"split NAME\", \"split NAME | when 0x8007A3B4 u8 == 3\", "
			"\"start when ...\". The values come from Find in memory."));
	standardHints(menuPage(f, "Speedrun Timer", host::game().title, items, 900));
}

// ------------------------------------------------------------- the web panel

void webPage(Frame& f)
{
	const Theme& t = theme();
	options::Frontend& settings = options::frontend();
	std::vector<Item> items;
	items.push_back(toggle("Phone and web control", &settings.web,
			"Lets a phone, a tablet or a computer on the same network control PSSwanStation in its web browser: start "
			"and close games, save and load states, the speedrun timer, some settings, and your files - put a disc "
			"straight into the library from the computer. Scan the code with the phone's camera."));
	const std::string url = web::url();
	items.push_back(fact("Address", web::listening() && !url.empty() ? format("http://%s", url.substr(7, url.find('/', 7) - 7).c_str())
			: std::string("Not listening"), web::status() + ". The address in the code carries the key; without it the "
			"panel does nothing, so another device on the network cannot use it."));
	items.push_back(fact("Key", web::key(), "Part of the address in the code. Make a new one if someone should no longer "
			"reach the panel."));
	items.push_back(action(icon::Sync, "Make a new key", "The old address stops working at once; scan the new code.",
			[] { web::newKey(); }));
	standardHints(menuPage(f, "Phone and web control", "", items, 780));
	if (!web::listening() || url.empty())
		return;
	// The code, on white, with its quiet edge, in the space on the right.
	try
	{
		const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(url.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
		const int n = code.getSize();
		const float W = unitsWide();
		const float side = std::min(W - 64 - (64 + 780 + 24) - 40, 470.f);
		const float x0 = 64 + 780 + 24 + ((W - 64) - (64 + 780 + 24) - side) * 0.5f, y0 = 420;
		const float module = side / (float)(n + 8);
		ImDrawList *list = draw();
		list->AddRectFilled(at(x0, y0), at(x0 + side, y0 + side), IM_COL32(255, 255, 255, 255), px(12));
		for (int y = 0; y < n; y++)
			for (int x = 0; x < n; x++)
				if (code.getModule(x, y))
				{
					const float mx = x0 + (x + 4) * module, my = y0 + (y + 4) * module;
					list->AddRectFilled(at(mx, my), at(mx + module + 0.25f, my + module + 0.25f), IM_COL32(0, 0, 0, 255));
				}
		textFit(at(x0, y0 + side + 16), px(side), t.dim, url, Body, 20);
	}
	catch (...)
	{
	}
}

// ------------------------------------------------------------- cloud saves

namespace
{
// A QR code on white, with its quiet edge.
void drawQr(const std::string& text, float x0, float y0, float side)
{
	try
	{
		const qrcodegen::QrCode code = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
		const int n = code.getSize();
		const float module = side / (float)(n + 8);
		ImDrawList *list = draw();
		list->AddRectFilled(at(x0, y0), at(x0 + side, y0 + side), IM_COL32(255, 255, 255, 255), px(12));
		for (int y = 0; y < n; y++)
			for (int x = 0; x < n; x++)
				if (code.getModule(x, y))
				{
					const float mx = x0 + (x + 4) * module, my = y0 + (y + 4) * module;
					list->AddRectFilled(at(mx, my), at(mx + module + 0.25f, my + module + 0.25f), IM_COL32(0, 0, 0, 255));
				}
	}
	catch (...)
	{
	}
}
}

void cloudPage(Frame& f)
{
	const Theme& t = theme();
	options::Frontend& settings = options::frontend();
	std::vector<Item> items;
	cloud::Service service = cloud::service();
	cloud::SignIn signing = cloud::signIn();
	// Signed in: the saves are brought up to date at once.
	if (signing.stage == cloud::SignIn::Done)
	{
		cloud::cancelSignIn();
		signing = cloud::SignIn();
		service = cloud::service();
		netfiles::now();
	}
	const bool busy = signing.stage == cloud::SignIn::Asking || signing.stage == cloud::SignIn::Waiting;

	if (service != cloud::None)
	{
		const std::string who = cloud::account();
		items.push_back(fact("Signed in", cloud::serviceName(service), "Your saves go to " + cloud::serviceName(service)
				+ (who.empty() ? std::string() : ", as " + who) + (service == cloud::GoogleDrive
				? ", in a folder of PSSwanStation's own that only it can see (it does not show among your files)."
				: ", in Apps/PSSwanStation; PSSwanStation sees nothing else there.")));
		if (!who.empty())
			items.push_back(fact("Account", who, ""));
		items.push_back(header("What is kept there"));
		items.push_back(fact("Memory cards", "Always", "Every game's memory card, both ways: brought here before a game "
				"starts, sent there when it closes. Should a card have been played here and elsewhere, the one played "
				"last is used and the other kept beside it (.conflict-<date>)."));
		items.push_back(toggle("Save states too", &settings.cloudStates, "The save states as well (a few megabytes each), "
				"with their pictures. More to send after each game.", [] { netfiles::now(); }));
		{
			Item item = action(icon::Sync, "Bring my saves up to date now", "Instead of when PSSwanStation starts or a game "
					"closes.\n\n" + (netfiles::status().empty() ? std::string("Nothing done yet this run.") : netfiles::status()),
					[] { netfiles::now(); }, !netfiles::working());
			item.value = netfiles::working() ? "Working\xe2\x80\xa6" : "";
			items.push_back(item);
		}
		items.push_back(action(icon::Power, "Sign out", "The console forgets the account; what is in the cloud stays there. "
				"A Google sign-in is withdrawn there too.", [] {
			push(Page::Confirm, 0, 0, "Sign out?", "Your saves stay in the cloud and on this console; they are no longer "
					"kept the same.", [] { cloud::signOut(); });
		}));
	}
	else if (busy || signing.stage == cloud::SignIn::Failed)
	{
		const std::string name = cloud::serviceName(signing.service);
		if (signing.stage == cloud::SignIn::Asking)
			items.push_back(fact("Asking " + name, "", "A moment."));
		else if (signing.stage == cloud::SignIn::Waiting && signing.service == cloud::GoogleDrive)
		{
			items.push_back(fact("On your phone or computer", "", "Open " + signing.url + " (or scan the code), sign in to "
					"Google and type the code shown here. This page goes on by itself once it is allowed."));
			items.push_back(fact("The code", signing.code, "Type it at " + signing.url + "."));
		}
		else if (signing.stage == cloud::SignIn::Waiting)
		{
			items.push_back(fact("On your phone", "", "Scan the code, sign in to Dropbox and allow PSSwanStation. Dropbox "
					"then shows a code: type it here, or paste it through Phone and web control."));
			items.push_back(action(icon::Keyboard, "Type the code from Dropbox", "The code Dropbox showed once "
					"PSSwanStation was allowed.", [] {
				askText("The code from Dropbox", "", false, false, [](const std::string& code) { cloud::dropboxCode(code); });
			}));
		}
		else
			items.push_back(fact("Not signed in", "", signing.why));
		items.push_back(action(icon::Undo, signing.stage == cloud::SignIn::Failed ? "Back" : "Cancel", "",
				[] { cloud::cancelSignIn(); }));
	}
	else
	{
		items.push_back(fact("Not signed in", "", "Sign in to keep the memory cards in the cloud too."));
		for (const cloud::Service which : { cloud::GoogleDrive, cloud::Dropbox })
		{
			Item item = action(icon::User, "Sign in to " + cloud::serviceName(which), which == cloud::GoogleDrive
					? "Shows a code to type at google.com/device on a phone or computer. PSSwanStation gets a folder of its "
					  "own in your Drive, hidden from your files, and nothing else."
					: "Shows a QR code that opens Dropbox on your phone; once allowed, Dropbox shows a code to type here. "
					  "PSSwanStation gets Apps/PSSwanStation in your Dropbox, and nothing else.",
					[which] { cloud::startSignIn(which); }, cloud::available(which));
			if (!cloud::available(which))
			{
				item.value = "Not in this build";
				item.info += "\n\nThis build has no registration with " + cloud::serviceName(which) + ". One can be given "
						"in " + shownRoot() + "cloud-keys.cfg (google_client_id, google_client_secret, dropbox_app_key).";
			}
			items.push_back(item);
		}
	}
	standardHints(menuPage(f, "Cloud saves", "", items, 780));

	// The code to scan, on the right, while it is waited for.
	if (service == cloud::None && signing.stage == cloud::SignIn::Waiting && !signing.url.empty())
	{
		const float W = unitsWide();
		const float side = std::min(W - 64 - (64 + 780 + 24) - 40, 420.f);
		const float x0 = 64 + 780 + 24 + ((W - 64) - (64 + 780 + 24) - side) * 0.5f, y0 = 400;
		drawQr(signing.url, x0, y0, side);
		if (!signing.code.empty())
			textCentred(at(x0 + side * 0.5f, y0 + side + 30), t.text, signing.code, Title, 56);
		else
			textFit(at(x0, y0 + side + 16), px(side), t.dim, "dropbox.com", Body, 20);
	}
}

// ------------------------------------------------- shader presets from USB

void shadersPage(Frame& f)
{
	// What the drives hold is looked at when the page opens and after each
	// preset is brought in, not every frame.
	static std::vector<slangimport::Found> found;
	static bool wasWorking;
	const bool working = slangimport::working();
	if (f.fresh || (wasWorking && !working))
		found = slangimport::find();
	wasWorking = working;
	std::vector<Item> items;
	const std::string status = slangimport::status();
	if (!status.empty())
		items.push_back(fact(working ? "Working" : "Last", status, status));
	items.push_back(header("On the USB drives"));
	if (found.empty())
		items.push_back(fact("None found", "", std::string("Put libretro slang presets (.slangp, with the .slang files and pictures "
				"they use, as the collection has them) in ") + storage::UsbFolder + "/shaders on a USB drive, or in "
				+ shownRoot() + "shaders. USB drives need \"USB drives\" on (Games and saving)."));
	for (const slangimport::Found& preset : found)
	{
		Item item = action(icon::Download, preset.name, "Compiles this preset on the console and adds it to the picture "
				"tube's list (Settings, Display, CRT Shader). From " + preset.path + ".", [preset] { slangimport::start(preset); },
				!working);
		item.value = preset.imported ? "Brought in" : "";
		items.push_back(item);
	}
	const std::vector<std::string> imported = slangimport::imported();
	items.push_back(header("Brought in"));
	if (imported.empty())
		items.push_back(fact("None yet", "", "A preset brought in is kept in " + shownRoot() + "data/shaders and offered "
				"under Picture tube after the title's own."));
	for (const std::string& name : imported)
	{
		Item item;
		item.label = name;
		item.info = "Kept in " + shownRoot() + "data/shaders/" + name + ". A preset made for a PC's graphics card may be "
				"slow at 4K on the console.";
		item.menu = true;
		item.choices = { "Remove it" };
		item.choose = [name](int) { slangimport::remove(name); };
		items.push_back(item);
	}
	standardHints(menuPage(f, "Shader presets", "From a USB drive", items, 900));
}

// ------------------------------------------------------ the network shares

namespace
{
// network.cfg as the form shows it, and the servers found on the network.
smb::Config shareForm;
struct ServerSearch
{
	std::mutex mutex;
	bool running = false, done = false;
	std::vector<smb::FoundServer> servers;
	std::string problem;
};
std::shared_ptr<ServerSearch> serverSearch = std::make_shared<ServerSearch>();

void saveShares()
{
	std::string error;
	if (!smb::saveConfig(shareForm, error))
	{
		message("Network shares", error);
		return;
	}
	library::scan(library::Network, false);
}

void findServers()
{
	std::shared_ptr<ServerSearch> search = serverSearch;
	{
		std::lock_guard<std::mutex> lock(search->mutex);
		if (search->running)
			return;
		search->running = true;
	}
	std::thread(tuning::background([search] {
		std::string problem;
		std::vector<smb::FoundServer> servers = smb::findServers(problem);
		std::lock_guard<std::mutex> lock(search->mutex);
		search->servers = std::move(servers);
		search->problem = problem;
		search->running = false;
		search->done = true;
	})).detach();
}

// A folder typed, or changed: kept as typed, with "smb://" taken off (the
// file's SMB lines are server/share/folder).
std::string typedFolder(std::string text)
{
	text = trim(text);
	if (lowercase(text).rfind("smb://", 0) == 0)
		text = text.substr(6);
	while (text.size() > 1 && text.back() == '/')
		text.pop_back();
	return text;
}

const char *const folderForms = "An SMB share (Windows sharing): server/share/folder, the server by its IP address "
		"(192.168.1.10/Games/PSX). An NFS share: nfs://server/path. An FTP server: ftp://server/folder (with an "
		"account of its own: ftp://user:password@server/folder). The folder and the folders inside it are scanned for "
		"games.";
}

void sharesPage(Frame& f)
{
	if (f.fresh)
	{
		shareForm = smb::readConfig();
		bool searched;
		{
			std::lock_guard<std::mutex> lock(serverSearch->mutex);
			searched = serverSearch->done || serverSearch->running;
		}
		// The servers are looked for as the form first opens.
		if (!searched)
			findServers();
	}
	std::vector<Item> items;
	items.push_back(header("Folders with games"));
	if (shareForm.paths.empty())
		items.push_back(fact("None yet", "", std::string("Add a folder below, or choose a server the console found on "
				"the network. ") + folderForms));
	for (size_t i = 0; i < shareForm.paths.size(); i++)
	{
		Item item;
		item.icon = icon::Folder;
		item.label = shareForm.paths[i];
		item.info = std::string("Change the folder, or remove it from the list. ") + folderForms;
		item.menu = true;
		item.choices = { "Change it", "Remove it" };
		item.choose = [i](int which) {
			if (i >= shareForm.paths.size())
				return;
			if (which == 1)
			{
				shareForm.paths.erase(shareForm.paths.begin() + (std::ptrdiff_t)i);
				saveShares();
				return;
			}
			askText("The folder", shareForm.paths[i], false, false, [i](const std::string& typed) {
				if (i >= shareForm.paths.size())
					return;
				const std::string folder = typedFolder(typed);
				if (folder.empty())
					shareForm.paths.erase(shareForm.paths.begin() + (std::ptrdiff_t)i);
				else
					shareForm.paths[i] = folder;
				saveShares();
			});
		};
		items.push_back(item);
	}
	items.push_back(action(icon::Folder, "Add a folder", folderForms, [] {
		askText("The folder: server/share/folder", "", false, false, [](const std::string& typed) {
			const std::string folder = typedFolder(typed);
			if (folder.empty())
				return;
			shareForm.paths.push_back(folder);
			saveShares();
		});
	}));

	items.push_back(header("Servers on the network"));
	std::vector<smb::FoundServer> servers;
	bool running, done;
	std::string problem;
	{
		std::lock_guard<std::mutex> lock(serverSearch->mutex);
		servers = serverSearch->servers;
		running = serverSearch->running;
		done = serverSearch->done;
		problem = serverSearch->problem;
	}
	{
		Item item = action(icon::Search, "Find servers", "Asks every address of the console's network whether it shares "
				"files (SMB, port 445), and names the ones that say who they are. A few seconds. NFS and FTP servers "
				"are not found this way: add their folders by hand.", [] { findServers(); }, !running);
		item.value = running ? "Looking\xe2\x80\xa6" : done ? format("%d found", (int)servers.size()) : "";
		items.push_back(item);
	}
	if (done && !running && servers.empty())
		items.push_back(fact("None found", "", problem + " A server that sleeps is woken with \"Wake the server\" "
				"(Games and saving); a share on a PC needs file sharing switched on."));
	for (const smb::FoundServer& server : servers)
	{
		const std::string label = server.name.empty() ? server.address : server.name + "  (" + server.address + ")";
		const std::string address = server.address;
		Item item = action(icon::Server, label, "Adds a folder on this server: type the share's name and the folder "
				"after the address (" + address + "/Games/PSX).", [address, label] {
					askText("A folder on " + label, address + "/", false, false, [address](const std::string& typed) {
						const std::string folder = typedFolder(typed);
						if (folder.empty() || folder == address)
							return;
						shareForm.paths.push_back(folder);
						saveShares();
					});
				});
		items.push_back(item);
	}

	items.push_back(header("Account"));
	{
		Item item = action(icon::User, "User", "The account the SMB shares are asked with: guest, with no password, for "
				"an open share. An FTP server is asked with it too (as \"anonymous\" for guest).", [] {
					askText("User name", shareForm.user, false, false, [](const std::string& typed) {
						shareForm.user = trim(typed).empty() ? "guest" : trim(typed);
						saveShares();
					});
				});
		item.value = shareForm.user.empty() ? "guest" : shareForm.user;
		items.push_back(item);
	}
	{
		Item item = action(icon::Lock, "Password", "The account's password, kept in network.cfg on the console. Leave it "
				"empty for a guest.", [] {
					askText("Password", "", true, false, [](const std::string& typed) {
						shareForm.password = typed;
						saveShares();
					});
				});
		item.value = shareForm.password.empty() ? "None" : "Set";
		items.push_back(item);
	}

	items.push_back(header("My files"));
	{
		Item item = action(icon::Save, "Files folder", "A folder on an SMB or NFS share for PSSwanStation's own files: "
				"copies of the memory cards and the covers, or everything (Games and saving, My files). An FTP server is "
				"only read. Clear it to name none.", [] {
					askText("The files folder", shareForm.files, false, false, [](const std::string& typed) {
						shareForm.files = typedFolder(typed);
						saveShares();
					});
				});
		item.value = shareForm.files.empty() ? "None" : shareForm.files;
		items.push_back(item);
	}
	items.push_back(fact("network.cfg", shownRoot() + "network.cfg", "Everything here is kept in " + shownRoot()
			+ "network.cfg, which can also be edited over FTP; its comments and the lines this page does not show "
			"(the domain, the wake address) are kept as they are."));
	standardHints(menuPage(f, "Network shares", "Games on the network", items, 900));
}

void shortcutsPage(Frame& f)
{
	std::vector<Item> items;
	const int menuKey = std::clamp(options::frontend().menuKey, 0, 3);
	const std::string key = menuKey == 3 ? "OPTIONS" : menuKeyNames[menuKey];
	items.push_back(header(menuKey == 3 ? std::string("NO SHORTCUTS WHILE OPTIONS IS A GAME BUTTON")
			: "WHILE A GAME RUNS: " + key + " HELD, AND"));
	const auto row = [&items](const char *symbol, const std::string& button, const std::string& does, const std::string& info) {
		Item item = fact(does, button, info);
		item.icon = symbol;
		items.push_back(item);
	};
	row(icon::Forward, "R2", "Fast forward", "While both are held the game runs faster, without sound. How fast is set "
			"under Settings, Saving, Rewind.");
	row(icon::Backward, "L2", "Rewind", "While both are held the game goes backwards through the last while of play. It "
			"must be enabled first (Settings, Saving, Rewind): the states it steps through are kept in "
			"memory only while it is on.");
	row(icon::Save, "R1", "Save a state", "To the slot the shortcuts use: the one saved to last, or chosen with OPTIONS and "
			"Left or Right.");
	row(icon::Upload, "L1", "Load that state", "");
	row(icon::List, "Left, Right", "Another slot", "Which of the ten slots the two shortcuts above use.");
	items.push_back(header("AND BY ITSELF"));
	if (menuKey == 3)
		row(icon::Gear, "OPTIONS, held for a second", "The menu", "Settings, Controllers, Button Mapping: \"The menu opens with\".");
	else
		row(icon::Gear, key + ", tapped", "The menu", "With the shortcuts on, the menu opens when it is let go, since "
				"holding it is the shortcuts' key. Settings, Controllers, Button Mapping: \"The menu opens with\".");
	row(icon::Gamepad, "Touch pad, left and right", "Select and Start", "Press the pad down on that side (unless a half "
			"opens the menu, or Buttons gives them other buttons).");
	standardHints(menuPage(f, "Shortcuts", "", items, 900));
}

// ------------------------------------------------------- over a running game

bool gameShortcuts()
{
	static bool optionsDown, usedAsKey;
	static double heldSince = -1;
	const options::Frontend& settings = options::frontend();
	// The menu's button (Settings, Controllers, Button Mapping).
	const uint32_t key = host::menuButton();
	if (optionsSpent)
	{
		// The press that closed the menu: nothing until it is let go.
		optionsSpent = (in.held & (key | Options)) != 0;
		optionsDown = false;
		heldSince = -1;
		return false;
	}
	if (settings.menuKey == 3)
	{
		// OPTIONS held for a second, the game seeing it meanwhile: no shortcuts.
		const double now = clock();
		if ((in.held & Options) == 0)
			heldSince = -1;
		else if (heldSince < 0)
			heldSince = now;
		else if (now - heldSince >= 1.0)
		{
			heldSince = -1;
			optionsSpent = true;
			return true;
		}
		return false;
	}
	if (!settings.hotkeys)
	{
		optionsDown = false;
		host::setInputBlocked(false);
		host::setFastForward(false);
		host::setRewinding(false);
		return hit(key);
	}
	if ((in.held & key) == 0)
	{
		// Let go: by itself it was the menu's button.
		const bool tapped = optionsDown && !usedAsKey;
		// Used as a shortcut's key: what is still held of the shortcut (R2 of
		// fast forward, let go after OPTIONS) is not the game's until it is
		// let go and pressed again.
		if (optionsDown && usedAsKey)
			host::gateHeldButtons();
		optionsDown = false;
		host::setInputBlocked(false);
		host::setFastForward(false);
		host::setRewinding(false);
		return tapped;
	}
	if (!optionsDown)
	{
		optionsDown = true;
		usedAsKey = false;
	}
	// While it is held the pads are the shortcuts', not the game's.
	host::setInputBlocked(true);
	const bool forward = (in.held & R2) != 0, back = (in.held & L2) != 0;
	if (forward || back)
		usedAsKey = true;
	if (back && !host::rewinding() && !settings.rewind && hit(L2))
		host::addMessage("Rewind is disabled: enable it in Settings, Saving, Rewind.", 4.0);
	host::setRewinding(back);
	host::setFastForward(forward && !back);
	if (hit(R1))
	{
		usedAsKey = true;
		const int slot = host::quickSlot();
		if (host::saveState(slot))
			forgetImage(host::stateThumbPath(slot));
	}
	else if (hit(L1))
	{
		usedAsKey = true;
		if (!host::stateExists(host::quickSlot()))
			host::addMessage(format("Slot %d is empty.", host::quickSlot() + 1));
		else
			host::loadState(host::quickSlot());
	}
	else if (settings.speedrun && hit(Cross | Square | Triangle | Circle))
	{
		// The speedrun timer: start and split, take a split back, pass one
		// by, start again.
		usedAsKey = true;
		if (hit(Cross))
			speedrun::startOrSplit();
		else if (hit(Square))
			speedrun::undo();
		else if (hit(Triangle))
			speedrun::skip();
		else
			speedrun::reset();
	}
	else if (hit(Left | Right))
	{
		usedAsKey = true;
		const int slot = (host::quickSlot() + (hit(Right) ? 1 : host::StateSlots - 1)) % host::StateSlots;
		host::setQuickSlot(slot);
		std::string when;
		host::addMessage(format("The shortcuts use slot %d", slot + 1) + (host::stateExists(slot, &when) ? "  \xc2\xb7  saved "
				+ when : std::string("  \xc2\xb7  empty")), 2.5);
	}
	return false;
}

void gameMarks()
{
	const Theme& t = theme();
	const float W = unitsWide();
	// What the game is doing other than playing: said at the top, in the middle.
	std::string mark;
	const char *symbol = nullptr;
	if (host::rewinding())
	{
		symbol = icon::Backward;
		mark = format("Rewind   %.0f s left", host::rewindSeconds());
	}
	else if (host::fastForward())
	{
		static const char *const speeds[5] = { "2x", "3x", "4x", "8x", "as fast as it goes" };
		symbol = icon::Forward;
		mark = std::string("Fast forward   ") + speeds[std::clamp(options::frontend().fastForward, 0, 4)];
	}
	if (netplay::active())
	{
		const netplay::State state = netplay::state();
		if (state == netplay::State::Syncing)
			mark = "Netplay: the two consoles are being put in step\xe2\x80\xa6";
		else if (netplay::remotePaused())
			mark = "Netplay: the other player has a menu open";
		else if (netplay::silentSeconds() > 0)
			mark = format("Netplay: nothing from the other player for %d s", netplay::silentSeconds());
		if (!mark.empty())
			symbol = icon::Users;
	}
	if (mark.empty() && recorder::mode() != recorder::Off)
	{
		const double fps = host::coreFps() > 1.0 ? host::coreFps() : 60.0;
		if (recorder::mode() == recorder::Recording)
		{
			symbol = icon::Camera;
			mark = format("Recording   %.0f s", (double)recorder::frame() / fps);
		}
		else
		{
			symbol = icon::Play;
			mark = format("Playback   %.0f of %.0f s", (double)recorder::frame() / fps, (double)recorder::frames() / fps);
		}
	}
	if (!mark.empty())
	{
		const float w = toUnits(measure(mark, Bold, 24).x) + 100;
		const float x = (W - w) * 0.5f;
		panel(at(x, 30), at(x + w, 82), theme().panel, 26);
		text(at(x + 26, 43), t.accent, symbol, Body, 24);
		text(at(x + 70, 42), t.text, mark, Bold, 24);
	}
	// The speedrun timer and the splits, top right.
	if (options::frontend().speedrun)
	{
		const std::vector<speedrun::Split>& splits = speedrun::splits();
		const speedrun::State state = speedrun::state();
		const int64_t elapsed = speedrun::elapsed();
		const size_t atSplit = speedrun::current();
		const ImU32 gold = options::frontend().colourBlind ? IM_COL32(240, 228, 66, 255) : IM_COL32(255, 196, 64, 255);
		const size_t shown = std::min<size_t>(splits.size(), 6);
		size_t first = 0;
		if (splits.size() > shown)
			first = std::min(atSplit > 2 ? atSplit - 2 : 0, splits.size() - shown);
		const float w = 440, x1 = W - 30, x0 = x1 - w;
		const float rowH = 34, top = 30;
		const float h = 58 + shown * rowH + 66;
		panel(at(x0, top), at(x1, top + h), theme().panel, 16);
		text(at(x0 + 22, top + 14), t.dim, speedrun::practice() ? "Practice (" + speedrun::practiceReason() + ")"
				: options::frontend().speedrunClock == 1 ? "Real time" : "Game time", Body, 20);
		int64_t previous = 0;
		for (size_t i = 0; i < first; i++)
			if (splits[i].time >= 0)
				previous = splits[i].time;
		for (size_t r = 0; r < shown; r++)
		{
			const size_t i = first + r;
			const speedrun::Split& split = splits[i];
			const float y = top + 48 + r * rowH;
			const bool current = state == speedrun::Running && i == atSplit;
			if (current)
				panel(at(x0 + 10, y - 3), at(x1 - 10, y + rowH - 3), withAlpha(t.accent, 0.18f), 8);
			textFit(at(x0 + 22, y), px(w - 210), current ? t.text : t.dim, split.name, current ? Bold : Body, 22);
			std::string right;
			ImU32 colour = t.dim;
			if (split.time >= 0)
			{
				const int64_t segment = split.time - previous;
				previous = split.time;
				if (split.best >= 0)
				{
					right = speedrun::deltaText(split.time - split.best);
					colour = split.gold >= 0 && segment <= split.gold ? gold : split.time <= split.best ? t.good : t.bad;
				}
				else
				{
					right = speedrun::timeText(split.time);
					colour = t.text;
				}
			}
			else if (current && split.best >= 0 && elapsed > split.best)
			{
				right = speedrun::deltaText(elapsed - split.best);
				colour = t.bad;
			}
			else
				right = speedrun::timeText(split.best);
			const float rw = toUnits(measure(right, Body, 22).x);
			text(at(x1 - 22 - rw, y), colour, right, Body, 22);
		}
		const std::string clockText = speedrun::timeText(elapsed);
		ImU32 clockColour = t.text;
		if (state == speedrun::Running && atSplit < splits.size() && splits[atSplit].best >= 0 && elapsed > splits[atSplit].best)
			clockColour = t.bad;
		else if (state == speedrun::Finished && !splits.empty() && splits.back().best >= 0 && elapsed <= splits.back().best
				&& !speedrun::practice())
			clockColour = t.good;
		else if (state == speedrun::Idle)
			clockColour = t.dim;
		const float cw = toUnits(measure(clockText, Bold, 44).x);
		text(at(x1 - 22 - cw, top + h - 62), clockColour, clockText, Bold, 44);
	}
	// The values watched (Find in memory), top left.
	if (options::frontend().watchOverlay && !memsearch::watches().empty() && !host::restricted())
	{
		const std::vector<memsearch::Watch>& watches = memsearch::watches();
		const size_t rows = std::min<size_t>(watches.size(), 10);
		float widest = 0;
		std::vector<std::string> lines;
		for (size_t i = 0; i < rows; i++)
		{
			const memsearch::Watch& watch = watches[i];
			const uint32_t value = memsearch::read(watch.address, watch.size);
			lines.push_back((watch.name.empty() ? memsearch::addressText(watch.address) : watch.name) + "   "
					+ std::to_string(value) + (watch.frozen ? "  \xe2\x80\xa2" : ""));
			widest = std::max(widest, toUnits(measure(lines.back(), Body, 22).x));
		}
		panel(at(30, 30), at(30 + widest + 40, 30 + 20 + rows * 32.f), theme().panel, 14);
		for (size_t i = 0; i < rows; i++)
			text(at(50, 40 + i * 32.f), watches[i].frozen ? t.accent : t.text, lines[i], Body, 22);
	}
	// A light gun's aim, unless the emulator draws one itself.
	const char *own = options::get("swanstation_Controller_ShowCrosshair");
	if (own == nullptr || strcmp(own, "true") != 0)
		for (int port = 0; port < MaxPads; port++)
		{
			float x = 0, y = 0;
			if (!host::gunAim(port, x, y))
				continue;
			const ImVec2 c(gameA.x + (gameB.x - gameA.x) * (x * 0.5f + 0.5f), gameA.y + (gameB.y - gameA.y) * (y * 0.5f + 0.5f));
			static const ImU32 colours[MaxPads] = { IM_COL32(90, 170, 255, 255), IM_COL32(255, 90, 90, 255),
					IM_COL32(90, 230, 120, 255), IM_COL32(255, 110, 220, 255) };
			ImDrawList *list = draw();
			const float r = px(16);
			list->AddCircle(c, r, IM_COL32(0, 0, 0, 200), 32, px(5));
			list->AddCircle(c, r, colours[port], 32, px(2.5f));
			list->AddLine(ImVec2(c.x - r * 1.6f, c.y), ImVec2(c.x - r * 0.5f, c.y), colours[port], px(2.5f));
			list->AddLine(ImVec2(c.x + r * 0.5f, c.y), ImVec2(c.x + r * 1.6f, c.y), colours[port], px(2.5f));
			list->AddLine(ImVec2(c.x, c.y - r * 1.6f), ImVec2(c.x, c.y - r * 0.5f), colours[port], px(2.5f));
			list->AddLine(ImVec2(c.x, c.y + r * 0.5f), ImVec2(c.x, c.y + r * 1.6f), colours[port], px(2.5f));
		}
}

float drawNotice(const host::Message& m, float y)
{
	const Theme& t = theme();
	const bool pictured = !m.picture.empty();
	const float textW = std::max(toUnits(measure(m.title, Bold, 26).x), toUnits(measure(m.text, Body, 22).x));
	const float h = 96, pad = pictured ? 104.f : 28.f;
	const float w = std::min(textW + pad + 36, unitsWide() - 96);
	const float top = y - h;
	const float fade = (float)std::clamp((m.until - now()) / 0.4, 0.0, 1.0);
	panel(at(48, top), at(48 + w, top + h), withAlpha(theme().panel, fade), 14);
	panel(at(48, top + 14), at(54, top + h - 14), withAlpha(t.accent, fade), 3);
	if (pictured)
	{
		const Image picture = image(m.picture);
		if (picture.id != nullptr)
			imageFit(picture, at(48 + 20, top + 14), at(48 + 20 + 68, top + 14 + 68), 8,
					IM_COL32(255, 255, 255, (int)(255 * fade)));
		else
			text(at(48 + 34, top + 28), withAlpha(t.accent, fade), icon::Trophy, Body, 40);
	}
	textFit(at(48 + pad, top + 16), px(w - pad - 24), withAlpha(t.text, fade), m.title, Bold, 26);
	textFit(at(48 + pad, top + 54), px(w - pad - 24), withAlpha(t.dim, fade), m.text, Body, 22);
	return h;
}

namespace
{
// Draws `fill` clipped to each part of the screen outside the game's picture:
// the picture is under the interface's layers, so nothing may cover it.
template <typename Fn>
void besidePicture(ImDrawList *list, ImVec2 p0, ImVec2 p1, Fn fill)
{
	const float W = width(), H = height();
	const ImVec2 parts[4][2] = {
		{ ImVec2(0, 0), ImVec2(W, p0.y) }, { ImVec2(0, p1.y), ImVec2(W, H) },
		{ ImVec2(0, p0.y), ImVec2(p0.x, p1.y) }, { ImVec2(p1.x, p0.y), ImVec2(W, p1.y) },
	};
	for (const auto& part : parts)
	{
		if (part[1].x - part[0].x < 1.f || part[1].y - part[0].y < 1.f)
			continue;
		list->PushClipRect(part[0], part[1], true);
		fill();
		list->PopClipRect();
	}
}
}

void drawBorder(ImDrawList *list, void *texture, float u, float v, ImVec2 p0, ImVec2 p1)
{
	const float W = width(), H = height();
	const int kind = options::frontend().border;
	// A picture that fills the screen has nothing beside it.
	if (kind == 0 || (p0.x < 2 && p0.y < 2))
		return;
	if (kind == 1)
	{
		// The picture's own light: the picture blurred wide and soft, over the
		// whole screen, as a lit screen throws its colours on the wall behind.
		void *soft = display::ambient(texture, u, v);
		if (soft == nullptr)
			return;
		// Spread to cover the screen, keeping the picture's shape, and a
		// little larger still, so the blur's soft edge is off the screen.
		const float pictureAspect = (p1.x - p0.x) / std::max(p1.y - p0.y, 1.f);
		float sw = W, sh = W / pictureAspect;
		if (sh < H)
		{
			sh = H;
			sw = H * pictureAspect;
		}
		sw *= 1.12f;
		sh *= 1.12f;
		const ImVec2 a((W - sw) * 0.5f, (H - sh) * 0.5f);
		besidePicture(list, p0, p1, [&] {
			list->AddImage((ImTextureID)soft, a, ImVec2(a.x + sw, a.y + sh), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(235, 235, 235, 255));
		});
		// Dimmer towards the screen's far edges, so the picture stays what is
		// looked at, and a soft shadow where the picture stands on the light.
		const ImU32 none = IM_COL32(0, 0, 0, 0), edge = IM_COL32(0, 0, 0, 110), shade = IM_COL32(0, 0, 0, 120);
		list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(p0.x, H), edge, none, none, edge);
		list->AddRectFilledMultiColor(ImVec2(p1.x, 0), ImVec2(W, H), none, edge, edge, none);
		const float reach = std::min(px(40.f), p0.x);
		if (reach > 1.f)
		{
			list->AddRectFilledMultiColor(ImVec2(p0.x - reach, p0.y), ImVec2(p0.x, p1.y), none, shade, shade, none);
			list->AddRectFilledMultiColor(ImVec2(p1.x, p0.y), ImVec2(p1.x + reach, p1.y), shade, none, none, shade);
		}
		if (p0.y > 1.f)
		{
			const float up = std::min(px(40.f), p0.y);
			list->AddRectFilledMultiColor(ImVec2(p0.x, p0.y - up), ImVec2(p1.x, p0.y), none, none, shade, shade);
			list->AddRectFilledMultiColor(ImVec2(p0.x, p1.y), ImVec2(p1.x, p1.y + up), shade, shade, none, none);
		}
	}
	else if (kind == 4)
	{
		// The picture carried on past its edges: each edge mirrored outwards at
		// the picture's own scale, blurred so that shapes stay but detail goes,
		// and fading towards the screen's edges.
		void *soft = display::ambient(texture, u, v, 3);
		if (soft == nullptr)
			return;
		const float pw = std::max(p1.x - p0.x, 1.f), ph = std::max(p1.y - p0.y, 1.f);
		const ImU32 tint = IM_COL32(225, 225, 225, 255);
		const float left = std::min(p0.x / pw, 0.5f), right = std::min((W - p1.x) / pw, 0.5f);
		const float above = std::min(p0.y / ph, 0.5f), below = std::min((H - p1.y) / ph, 0.5f);
		// Beside: the picture's rows, mirrored; above and below: its columns.
		if (p0.x > 1.f)
			list->AddImage((ImTextureID)soft, ImVec2(0, p0.y), ImVec2(p0.x, p1.y), ImVec2(left, 0), ImVec2(0, 1), tint);
		if (W - p1.x > 1.f)
			list->AddImage((ImTextureID)soft, ImVec2(p1.x, p0.y), ImVec2(W, p1.y), ImVec2(1, 0), ImVec2(1 - right, 1), tint);
		if (p0.y > 1.f)
			list->AddImage((ImTextureID)soft, ImVec2(p0.x, 0), ImVec2(p1.x, p0.y), ImVec2(0, above), ImVec2(1, 0), tint);
		if (H - p1.y > 1.f)
			list->AddImage((ImTextureID)soft, ImVec2(p0.x, p1.y), ImVec2(p1.x, H), ImVec2(0, 1), ImVec2(1, 1 - below), tint);
		// The corners, mirrored both ways.
		if (p0.x > 1.f && p0.y > 1.f)
			list->AddImage((ImTextureID)soft, ImVec2(0, 0), ImVec2(p0.x, p0.y), ImVec2(left, above), ImVec2(0, 0), tint);
		if (W - p1.x > 1.f && p0.y > 1.f)
			list->AddImage((ImTextureID)soft, ImVec2(p1.x, 0), ImVec2(W, p0.y), ImVec2(1, above), ImVec2(1 - right, 0), tint);
		if (p0.x > 1.f && H - p1.y > 1.f)
			list->AddImage((ImTextureID)soft, ImVec2(0, p1.y), ImVec2(p0.x, H), ImVec2(left, 1), ImVec2(0, 1 - below), tint);
		if (W - p1.x > 1.f && H - p1.y > 1.f)
			list->AddImage((ImTextureID)soft, ImVec2(p1.x, p1.y), ImVec2(W, H), ImVec2(1, 1), ImVec2(1 - right, 1 - below), tint);
		// Darker towards the screen's edges, from the picture's own edge out.
		const ImU32 none = IM_COL32(0, 0, 0, 0), edge = IM_COL32(0, 0, 0, 170);
		if (p0.x > 1.f)
			list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(p0.x, H), edge, none, none, edge);
		if (W - p1.x > 1.f)
			list->AddRectFilledMultiColor(ImVec2(p1.x, 0), ImVec2(W, H), none, edge, edge, none);
		if (p0.y > 1.f)
			list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, p0.y), edge, edge, none, none);
		if (H - p1.y > 1.f)
			list->AddRectFilledMultiColor(ImVec2(0, p1.y), ImVec2(W, H), none, none, edge, edge);
	}
	else if (kind == 2)
	{
		// A quiet gradient in the accent colour.
		const Theme& t = theme();
		const ImU32 top = mix(IM_COL32(6, 8, 14, 255), t.accent, 0.20f), bottom = mix(IM_COL32(2, 3, 6, 255), t.accent, 0.04f);
		besidePicture(list, p0, p1, [&] { list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, H), top, top, bottom, bottom); });
	}
	else
	{
		// A picture of the user's: one for this game, or one for all.
		static std::string chosenFor, chosenFile;
		const std::string serial = host::game().serial;
		if (chosenFor != serial || chosenFile.empty())
		{
			chosenFor = serial;
			chosenFile = "none";
			for (const std::string& name : { serial, std::string("default") })
				for (const char *ext : { ".png", ".jpg", ".jpeg" })
					if (chosenFile == "none" && !name.empty() && fileExists(rootDir + "borders/" + name + ext))
						chosenFile = rootDir + "borders/" + name + ext;
		}
		const Image picture = chosenFile == "none" ? Image() : image(chosenFile);
		if (picture.id == nullptr || picture.width <= 0)
			return;
		// Over the whole screen, cut to its shape.
		const float aspect = (float)picture.width / (float)picture.height, screen = W / H;
		ImVec2 uv0(0, 0), uv1(1, 1);
		if (aspect > screen)
		{
			const float part = screen / aspect;
			uv0.x = (1 - part) * 0.5f;
			uv1.x = 1 - uv0.x;
		}
		else
		{
			const float part = aspect / screen;
			uv0.y = (1 - part) * 0.5f;
			uv1.y = 1 - uv0.y;
		}
		besidePicture(list, p0, p1, [&] { list->AddImage((ImTextureID)picture.id, ImVec2(0, 0), ImVec2(W, H), uv0, uv1); });
	}
}

void drawScanlines(ImDrawList *list, ImVec2 p0, ImVec2 p1)
{
	const int kind = options::frontend().crt;
	int lines = host::nativeLines();
	// 4 and above are crt-guest-advanced, drawn into the picture itself.
	if (kind == 0 || kind > 3 || lines < 100)
		return;
	const float high = p1.y - p0.y;
	// A picture of 480 lines is two fields of 240: the tube's lines are the field's.
	if (high / (float)lines < 3.f)
		lines /= 2;
	const float pitch = high / (float)lines;
	if (lines < 100 || pitch < 3.f)
		return;
	// The dark between two lines: how much of a line's height, and how dark.
	static const float part[4] = { 0, 0.30f, 0.42f, 0.42f };
	static const int dark[4] = { 0, 70, 125, 125 };
	const float band = std::max(pitch * part[kind], 1.f);
	const ImU32 colour = IM_COL32(0, 0, 0, dark[kind]), soft = IM_COL32(0, 0, 0, dark[kind] / 3);
	for (int i = 0; i < lines; i++)
	{
		const float y = p0.y + pitch * (float)(i + 1) - band;
		list->AddRectFilled(ImVec2(p0.x, y), ImVec2(p1.x, y + band), colour);
		// Its edge towards the line is softer than its middle.
		if (band >= 3.f)
			list->AddRectFilled(ImVec2(p0.x, y - 1.f), ImVec2(p1.x, y), soft);
	}
	if (kind == 3)
	{
		// The shadow mask: a fine dark stripe every third pixel across.
		const float step = std::max(std::round((p1.y - p0.y) / 720.f), 1.f) * 3.f;
		const ImU32 stripe = IM_COL32(0, 0, 0, 46);
		for (float x = p0.x; x < p1.x; x += step)
			list->AddRectFilled(ImVec2(x, p0.y), ImVec2(x + step / 3.f, p1.y), stripe);
	}
}

// ------------------------------------------------------------ the idle swan

bool idleSwan(bool allowed)
{
	static bool asleep;
	static double since;
	double limit = options::frontend().idleMinutes * 60.0;
#if defined(SWANSTATION_HOST)
	// A test does not wait minutes.
	if (const char *seconds = getenv("SWANSTATION_IDLE_SECONDS"))
		limit = atof(seconds);
#endif
	const double idle = clock() - lastInputAt;
	if (!allowed || limit <= 0)
	{
		asleep = false;
		return false;
	}
	if (!asleep)
	{
		if (idle < limit)
			return false;
		asleep = true;
		since = clock();
	}
	else if (idle < 0.5)
	{
		// A button: awake, and the button is not also something chosen.
		asleep = false;
		consumeInput();
		return false;
	}
	// Night over the water, and the swan across it, there and back.
	const Theme& t = theme();
	const float W = unitsWide(), H = unitsHigh();
	const float time = (float)(clock() - since);
	background()->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(width(), height()), IM_COL32(4, 7, 18, 255),
			IM_COL32(4, 7, 18, 255), IM_COL32(1, 2, 6, 255), IM_COL32(1, 2, 6, 255));
	const float in_ = motion() == MotionOff ? 1.f : std::clamp(time / 2.f, 0.f, 1.f);
	waves(0.5f * in_);
	const float crossing = 46.f;									// seconds from one side to the other
	const float lap = std::fmod(time / crossing, 2.f);				// 0..1 to the left, 1..2 back
	const float along = lap < 1.f ? lap : 2.f - lap;
	const float size = H * 0.20f;
	const float x = W * 0.88f - (W * 0.76f) * (motion() == MotionOff ? 0.5f : along) - size * 0.5f;
	const float y = H * 0.80f - size * 0.78f + std::sin(time * 1.1f) * 4.f;
	SwanPose pose = swanLive(clock(), at(x, y), px(size));
	// It turns round at each side.
	const float turn = std::min(std::fmod(time, crossing), crossing - std::fmod(time, crossing));
	pose.face = (lap < 1.f ? 1.f : -1.f) * (motion() == MotionOff ? 1.f : std::clamp(turn / 0.8f, 0.f, 1.f) * 2.f - 1.f
			+ (turn >= 0.8f ? 0.f : 0.f));
	if (std::fabs(pose.face) < 0.05f)
		pose.face = 0.05f;
	pose.tilt = 0.02f * std::sin(time * 1.3f);
	swan(at(x, y), px(size), pose, in_);
	const std::string now_ = host::clockText();
	if (!now_.empty())
		textCentred(at(W * 0.5f, H * 0.24f), withAlpha(t.dim, 0.55f * in_), now_, Huge, 92);
	textCentred(at(W * 0.5f, H - 70), withAlpha(t.faint, 0.6f * in_), "Any button", Body, 22);
	return true;
}

void startNotices()
{
	static bool said;
	if (said)
		return;
	said = true;
	// Pushed first, so that anything more pressing below is seen before it.
	options::Frontend& settings = options::frontend();
	if (settings.seenBuild < BuildNumber)
	{
		const int before = settings.seenBuild;
		settings.seenBuild = BuildNumber;
		options::saveFrontend();
		if (before > 0)
			push(Page::WhatsNew, before);
	}
	if (startedSafely())
		inform("A safe start", "The last time PSSwanStation started, it did not get as far as the library. This start was "
				"made as plainly as can be: inside the sandbox (so without USB drives, and with the files in the title's "
				"own folder) and at 59.94 Hz. If the trouble came after a setting was changed, change it back now; "
				"holding L1 and R1 while PSSwanStation starts offers more.");
	const int filesAt = options::frontend().filesAt;
	if (filesAt != 0 && !outsideAvailable())
		message("Your files cannot be reached", std::string("Your files are kept ")
				+ (filesAt == 2 ? std::string("on a USB drive (its ") + storage::UsbFolder + " folder)"
				: filesAt == 4 ? std::string("in a folder of your choice")
				: std::string("in ") + storage::OutsideDir)
				+ ", and this start cannot use them: " + outsideProblem() + ". Until that is put right, PSSwanStation "
				"uses the files in its own folder (" + shownApp() + "), which are as they were when the files moved. "
				"A game started now saves there, not where your files are kept.");
	// Sleep-safe saving: the console closed the title while a game ran.
	host::LaunchedGame interrupted;
	if (host::interruptedGame(interrupted))
	{
		host::forgetInterruptedGame();
		std::string when;
		if (host::stateExistsFor(interrupted.path, host::ResumeSlot, &when))
		{
			library::Game game;
			game.path = interrupted.path;
			game.name = interrupted.name;
			game.fileTitle = interrupted.fileTitle.empty() ? fileTitle(interrupted.path) : interrupted.fileTitle;
			game.region = interrupted.region;
			game.discs = interrupted.discs;
			game.source = interrupted.source;
			const int disc = interrupted.disc;
			push(Page::Confirm, 0, 0, "Continue " + game.name + "?",
					"PSSwanStation was closed while " + game.name + " was running: the console went to rest mode, "
					"or closed it. Its sleep-safe save is from " + when + ". Continue from there?\n\nThe state stays "
					"with the game's other states either way (Continue, in its details).",
					[game, disc] { launch(game, host::ResumeSlot, disc); });
		}
	}
}

// ----------------------------------------------------- rows for other pages

namespace
{
// The emulator settings a picture preset sets. Original: the PlayStation's own
// picture, as pSX (psxfin) shows it: drawn by the software renderer at the
// console's resolution, its colours and dithering, its interlacing and
// timing, its CPU, memory and CD speed, the edges a television hid cropped,
// nothing added. Original on a TV: the same through a composite signal and a
// curved picture tube. Fast, Normal, Enhanced, Beautiful: the hardware
// renderer at 2x, 4x, 6x and 8x, with more of PGXP and full colour as they
// go; edges are smoothed by the resolution, not MSAA, which (like the PGXP
// depth buffer) would turn accurate blending off. Speedrun: the picture as
// the PlayStation drew it, square pixels, nothing that changes its timing.
constexpr int PresetCount = 7;
const char *const presetNames[PresetCount + 1] = { "As set", "Original", "Original on a TV", "Fast", "Normal", "Enhanced",
	"Beautiful", "Speedrun" };
struct Preset
{
	const char *key;
	// Original, on a TV, Fast, Normal, Enhanced, Beautiful, Speedrun; null leaves it as it is.
	const char *values[PresetCount];
};
const Preset presetOptions[] = {
	{ "swanstation_GPU_Renderer", { "Software", "Software", "Vulkan", "Vulkan", "Vulkan", "Vulkan", nullptr } },
	{ "swanstation_GPU_ResolutionScale", { "1", "1", "2", "4", "6", "8", "1" } },
	{ "swanstation_GPU_TextureFilter", { "Nearest", "Nearest", "Nearest", "Nearest", "Nearest", "JINC2", "Nearest" } },
	{ "swanstation_GPU_TrueColor", { "false", "false", "false", "true", "true", "true", "false" } },
	{ "swanstation_GPU_ScaledDithering", { "false", "false", "true", "true", "true", "true", "false" } },
	{ "swanstation_GPU_DisableInterlacing", { "false", "false", "true", "true", "true", "true", "false" } },
	{ "swanstation_GPU_ForceNTSCTimings", { "false", "false", nullptr, nullptr, nullptr, nullptr, "false" } },
	{ "swanstation_Display_Force4_3For24Bit", { "false", "false", nullptr, nullptr, nullptr, nullptr, "false" } },
	{ "swanstation_GPU_ChromaSmoothing24Bit", { "false", "false", "false", "true", "true", "true", "false" } },
	{ "swanstation_GPU_MDECDeblocking", { "false", "false", nullptr, nullptr, nullptr, nullptr, "false" } },
	{ "swanstation_GPU_WidescreenHack", { "false", "false", nullptr, nullptr, nullptr, nullptr, "false" } },
	{ "swanstation_GPU_CloseGaps", { "false", "false", "false", "true", "true", "true", "false" } },
	{ "swanstation_GPU_PGXPEnable", { "false", "false", "true", "true", "true", "true", "false" } },
	{ "swanstation_GPU_PGXPCulling", { "false", "false", "true", "true", "true", "true", "false" } },
	{ "swanstation_GPU_PGXPTextureCorrection", { "false", "false", "false", "true", "true", "true", "false" } },
	{ "swanstation_GPU_PGXPColorCorrection", { "false", "false", "false", "false", "false", "true", "false" } },
	{ "swanstation_GPU_PGXPDepthBuffer", { "false", "false", "false", "false", "false", "false", "false" } },
	{ "swanstation_GPU_MSAA", { "1", "1", "1", "1", "1", "1", "1" } },
	{ "swanstation_GPU_DownsampleMode", { "Disabled", "Disabled", "Disabled", "Disabled", "Disabled", "Disabled", "Disabled" } },
	{ "swanstation_GPU_AccurateBlending", { "true", "true", "true", "true", "true", "true", "true" } },
	{ "swanstation_GPU_ExactLines", { "true", "true", "true", "true", "true", "true", "true" } },
	{ "swanstation_TextureReplacements_EnableTextureBlocks", { "false", "false", nullptr, nullptr, nullptr, nullptr, "false" } },
	{ "swanstation_TextureReplacements_EnableVRAMWriteReplacements",
		{ "false", "false", nullptr, nullptr, nullptr, nullptr, "false" } },
	{ "swanstation_CPU_Overclock", { "100", "100", nullptr, nullptr, nullptr, nullptr, "100" } },
	{ "swanstation_CPU_RecompilerICache", { "true", "true", nullptr, nullptr, nullptr, nullptr, nullptr } },
	{ "swanstation_Console_Enable8MBRAM", { "false", "false", nullptr, nullptr, nullptr, nullptr, "false" } },
	{ "swanstation_Main_RunaheadFrameCount", { "0", "0", nullptr, nullptr, nullptr, nullptr, "0" } },
	{ "swanstation_CDROM_ReadSpeedup", { "1", "1", nullptr, nullptr, nullptr, nullptr, "1" } },
	{ "swanstation_CDROM_SeekSpeedup", { "1", "1", nullptr, nullptr, nullptr, nullptr, "1" } },
	{ "swanstation_Display_CropMode", { "Overscan", "Overscan", nullptr, nullptr, nullptr, nullptr, nullptr } },
	{ "swanstation_Display_AspectRatio", { "4:3", "4:3", nullptr, nullptr, nullptr, nullptr, nullptr } },
};
// And the title's own picture settings each sets. -1 leaves it as it is.
struct PresetLook
{
	const char *name;
	const char *label;		// for "Differences From Original"
	int values[PresetCount];
};
const PresetLook presetLook[] = {
	{ "crt", "CRT Shader", { 0, 5, 0, 0, 0, 0, 0 } },
	{ "signal", "Video Signal Simulation", { 0, 3, 0, 0, 0, 0, 0 } },
	{ "scaler", "Scaling Filter", { 2, 0, 2, 2, 2, 5, 1 } },
	{ "frame_generation", "Frame Generation", { 0, 0, -1, -1, -1, -1, 0 } },
	{ "fg_runahead", "Frame Generation Run-Ahead", { 0, 0, -1, -1, -1, -1, 0 } },
	{ "dynamic_resolution", "Adaptive Resolution Scale", { 0, 0, -1, -1, -1, -1, 0 } },
	{ "widescreen_patch", "Use Widescreen Patches", { 0, 0, -1, -1, -1, -1, 0 } },
	{ "brightness", "Brightness", { 10, 10, -1, -1, -1, -1, 10 } },
	{ "contrast", "Contrast", { 10, 10, -1, -1, -1, -1, 10 } },
	{ "saturation", "Saturation", { 10, 10, -1, -1, -1, -1, 10 } },
	{ "gamma", "Gamma", { 10, 10, -1, -1, -1, -1, 10 } },
	{ "grain", "Film Grain", { 0, 0, -1, -1, -1, -1, 0 } },
	{ "black_frames", "Black Frame Insertion", { 0, 0, -1, -1, -1, -1, 0 } },
};

// For every game, or for the loaded one alone.
void applyPreset(int preset, bool forGame)
{
	options::setPicture("preset", preset, forGame);
	if (preset >= 1 && preset <= PresetCount)
	{
		for (const Preset& option : presetOptions)
			if (option.values[preset - 1] != nullptr && options::find(option.key) != nullptr)
				options::set(option.key, option.values[preset - 1], forGame);
		for (const PresetLook& look : presetLook)
			if (look.values[preset - 1] >= 0)
				options::setPicture(look.name, look.values[preset - 1], forGame);
	}
}

// The game goes back to the picture settings every game has.
void clearGamePreset()
{
	for (const Preset& option : presetOptions)
		options::clearGameValue(option.key);
	options::clearGamePicture("preset");
	for (const PresetLook& look : presetLook)
		options::clearGamePicture(look.name);
}

// What is not as the PlayStation had it, in force now (the running game's own
// values over everyone's): Original's settings that differ.
struct Difference
{
	std::string label, now, original;
	std::function<void()> reset;
};
std::vector<Difference> differences()
{
	std::vector<Difference> out;
	const bool game = !options::gameSerial().empty();
	const auto is = [](const char *key, const char *value) {
		const char *have = options::own(key);
		return have != nullptr && !strcmp(have, value);
	};
	// Only what changes something: the hardware renderer's own settings mean
	// nothing to the software renderer, nor PGXP's parts while it is off.
	const bool software = is("swanstation_GPU_Renderer", "Software");
	const bool pgxp = is("swanstation_GPU_PGXPEnable", "true");
	static const char *const hardwareOnly[] = { "swanstation_GPU_ResolutionScale", "swanstation_GPU_TextureFilter",
		"swanstation_GPU_TrueColor", "swanstation_GPU_ScaledDithering", "swanstation_GPU_CloseGaps",
		"swanstation_GPU_PGXPEnable", "swanstation_GPU_PGXPCulling", "swanstation_GPU_PGXPTextureCorrection",
		"swanstation_GPU_PGXPColorCorrection", "swanstation_GPU_PGXPDepthBuffer", "swanstation_GPU_MSAA",
		"swanstation_GPU_DownsampleMode", "swanstation_GPU_AccurateBlending", "swanstation_GPU_ExactLines",
		"swanstation_GPU_ChromaSmoothing24Bit", "swanstation_TextureReplacements_EnableTextureBlocks",
		"swanstation_TextureReplacements_EnableVRAMWriteReplacements" };
	for (const Preset& option : presetOptions)
	{
		const char *want = option.values[0];
		const options::Option *o = options::find(option.key);
		const char *have = options::own(option.key);
		if (want == nullptr || o == nullptr || o->hidden || have == nullptr || !strcmp(have, want))
			continue;
		if (software && std::any_of(std::begin(hardwareOnly), std::end(hardwareOnly),
				[&](const char *key) { return !strcmp(key, option.key); }))
			continue;
		if (!pgxp && strncmp(option.key, "swanstation_GPU_PGXP", 20) == 0 && strcmp(option.key, "swanstation_GPU_PGXPEnable") != 0)
			continue;
		const std::string key = option.key, value = want;
		out.push_back({ o->name, options::label(*o, have), options::label(*o, want), [key, value, game] {
			options::set(key, value, game && options::hasGameValue(key));
		} });
	}
	// The title's own settings, by their names as the settings pages give them.
	const auto lookName = [](const std::string& name, int value) -> std::string {
		if (name == "crt")
		{
			static const char *const simple[4] = { "Off", "Soft scanlines", "Scanlines", "Scanlines and mask" };
			if (value >= 0 && value < 4)
				return simple[value];
			const std::vector<std::string> names = display::crtPresetNames();
			return value - 4 < (int)names.size() ? names[(size_t)(value - 4)] : format("%d", value);
		}
		if (name == "signal")
		{
			static const char *const names[4] = { "As it is", "The dither undone", "S-Video", "Composite" };
			return value >= 0 && value < 4 ? names[value] : format("%d", value);
		}
		if (name == "scaler")
		{
			static const char *const names[7] = { "Smooth", "Square pixels", "Sharp bilinear", "FSR 1", "NIS", "CAS", "MMPX" };
			return value >= 0 && value < 7 ? names[value] : format("%d", value);
		}
		if (name == "frame_generation")
			return value == 0 ? "Off" : "On";
		if (name == "brightness" || name == "contrast" || name == "saturation" || name == "gamma")
			return format("%d%%", 50 + value * 5);
		if (name == "grain")
		{
			static const char *const names[4] = { "Off", "Light", "Medium", "Strong" };
			return value >= 0 && value < 4 ? names[value] : format("%d", value);
		}
		return value == 0 ? "Off" : "On";
	};
	// The game's own widescreen does something only with the picture set wide.
	const bool wide = !is("swanstation_Display_AspectRatio", "4:3");
	for (const PresetLook& look : presetLook)
	{
		const int want = look.values[0], have = options::picture(look.name, true);
		if (want < 0 || have == want || (!wide && !strcmp(look.name, "widescreen_patch")))
			continue;
		const std::string name = look.name;
		out.push_back({ look.label, lookName(name, have), lookName(name, want), [name, want, game] {
			options::setPicture(name, want, game && options::hasGamePicture(name));
		} });
	}
	return out;
}

// A row for one of the picture settings a game can have of its own
// (options::setPicture): in Settings it shows and sets the value for every
// game, in Game settings the loaded game's.
Item pictureChoice(bool forGame, const char *name, const std::string& label, std::vector<std::string> names,
		const std::string& info, std::function<void()> changed = {})
{
	Item item;
	item.label = label;
	item.info = info;
	item.key = std::string("picture:") + name;
	item.choices = std::move(names);
	item.current = std::clamp(options::picture(name, forGame), 0, (int)item.choices.size() - 1);
	item.value = item.choices[item.current];
	const bool own = options::hasGamePicture(name);
	const std::string key = name;
	item.choose = [key, forGame, changed](int index) {
		options::setPicture(key, index, forGame);
		if (changed)
			changed();
	};
	if (forGame)
	{
		if (own)
		{
			item.mark = 1;
			item.alt = [key, changed] {
				options::clearGamePicture(key);
				if (changed)
					changed();
			};
			item.altHint = "Use the general value";
		}
	}
	else if (own)
		item.note = "The running game has its own value for this (Game Settings).";
	return item;
}

}

void pictureItems(bool forGame, std::vector<Item>& items)
{
	const auto now_ = [forGame](const char *name) { return options::picture(name, forGame); };
	items.push_back(pictureChoice(forGame, "scaling", "Picture size",
			{ "Fit the screen", "Whole multiples", "Stretch" },
			"Fit keeps the picture's shape and makes it as large as the screen allows. Whole multiples only "
			"enlarges by 2x, 3x and so on, which keeps the software renderer's pixels even. Stretch fills the "
			"screen and distorts."));
	const int scaler = now_("scaler");
	const int crt = now_("crt");
	{
		Item item = pictureChoice(forGame, "scaler", "Scaling filter",
				{ "Smooth", "Square pixels", "Sharp bilinear", "FSR 1", "NIS", "CAS", "MMPX" },
				"How the picture is enlarged to the screen. Smooth blends neighbouring pixels. Square pixels shows them "
				"as sharp squares, uneven when the size is not a whole multiple. Sharp bilinear grows each pixel to a "
				"square first and blends only the step between two, so pixels stay crisp and even at any size. FSR 1 "
				"(AMD FidelityFX Super Resolution) and NIS (NVIDIA Image Scaling) enlarge with edge-aware filters and "
				"sharpen the result, so a lower Internal Resolution Scale (Enhancement) looks closer to a high one and "
				"costs less. CAS (AMD Contrast Adaptive Sharpening) enlarges smoothly, then sharpens fine detail "
				"without halos. MMPX (for pixel art) doubles each pixel the way an artist would draw it larger, keeping "
				"lines one colour and corners sharp, then grows it with sharp bilinear: for 2D games at the "
				"PlayStation's own resolution (Internal Resolution Scale 1x, or the software renderer). A picture "
				"already as large as the screen is left as it is.");
		if (crt >= 4)
		{
			item.enabled = false;
			item.value = "By the picture tube";
		}
		items.push_back(item);
	}
	{
		Item item = pictureChoice(forGame, "fsr_sharpness", "Sharpening", { "Soft", "Normal", "Sharp" },
				"How strongly FSR 1, NIS or CAS sharpens the enlarged picture.");
		item.enabled = scaler >= 3 && scaler <= 5 && crt < 4;
		items.push_back(item);
	}
	{
		Item item = pictureChoice(forGame, "preset", "Picture preset",
				std::vector<std::string>(std::begin(presetNames), std::end(presetNames)),
				std::string(forGame ? "Sets the emulator's picture settings for this game alone, at once."
				: "Sets the emulator's picture settings for every game at once.") + " Original: the PlayStation's own "
				"picture, as the console drew it: its resolution (the software renderer), colours and dithering, its "
				"interlacing, timing and speed, the edges a television hid cropped, the cracks between polygons left as "
				"they were; nothing added. Original on a TV: the same through a composite signal and a curved picture "
				"tube. Fast: twice the resolution, steady polygons (PGXP). Normal: four times, full colour, straight "
				"textures, gaps closed. Enhanced: six times. Beautiful: eight times, smoothed textures (JINC2), sharpened "
				"(CAS). Edges are smoothed by the resolution rather than MSAA, which would turn accurate blending off. "
				"Speedrun: as the PlayStation drew it, square pixels, nothing that changes its timing. Each setting can "
				"still be changed by itself; \"Differences From Original\" lists what is not as the console had it"
				+ (forGame ? "." : ", and a game's own settings stay above these."));
		item.choose = [forGame](int i) { applyPreset(i, forGame); };
		if (forGame && item.alt)
		{
			item.alt = [] { clearGamePreset(); };
			item.altHint = "Use the general values";
		}
		items.push_back(item);
	}
	{
		const size_t n = differences().size();
		Item item = action(icon::List, "Differs from the original", "What is not as the PlayStation had it: each "
				"enhancement in force, to put back one by one or all at once.", [] { push(Page::Original); });
		item.value = n == 0 ? std::string("Nothing") : format("%zu setting%s", n, n == 1 ? "" : "s");
		items.push_back(item);
	}
	{
		std::vector<std::string> tubes = { "Off", "Soft scanlines", "Scanlines", "Scanlines and mask" };
		const std::vector<std::string> names = display::crtPresetNames();
		const size_t own = names.size() - std::min(names.size(), slangimport::imported().size());
		for (size_t i = 0; i < names.size(); i++)
			tubes.push_back((i < own ? "CRT: " : "Preset: ") + names[i]);
		items.push_back(pictureChoice(forGame, "crt", "Picture tube", tubes,
				"The look of a television's picture tube, which these games were made for. The first three draw the "
				"dark between its lines over the picture, the mask adds its fine vertical stripes. The CRT kinds are "
				"crt-guest-advanced by guest(r), from the libretro shaders: the beam's shape, the glow and bloom of "
				"bright parts, the phosphor mask, the curved glass and the colours of a real tube. Home television: a "
				"curved set with a shadow mask. Studio monitor: a flat, sharp professional monitor with an aperture "
				"grille. Arcade monitor: curved, bright, with a slot mask. Soft: gentle lines, little mask. Guest's own: "
				"the shader as its author set it. These take the place of the scaling filter, and ask more of the "
				"graphics processor than the rest. The presets after them were brought in from a USB drive (below)."));
		items.push_back(action(icon::Download, "Shader presets from USB", "Brings in a libretro slang preset (.slangp) "
				"from a USB drive's " + std::string(storage::UsbFolder) + "/shaders folder: it is compiled on the console "
				"and offered under Picture tube.", [] { push(Page::Shaders); }));
	}
	items.push_back(pictureChoice(forGame, "signal", "Video signal",
			{ "As it is", "Dither smoothed", "S-Video", "Composite" },
			"What reached a television's input. Dither smoothed undoes the fine checkered pattern the PlayStation "
			"mixes into its colours (most visible at the original resolution with True Colour off), keeping edges. "
			"S-Video softens the colours a little against the brightness. Composite carries the colour on the "
			"brightness, as most homes had it: softer, with colour fringes on fine detail and the dither blended "
			"into smooth colour, as the games' artists saw it."));
	{
		std::vector<std::string> steps;
		for (int i = 0; i <= 20; i++)
			steps.push_back(format("%d%%", 50 + i * 5));
		items.push_back(pictureChoice(forGame, "brightness", "Brightness", steps, "The picture's brightness."));
		items.push_back(pictureChoice(forGame, "contrast", "Contrast", steps, "How far apart its darks and lights are."));
		items.push_back(pictureChoice(forGame, "saturation", "Colour", steps, "How strong its colours are; 50% is close to "
				"grey."));
		std::vector<std::string> gammas;
		for (int i = 0; i <= 20; i++)
			gammas.push_back(format("%.2f", 0.5 + i * 0.05));
		items.push_back(pictureChoice(forGame, "gamma", "Gamma", gammas, "Above 1.00 lightens the middle tones, below "
				"darkens them; black and white stay."));
	}
	items.push_back(pictureChoice(forGame, "grain", "Film grain", { "Off", "Light", "Medium", "Strong" },
			"A fine, moving grain over the picture, as film has: a new pattern every frame, strongest in the middle "
			"tones. It softens flat colour and banding, and gives pre-rendered backgrounds a little life. Each grain is "
			"two pixels at 1080p and four at 4K."));
	items.push_back(pictureChoice(forGame, "border", "Beside the picture",
			{ "Black", "The picture's light", "A gradient", "A picture file", "The picture carried on" },
			"What fills the screen left and right of a 4:3 picture. The picture's light: the picture itself, blurred "
			"wide and soft over the whole screen, as a lit screen throws its colours on the wall behind it. The "
			"picture carried on: its edges continued outwards, blurred, so the picture seems to go on past its "
			"frame. A picture file: " + shownRoot() + "borders/<serial>.png "
			"for one game (SLUS-12345.png), or default.png for all; .jpg works too.",
			[] { display::forgetAmbient(); }));
	items.push_back(pictureChoice(forGame, "dynamic_resolution", "Adaptive resolution", { "Disabled", "Enabled" },
			"While a game cannot keep its own speed at the resolution chosen (Emulator, Internal Resolution Scale), the "
			"resolution is lowered a step at a time until it can, and raised again, a step at a time, once it has kept "
			"its speed for a while; never above the one chosen, nor below half of it. A step remakes the picture "
			"memory: a moment's hitch. A step that did not hold is not tried again until the game is started anew. "
			"Not while fast forwarding, rewinding or paused.",
			[] { host::resetAdaptiveResolution(); }));
	items.push_back(pictureChoice(forGame, "widescreen_patch", "Use the game's own widescreen", { "Disabled", "Enabled" },
			"With the aspect ratio set wide (16:9 and wider, Emulator) or the widescreen hack on, a game that has a "
			"widescreen patch in the patch database uses it by itself: the game's own camera and culling made wide, "
			"rather than the emulator's general widescreen hack, which can leave things popping in at the edges. "
			"The patch for the ratio chosen is preferred; one marked as crashing, or for menus only, is never picked. "
			"A widescreen patch switched on by hand in Cheats is always the one used.",
			[] { cheats::apply(); }));
	items.push_back(pictureChoice(forGame, "pacing", "Frame pacing",
			{ "By the display", "The game's own speed", "The game's own speed, by the clock" },
			"By the display: one frame of the game for each refresh when their rates are within one percent, and "
			"the sound stretched to match; no stutter and no tearing, and the usual choice. The game's own speed: "
			"its exact rate, with a frame dropped or shown twice now and then. By the clock: its exact rate, each "
			"frame handed to the display the moment it is due, which is right for a display with a variable "
			"refresh rate (and for PAL games on one); on other displays it behaves as the second."));
	// 60 Hz or 120 Hz is one setting for every game: the console reads it
	// when PSSwanStation starts, before any game is chosen.
	if (!forGame)
	{
		options::Frontend& f = options::frontend();
		Item item = choice("Display output", f.displayMode, { "60 Hz", "120 Hz", "120 Hz, variable refresh rate" },
				format("What the console is asked for, from the next start. It is at %.2f Hz now. 120 Hz: menus "
				"move at twice the rate, a PAL game's frames fall more evenly, and black frame insertion "
				"becomes possible; a display that cannot do 120 Hz stays at 60. The third declares, as games "
				"that support it do, that a variable refresh rate may stay on, and asks the output to leave its "
				"fixed rate, so each frame is shown as soon as it is ready on a TV with VRR (where the console "
				"offers it: the boot log says): use it with \"by the clock\" above. If the screen stays dark afterwards, hold "
				"L1 and R1 while PSSwanStation starts. This one is for every game: the console reads it when "
				"PSSwanStation starts, before any game is chosen.", display::outputRefreshRate()),
				[](int i) {
					options::frontend().displayMode = i;
					storage::syncDisplayMode(appDir + "sce_sys/param.json", i);
				});
		items.push_back(item);
	}
	// HDR output (as OGBox has it): for every game and the menus, declared
	// in param.json so the console asks the TV for HDR as the title starts.
	if (!forGame)
	{
		options::Frontend& f = options::frontend();
		const std::string why = display::hdrWhy();
		Item item = toggle("HDR", &f.hdr,
				"Sends the picture to the TV as HDR10, with the game's brightest parts brighter (HDR highlights). Needs "
				"the console's own HDR on (Settings, Screen and Video, Video Output) and a TV that takes HDR; without them "
				"the picture stays SDR. Turned on, it begins at the next start of PSSwanStation: the console asks the TV for "
				"HDR as a title starts, and the TV then stays in HDR while PSSwanStation runs, even if this is turned off "
				"meanwhile. Off: the picture as it always was, and the TV is not asked for HDR."
				+ (why.empty() ? std::string() : "\n\nNow: " + why),
				[] { storage::syncHdr(appDir + "sce_sys/param.json", options::frontend().hdr); });
		if (!display::hdrOffered())
		{
			item.enabled = false;
			item.value = "Not offered";
		}
		else if (f.hdr && !display::hdrOn())
			item.value = "Enabled (After Restart)";
		items.push_back(item);
		if (display::hdrOffered() && f.hdr)
		{
			// OGBox's choices: 80 to 400 nits (and BT.2408's 203), and the peak
			// from 400 to 4000 nits or off.
			static const std::vector<int> whites = [] {
				std::vector<int> v;
				for (int n = 80; n <= 400; n += 10)
				{
					v.push_back(n);
					if (n == 200)
						v.push_back(203);
				}
				return v;
			}();
			static const std::vector<int> peaks = { 0, 400, 500, 600, 700, 800, 900, 1000, 1250, 1500, 1750, 2000, 2500,
				3000, 4000 };
			const auto names = [](const std::vector<int>& values) {
				std::vector<std::string> out;
				for (int n : values)
					out.push_back(n == 0 ? std::string("Off") : n == 203 ? std::string("203 nits (reference)")
							: std::to_string(n) + " nits");
				return out;
			};
			const auto nearest = [](const std::vector<int>& values, int n) {
				int at = 0;
				for (int i = 0; i < (int)values.size(); i++)
					if (std::abs(values[(size_t)i] - n) < std::abs(values[(size_t)at] - n))
						at = i;
				return at;
			};
			items.push_back(choice("HDR white level", nearest(whites, f.hdrWhite), names(whites),
					"How bright white is, the menus' and the game's: 203 nits is HDR's reference level; raise it if the "
					"picture looks dim.", [](int i) { options::frontend().hdrWhite = whites[(size_t)i]; }));
			items.push_back(choice("HDR highlights", nearest(peaks, f.hdrHighlights), names(peaks),
					"How far the game's brightest parts are raised: set it to the TV's peak brightness (Adjust HDR "
					"brightness finds it). Off: the picture as an SDR screen shows it, nothing raised.",
					[](int i) { options::frontend().hdrHighlights = peaks[(size_t)i]; }));
			items.push_back(action(icon::Screen, "Adjust HDR brightness",
					"Two test pictures: the TV's peak (for HDR highlights), then the white level.",
					[] {
						if (display::hdrOn())
							push(Page::HdrTest);
						else
							inform("Adjust HDR brightness", "HDR output is not on yet. " + display::hdrWhy());
					}));
		}
	}
	const int generation = now_("frame_generation");
	{
		Item item = pictureChoice(forGame, "black_frames", "Black frame insertion", { "Disabled", "Enabled" },
				"At 120 Hz, every second refresh shows black instead of the same frame again, as a picture tube "
				"went dark between frames: movement is clearer, the picture darker, and some see it flicker. Only "
				"for games at the display's half rate (60 fps games at 119.88 Hz) with pacing by the display.");
		if (display::refreshRate() < 100.f)
		{
			item.enabled = false;
			item.value = "Needs 120 Hz";
		}
		else if (generation != 0)
		{
			item.enabled = false;
			item.value = "Frame generation is on";
		}
		items.push_back(item);
	}
	{
		// What the running game gets of it, in words.
		std::string running;
		if (host::running() && options::frontend().frameGeneration != 0)
		{
			const double pictures = host::picturesPerSecond(), shows = host::shownPerSecond();
			running = format("\n\nThis game is drawing about %.0f pictures a second now, and the screen shows %.0f.", pictures,
					shows);
		}
		items.push_back(pictureChoice(forGame, "frame_generation", "Frame generation", { "Disabled", "Enabled" },
				"Draws pictures of its own between the game's, from how the picture moved, so that movement is "
				"smoother than the game makes it. The title counts how many pictures a second the game really "
				"draws (by where its picture starts, or by whether it drew anything): most PlayStation games draw "
				"30, 20 or fewer, and those are filled up to the screen's 60 (or 120). A game that already draws as "
				"many as the screen shows is left alone; at 120 Hz every game gains. The made pictures are guesses: "
				"where the title cannot tell how something moved it shows the game's own picture there, a moment's "
				"stutter in that place. Between the game's pictures, the game answers the pad a refresh or two "
				"later; ahead of them, it does not. With frame pacing by the clock, the screen shows where the game "
				"is at each of its refreshes, at any rate (best with a variable refresh rate). Not while fast "
				"forwarding or rewinding. The frame rate counter (Settings, Display, Show Frame Rate) shows the game's pictures "
				"and the screen's side by side." + running,
				[] { display::forgetGenerated(); }));
	}
	if (generation != 0)
	{
		const int method = now_("fg_method");
		items.push_back(pictureChoice(forGame, "fg_method", "Generation method", { "PSSwanStation's own", "AMD FSR3 optical flow", "MihawkGen" },
				"Two ways of finding how the picture moved and drawing the pictures between. PSSwanStation's own: its "
				"movement search, with the quality, ahead and movement view settings below. AMD FSR3 optical flow: the "
				"optical flow of AMD's FidelityFX SDK (FSR3), which finds the movement without the game's help; its "
				"interpolation tries several movements for every few pixels and keeps what has not changed for a while (a score, a map) still; on test pictures its "
				"made pictures are about half as far from the true ones as the title's own. It makes one, two or three "
				"pictures between two of the game's, at even steps, so a rate that does not divide the screen's (a PAL "
				"game at 120 Hz) moves a little less evenly; and it makes none ahead. MihawkGen: Mihawk's small trained "
				"network (0.43 million parameters, about 2 ms at 4K on the PS5), which looks at the game's two pictures and "
				"nothing else: it estimates the movement and a mask at four scales, warps both pictures and mixes them, and "
				"leaves what has not moved exactly as it was. On pictures it was not trained on it comes close to research "
				"models many times its size. It makes one, two or three pictures between two of the game's, as the optical "
				"flow does, and none ahead.", [] { display::forgetGenerated(); }));
		{
			Item item = pictureChoice(forGame, "fg_quality", "Generation quality", { "Performance", "Balanced", "Quality" },
					"How hard frame generation works. Performance: less for the graphics processor, decided more "
					"coarsely, for when the frame rate drops with it on. Quality: movement looked for in a finer "
					"picture, decided at the game's own size, and every movement checked from both frames' side, so "
					"that what comes into view or goes out of it is not smeared.", [] { display::forgetGenerated(); });
			if (method == 1 || method == 2)
			{
				item.enabled = false;
				item.value = method == 2 ? "The network's own" : "The optical flow's own";
			}
			items.push_back(item);
		}
		{
			Item item = pictureChoice(forGame, "fg_mode", "Made pictures", { "Between the game's", "Ahead of the game's" },
					"Between: each made picture lies between the game's last two, which needs the latest before the "
					"pictures leading to it can be shown: a little delay, the smoothest result. Ahead: the game's "
					"latest picture is shown the moment it comes, and the made ones carry its movement on until the "
					"next: no delay, more mistakes where movement changes (a turn, a stop).",
					[] { display::forgetGenerated(); });
			if (method == 1 || method == 2)
			{
				item.enabled = false;
				item.value = "Between the game's";
				item.info += method == 2 ? " MihawkGen makes them between only." : " The optical flow makes them between only.";
			}
			items.push_back(item);
		}
		{
			Item item = pictureChoice(forGame, "fg_cap", "Generate up to", { "The screen's rate", "60 a second" },
					"At 120 Hz: the screen's rate makes pictures for all 120 refreshes; 60 a second makes half as many, "
					"each shown for two refreshes, at half the work.");
			if (display::refreshRate() < 100.f)
			{
				item.enabled = false;
				item.value = "The screen is at 60 Hz";
			}
			items.push_back(item);
		}
		items.push_back(pictureChoice(forGame, "fg_videos", "Videos", { "Generate for them too", "Leave them as they are" },
				"The films between a game's scenes are decoded by the PlayStation's video decoder, which the title "
				"sees at work. Their pictures are compressed and often 15 a second: made pictures between them can "
				"look unsteady. Leave them: no made pictures while a film plays."));
		items.push_back(pictureChoice(forGame, "fg_runahead", "Take back the delay", { "Off", "With run-ahead" },
				"While frame generation is on, the emulator runs one frame ahead and shows that (run-ahead): the "
				"game answers the pad a frame sooner, which takes back the delay of pictures made between the "
				"game's. It costs about twice the emulator's work. Not when run-ahead is set by itself (Emulator), "
				"and not in netplay."));
		items.push_back(pictureChoice(forGame, "fg_debug", "Show the movement", { "Disabled", "Enabled" },
				"A view for checking frame generation: over the made pictures, the movement found is shown as a "
				"colour (its way) and a strength (its length), and grey where it is not believed. With the optical "
				"flow: grey no movement, green a movement, red and blue an edge where the frame before's or this one's "
				"side was kept, magenta an edge blended. MihawkGen has no such view."));
	}
}

// "A folder of my choice" (Data Location), also from Library's Data Folder:
// the folder first; Circle in the browser leaves the setting as it was.
static void chooseFilesFolder()
{
	browseFolder("A Folder of My Choice", [](const std::string& folder) {
		std::string why;
		if (!storage::setChosenFolder(appDir, folder, why))
		{
			message("A Folder of My Choice", folder + " cannot be used: " + why + ".");
			return;
		}
		options::frontend().filesAt = 4;
		options::saveFrontend();
		inform("A Folder of My Choice", "From the next start your files are kept in " + folder
				+ ". What is kept now is copied there once, except games (and left where it was).");
	}, storage::UsbFolder);
}

void moreSettings(int kind, std::vector<Item>& items)
{
	options::Frontend& f = options::frontend();
	switch (kind)
	{
	case 7:
	{
		items.push_back(header("Logs"));
		items.push_back(choice("Logs", std::clamp(f.logMode, 0, 2),
				{ "Written as they come", "Only when something goes wrong", "Off" },
				"Written as they come: the boot log (psswanstation-boot.log, kept for this run and the two before it) "
				"is written while PSSwanStation runs, for finding any problem. Only when something goes wrong: its "
				"lines are kept in memory (the session's first 512 KB and its last 8 MB) and written only on a crash, "
				"a notice of a problem, a game that gives no new frame for 15 seconds (then as they come), or "
				"\"Save the log now\": nothing is written otherwise, and the logs of the runs before stay. Off: "
				"nothing is written, not even a crash report. Used from the next start of PSSwanStation.",
				[](int i) { options::frontend().logMode = i; }));
		{
			const bool usb = !platform::usbDataDir().empty();
			Item item = choice("Where the logs are kept", std::clamp(f.logPlace, 0, 1),
					{ "The title's folder", "A USB drive" },
					"The title's folder: on the console (" + appDir + "). A USB drive: in PSSwanStation on the drive, "
					"so the logs do not wear the console's storage; without a drive that can be written to, the "
					"title's folder. Needs \"USB drives\" on. Used from the next start of PSSwanStation.",
					[](int i) { options::frontend().logPlace = i; });
			if (f.logPlace == 1 && !usb)
				item.value = "A USB drive (none now)";
			items.push_back(std::move(item));
		}
		items.push_back(choice("What the logs keep", std::clamp(f.logDetail, 0, 2),
				{ "The boot log", "Boot log and emulator's log", "Everything" },
				"The boot log: the start-up, what goes wrong, and each game's summary. Boot log and emulator's log: "
				"also logs/psswanstation.log, the emulator's and the graphics driver's own messages (with the logs "
				"written as they come). Everything: all the emulator says, at its Developer level, and a line every "
				"ten seconds about a game's speed, the pictures, the sound and the free memory; the log grows "
				"quickly, so for finding a problem only. The emulator's log is started or stopped at the next start.",
				[](int i) {
					options::Frontend& f = options::frontend();
					f.logDetail = i;
					f.verboseLog = i == 2;
				}));
		{
			Item item = action(icon::Save, "Save the log now", "Writes the lines kept in memory to "
					"psswanstation-boot.log now: to send a log of something that went wrong without a crash. Only "
					"with the logs kept until something goes wrong.", [] {
						host::addMessage(diag::saveNow("asked for in Settings") ? "The log was written."
								: "The log could not be written.");
					}, diag::currentMode() == 1);
			items.push_back(item);
		}
		items.push_back(header("Recordings of what you press"));
		const double fps = host::coreFps() > 1.0 ? host::coreFps() : 60.0;
		const recorder::Mode mode = recorder::mode();
		const std::string folder = host::running() ? host::recordingsFolder() : std::string();
		const std::string shownFolder = folder.compare(0, rootDir.size(), rootDir) == 0
				? shownRoot() + folder.substr(rootDir.size()) : folder;
		if (!host::running())
		{
			Item item = action(icon::Camera, "Record what I press",
					"A recording keeps what you press in a game, frame by frame, from the moment it starts; played back, "
					"the game runs the same way again. Start a game, then come back here (Menu, Settings, System).", {},
					false);
			item.value = "Start a game first";
			items.push_back(item);
		}
		else if (mode == recorder::Recording)
		{
			Item item = action(icon::Cross, "Stop recording", "Ends the recording. It is kept in " + shownFolder + ".",
					[] { host::recordStop(); });
			item.value = format("%.0f s so far", (double)recorder::frame() / fps);
			items.push_back(item);
		}
		else if (mode == recorder::Playing)
		{
			Item item = action(icon::Cross, "Stop playback", "Ends the playback; the pads are the game's again from here.",
					[] { host::playbackStop(); });
			item.value = format("%.0f of %.0f s", (double)recorder::frame() / fps, (double)recorder::frames() / fps);
			items.push_back(item);
		}
		else
			items.push_back(action(icon::Camera, "Record what I press",
					"Takes a state of the game as it is now and, from there, keeps what each player presses in every "
					"frame, until you stop it here, load a state, reset or close the game. Played back, the game "
					"starts from that state and runs the same frames again: to show a run to someone, or to bring "
					"back the moment something went wrong. Rewind waits meanwhile, and netplay ends it. The game "
					"goes on at once.", [] {
						if (host::recordStart())
							deferred = [] { resume(); };
					}));
		if (host::running())
		{
			const std::vector<std::string> files = recorder::list(folder);
			Item item;
			item.label = "Play back a recording";
			item.icon = icon::Play;
			item.enabled = !files.empty() && mode != recorder::Recording && !host::restricted();
			item.value = host::restricted() ? "Not in hardcore mode" : files.empty() ? "None of this game"
					: format("%d kept", (int)files.size());
			item.info = "Starts the game from where a recording began and gives it the presses that were recorded, "
					"frame by frame, while the pads are left out (OPTIONS still opens the menu). A recording plays "
					"the same only with the same settings and cheats, and on the same build. Recordings of this game "
					"are kept in " + shownFolder + ".";
			item.menu = true;
			for (const std::string& file : files)
			{
				recorder::Info info;
				const bool ok = recorder::read(file, info);
				item.choices.push_back(fileTitle(file) + (ok ? format("  (%.0f s)", (double)info.frames / fps)
						: std::string("  (not readable)")));
			}
			item.choose = [files](int index) {
				if (index >= 0 && index < (int)files.size() && host::playbackStart(files[(size_t)index]))
					deferred = [] { resume(); };
			};
			items.push_back(item);
		}
		break;
	}
	case 3:
	{
		items.push_back(header("Players"));
		// Who is holding a controller.
		std::string who;
		int connected = 0;
		for (int i = 0; i < platform::MaxPads; i++)
			if (platform::pad(i).connected)
			{
				connected++;
				who += (who.empty() ? "" : ", ") + std::to_string(i + 1);
			}
		items.push_back(fact("Controllers", connected == 0 ? std::string("None") : connected == 1 ? std::string("Player 1")
				: "Players " + who,
				"Player 1 is whoever started PSSwanStation. Every other player is another user logged in on the console "
				"with a controller of their own (press the PS button on it and choose a user), in the order they "
				"joined; a controller that joins while PSSwanStation runs is taken up within a few seconds. Any of "
				"them moves through these menus."));
		static const char *const modes[4] = { "Disabled", "Port1Only", "Port2Only", "BothPorts" };
		static const char *const tapKey = "swanstation_ControllerPorts_MultitapMode";
		int mode = 0;
		if (const char *now = options::get(tapKey))
			for (int i = 0; i < 4; i++)
				if (!strcmp(now, modes[i]))
					mode = i;
		items.push_back(choice("Multitap", mode, { "Off", "In port 1", "In port 2", "In both ports" },
				"For games made for three or four players. In port 1: the four players are on the multitap, which "
				"is what most of those games expect. In port 2: player 1 is in port 1 and the others on the multitap. "
				"Leave it off for games for one or two: some do not see a controller behind a multitap.",
				[](int i) { options::set(tapKey, modes[i], false); }));
		for (int player = 0; player < 4; player++)
		{
			Item item = choice(format("Player %d's controller", player + 1), f.controller[player],
					{ "Digital controller", "DualShock", "Analog joystick", "None", "neGcon", "GunCon (light gun)",
						"PlayStation Mouse" },
					"What the game finds plugged in for this player. DualShock suits most games; a few early ones only "
					"know the digital controller. The neGcon is Namco's twisting controller, which racing games of "
					"the time steer finely with: the left stick (or the pad leant, see Tilt steering) is its twist, "
					"R2 and L2 its two analogue buttons. The GunCon is a light gun: the sticks move its aim, as does "
					"turning the pad when its motion sensor answers; R2 or Cross fires, L2 or Circle fires away "
					"from the screen (which reloads), Square and Triangle are its two buttons. The PlayStation Mouse, for "
					"the games made for it: slide a finger on the touch pad to move it, or use the right stick; the "
					"touch pad pressed down, Cross or R1 is its left button, Circle or L1 its right.",
					[player](int i) {
						options::frontend().controller[player] = i;
						host::applyControllers();
					});
			if (player >= 2 && mode == 0)
			{
				item.enabled = false;
				item.value = "Needs the multitap";
			}
			items.push_back(std::move(item));
		}

		items.push_back(header("Sinden Lightgun"));
		{
			Item item = choice("Sinden Lightgun", std::clamp(f.sinden, 0, 2), { "Off", "Player 1's GunCon", "Player 2's GunCon" },
					"An experiment: the Sinden Lightgun aims a player's GunCon (set that player's controller to the "
					"GunCon above). Its camera finds the white border drawn round the game's picture, and the gun's "
					"position follows; PSSwanStation does the gun's tracking itself, without Sinden's software. Not yet "
					"seen to work on a console: Sinden Lightgun status, below, shows what the gun and its camera do. The "
					"console's notices of a keyboard, and of a device disconnected, are the gun (its buttons are sent "
					"as a keyboard's) and are expected. Needs PSSwanStation to leave its sandbox (the ELF loader on "
					"port 9021); "
					"from the next start." + std::string(sinden::state() == sinden::State::Off ? "" :
					"\n\nNow: " + std::string(sinden::stateName(sinden::state())) + (sinden::status().why.empty() ? "" :
					" (" + sinden::status().why + ")")),
					[](int i) { options::frontend().sinden = i; });
			items.push_back(item);
			Item band = choice("Border", std::clamp(f.sindenBorder, 1, 8) - 1, { "1%", "2%", "3%", "4%", "5%", "6%", "7%", "8%" },
					"How thick the white border round the game's picture is, in parts of the screen's height. The "
					"picture is made that much smaller, so none of it is covered. Thicker is easier for the gun's camera "
					"to find from far away.",
					[](int i) { options::frontend().sindenBorder = i + 1; });
			band.enabled = f.sinden != 0;
			items.push_back(band);
			Item status = action(icon::Camera, "Sinden Lightgun status", "What the gun and its camera do: found, "
					"the camera's pictures, the screen found in them, where it aims, the buttons pressed now (to test "
					"them) with what each is to the GunCon, and the calibration.", [] { push(Page::SindenStatus); });
			status.enabled = f.sinden != 0;
			status.value = std::string(sinden::stateName(sinden::state()));
			items.push_back(status);
		}

		items.push_back(header("USB controllers"));
		{
			Item item = choice("USB controllers", f.usbPads, { "Disabled", "Enabled", "Enabled (Thorough Scan)" },
					"An experiment: controllers the console does not take as its own, on a USB cable - a PS3 pad, a "
					"DualShock 3, an Xbox 360 pad, other USB gamepads - read by PSSwanStation itself. It has not yet been seen to work on a console: the boot log's \"usbpad\" lines say what "
					"the console offers and what the controller sends. On: through the kernel's own USB nodes, only a "
					"device that says what it is. Look harder: also through the console's USB library, opening every "
					"device that is not Sony's and not a drive or a hub to ask what it is. Sony's PS4 and PS5 "
					"controllers are always left to the console. Needs PSSwanStation to leave its sandbox (the "
					"ELF loader on port 9021); from the next start.",
					[](int i) { options::frontend().usbPads = i; });
			std::string name;
			Pad usb;
			if (f.usbPads != 0 && platform::usbPad(usb, &name))
				item.info += "\n\nConnected now: " + name + ".";
			items.push_back(item);
			Item as = choice("A USB controller is", f.usbPadsAs, { "The next player", "Player 1, with the DualSense" },
					"The next player: the first player without a controller. Player 1: it and player 1's DualSense play "
					"together, either one's buttons. Its Select and Start are the touch pad's halves (the PlayStation's "
					"Select and Start), its PS or Guide button opens PSSwanStation's menu.",
					[](int i) { options::frontend().usbPadsAs = i; });
			as.enabled = f.usbPads != 0;
			items.push_back(as);
		}

		items.push_back(header("The pad"));
		items.push_back(action(icon::Gamepad, "Buttons", "Which button of the pad presses which of the PlayStation's "
				"(the touch pad's halves are Select and Start, OPTIONS can be one too), which opens the menu, and which "
				"fire again and again while held (turbo).",
				[] { push(Page::Buttons); }));
		items.push_back(choice("Stick dead zone", (int)std::lround(f.deadZone * 20.f),
				{ "0%", "5%", "10%", "15%", "20%", "25%", "30%", "35%", "40%" },
				"How far a stick must move from its middle, in any direction, before the game sees it; the rest of "
				"its travel is spread over the full reach.",
				[](int i) { options::frontend().deadZone = (float)i * 0.05f; }));
		items.push_back(toggle("Vibration", &f.rumble, "Passes the game's vibration to the DualSense."));
		if (f.rumble)
			items.push_back(choice("Vibration strength", std::clamp(f.rumbleStrength / 10 - 1, 0, 9),
					{ "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%" },
					"How strongly the DualSense vibrates when the game asks: 100% is the game's own.",
					[](int i) { options::frontend().rumbleStrength = (i + 1) * 10; }));
		items.push_back(toggle("Player lights", &f.playerLights, "Each pad's light bar in its player's colour: blue, "
				"red, green and pink for players 1 to 4."));
		{
			Item item = choice("Tilt steering", f.motion, { "Disabled", "Enabled" },
					"Player 1's pad, leant to the left or right like a steering wheel, moves the left stick that way: "
					"with a DualShock, an analog joystick or a neGcon chosen above, that steers. An experiment: the "
					"pad's motion sensor has not been read on a console by this title yet.",
					[](int i) { options::frontend().motion = i; });
			items.push_back(item);
			Item range = choice("Tilt for the whole way", f.motionRange, { "20 degrees", "30 degrees", "40 degrees",
					"55 degrees", "70 degrees" },
					"How far the pad is leant for the stick to be all the way over.",
					[](int i) { options::frontend().motionRange = i; });
			range.enabled = f.motion != 0;
			items.push_back(range);
			Item invert = toggle("Tilt the other way round", &f.motionInvert, "Should leaning to the right steer left.");
			invert.enabled = f.motion != 0;
			items.push_back(invert);
		}
		break;
	}
	case 4:
	{
		items.push_back(header("Where the games are"));
		{
			std::string folders;
			for (const std::string& folder : smb::gameFolders())
				folders += (folders.empty() ? "" : ", ") + folder;
			// Opens the same browser as Data Location's "A folder of my choice".
			Item where = action(icon::Folder, "Folders",
					"Games go in " + shownRoot() + "games, BIOS files in bios, covers in covers, your own cheat "
					"files in cheats, replacement pictures (texture packs) in textures/<serial>/. Memory cards, states "
					"and settings are kept in data. Choose another folder here for all of them, on the console's storage, "
					"a USB drive, /mnt/ext0 or the M.2 storage. The other places (" + std::string(storage::OutsideDir)
					+ ", a network share) are in Settings, Saving, Storage, Data Location.", chooseFilesFolder);
			// The folder chosen, which may be used only from the next start.
			const std::string chosen = f.filesAt == 4 ? storage::chosenFolder(appDir) : "";
			where.value = chosen.empty() ? shownRoot() : chosen;
			items.push_back(std::move(where));
			items.push_back(toggle("USB drives", &f.usb,
					"Lets PSSwanStation read games from USB drives (a folder named psx, ps1 or playstation at the top "
					"of the drive). For that PSSwanStation has to leave its sandbox when it starts, which needs the "
					"ELF loader listening on port 9021; it takes effect the next time PSSwanStation "
					"starts.", [] { library::scan(library::Optical, true); }));
			items.push_back(toggle("USB disc drive", &f.discDrive,
					"Plays PlayStation discs from a USB CD or DVD drive plugged into the console (the console's "
					"own drive cannot read CDs). A disc in the drive is under the library's Disc Drive tab, which also says "
					"why when no drive is found; before a disc starts PSSwanStation asks whether to copy it to a folder, "
					"copy it into memory, or play it from the drive. Like USB drives, this makes PSSwanStation leave its "
					"sandbox when it starts, and takes effect the next time it starts.",
					[] { library::scan(library::Optical, true); }));
			if (f.discDrive)
				items.push_back(choice("Drive speed", std::clamp(f.discSpeed, 0, 2), { "Quiet", "Normal", "Max" },
						"How fast the USB disc drive spins. Max (the usual): as fast as the drive goes, for the quickest "
						"copies and the least waiting while a game plays from the drive. Normal: 24 times a CD's speed, "
						"quieter, still far more than a game needs. Quiet: 8 times, the quietest; a copy takes longest. A "
						"drive that fails a read twice is slowed a step for the rest of the session; changing this starts "
						"it again from the speed chosen. Takes effect at the drive's next read.",
						[](int i) {
							options::frontend().discSpeed = i;
							options::saveFrontend();
							discdrive::speedChanged();
						}));
			items.push_back(fact("Mods", cheats::modsSummary(),
					"Mods are text files that change a game, a feature at a time, without changing its disc image: "
					"patches written only where the bytes the mod expects are found (so a later part of the game is "
					"patched when it is loaded, and another version of the game is left alone), GameShark codes, and "
					"emulator options a feature needs. Put a mod's folder (with its mod.txt) or a .mod file in "
					+ shownRoot() + "mods, or in PSSwanStation/mods on a USB drive. A game's mods are under Cheats in "
					"its details, each feature switched on and off by itself. MANUAL.md describes the format."));
			{
				const size_t count = smb::gameFolders().size();
				Item item = action(icon::Network, "Network shares", (folders.empty() ? std::string("No share is named "
						"yet. ") : folders + ". ") + "Folders on an SMB or NFS share or an FTP server, the account, and the "
						"folder for your files; the servers on the network are found for you. Kept in " + shownRoot()
						+ "network.cfg.", [] { push(Page::Shares); });
				item.value = count == 0 ? "Not set" : count == 1 ? "1 folder" : format("%d folders", (int)count);
				items.push_back(item);
			}
		}
		items.push_back(toggle("Load network games into memory", &f.ramCache,
				"Reads a game from the network share completely before it starts, so the game never waits for the "
				"network while it runs. Off starts sooner and reads as the game asks."));
		{
			const std::string address = smb::wakeAddress();
			Item item = action(icon::Bolt, "Wake the server", address.empty()
					? "A server that sleeps can be woken before it is asked for games (Wake-on-LAN): name its network "
					"card's hardware address in " + shownRoot() + "network.cfg, as  wake = 00:11:32:AA:BB:CC  . It is then "
					"woken when PSSwanStation starts and whenever the share is scanned."
					: "Sends the wake-up packet to " + address + " now. That also happens when PSSwanStation starts and "
					"whenever the share is scanned.",
					[] { host::addMessage(smb::wake() ? "The wake-up packet was sent." : "The wake-up packet could not be sent."); },
					!address.empty());
			item.value = address.empty() ? "Not set" : address;
			items.push_back(item);
		}

		items.push_back(header("Saving"));
		items.push_back(toggle("Save when a game is closed", &f.autoSaveOnExit,
				"Keeps a state of the game as it is when you close it, apart from the ten state slots."));
		items.push_back(toggle("Continue where I left off", &f.autoLoadOnStart,
				"Starts a game from the state kept when it was last closed, when there is one. The game's details "
				"page (Triangle) can still start it from the beginning."));
		{
			const std::string usb = platform::usbDataDir();
			Item item = toggle("Save states on a USB drive", &f.statesOnUsb,
					"Writes the save states and the resume state to a USB drive (PSSwanStation/data/states on it) "
					"instead of the console's storage, which then is not worn by them. States saved before stay "
					"where they are and are still found: of two copies of a slot, the newer one is used. Without a "
					"drive that can be written to, states are written to the console as before. Memory cards stay "
					"with your files. Needs \"USB drives\" on.");
			if (f.statesOnUsb && usb.empty())
				item.value = "On, no drive";
			items.push_back(std::move(item));
		}
		items.push_back(toggle("Sleep-safe saving", &f.sleepSafe,
				"Saves the game's resume state whenever the console's own menu (the PS button) opens over it, quietly "
				"and without a pause (not on a timer: that only wrote to the storage). When the console closes PSSwanStation (rest "
				"mode, or closing it from the console's menu) the next start offers to continue from there. It uses "
				"the same state as \"Save State On Exit\". Not yet tried on a console: if PSSwanStation "
				"stops when a game starts with this on, switch it off."));
		{
			static const int counts[4] = { 0, 5, 10, 20 };
			int now_ = 2;
			for (int i = 0; i < 4; i++)
				if (counts[i] == f.cardBackups)
					now_ = i;
			items.push_back(choice("Card backups", now_, { "None", "The last 5", "The last 10", "The last 20" },
					"When a game closes and its memory card is not what it was, a copy of the card is kept (in "
					+ shownRoot() + "data/saves/backups), and of each card the newest few. The memory card manager "
					"(Menu, Memory cards) goes back to one.",
					[](int i) { options::frontend().cardBackups = counts[i]; }));
		}

		items.push_back(header("My files"));
		{
			const std::string share = smb::filesFolder();
			const std::string shareName = share.empty() ? std::string("(none named)") : share;
			Item item = choice("Where my files are kept", f.filesAt,
					{ "The title's folder", "On the console, outside it", "A USB drive", "The network share",
							"A folder of my choice" },
					std::string("Where BIOS files, covers, cheats, memory cards, states, texture packs and settings live.\n\n"
					"The title's folder: ") + shownApp() + ", which an update leaves alone but deleting the title "
					"takes with it.\n\nOn the console, outside it: " + storage::OutsideDir + ", which deleting or replacing "
					"the title cannot touch.\n\nA USB drive: a folder " + storage::UsbFolder + " at the top of the first USB "
					"drive that has one, else of the first that can be written to; the drive goes from console to "
					"console with your saves on it, and the console never slows its writes (it slows a title's writes "
					"to its own storage to about 2 MB a second after the first GB or so).\n\nThe network share: network.cfg's \"files\" folder (" + shareName
					+ "), shared by every console at home. The console keeps a working copy, so that it starts and saves "
					"when the share is off; the copy is brought up to date when PSSwanStation starts and sent to the share "
					"when a game closes.\n\nA folder of my choice: any folder on the console's storage, a USB drive, "
					"/mnt/ext0 or the M.2 storage (/mnt/ext1), chosen in a folder browser, which can also make a folder "
					"named " + storage::UsbFolder + " for it. Only that folder: when its drive is not plugged in, the "
					"files in the title's folder are used and that is said.\n\nFrom the next start. What was kept "
					"before is copied to the new place once (and left where it was). All but the title's folder need "
					"PSSwanStation to leave its sandbox, which needs the ELF loader on port 9021.",
					[](int i) {
						if (i != 4)
						{
							options::frontend().filesAt = i;
							return;
						}
						chooseFilesFolder();
					});
			if (f.filesAt == 4)
			{
				const std::string chosen = storage::chosenFolder(appDir);
				item.value = chosen.empty() ? std::string("No folder chosen") : chosen;
				item.info += "\n\nThe folder: " + (chosen.empty() ? std::string("none chosen yet") : chosen) + ".";
			}
			if (f.filesAt != 0)
				item.info += outsideAvailable() ? "\n\nIn use now." : "\n\nSet, and not in use now: "
						+ (outsideProblem().empty() ? std::string("it takes effect from the next start") : outsideProblem()) + ".";
			items.push_back(item);
		}
		{
			const std::string share = smb::filesFolder();
			const bool noShare = share.empty();
			const std::string none = "network.cfg names no \"files\" folder on an SMB or NFS share yet (\"files = "
					"server/share/folder\" or \"files = nfs://server/path\"; an FTP server is only read).";
			{
				Item item = toggle("Memory cards on the network share", &f.cardsOnShare,
						"Keeps a copy of every memory card in the share's \"files\" folder, in \"memory cards\": a game "
						"played on another console brings its card here before it starts, and one played here sends its "
						"card there when it closes, so every console at home has the same saves. Should two consoles have "
						"played the same game on their own copies, the one played last is used and the other is kept beside "
						"it (.conflict-<date>). The copies kept of each card (Card backups) are sent there too, into \"card "
						"backups\", in a folder of this console's own (its name is in data/console-name.txt): a copy off the "
						"console, should it ever be lost.",
						[] { netfiles::now(); });
				if (noShare)
				{
					item.enabled = false;
					item.value = "No files folder";
					item.info += "\n\n" + none;
				}
				else if (f.filesAt == 3)
				{
					item.enabled = false;
					item.value = "With all the files";
				}
				items.push_back(item);
			}
			{
				Item item = toggle("Covers on the network share", &f.coversFromShare,
						"Keeps the covers in the share's \"files\" folder too (its \"covers\" folder, named as the games' "
						"files are), both ways: a cover put there from a PC, or downloaded or chosen on any console, is on "
						"every console. A cover removed on one is removed on the others (this console keeps it in "
						"data/sync/removed).",
						[] { netfiles::now(); });
				if (noShare)
				{
					item.enabled = false;
					item.value = "No files folder";
					item.info += "\n\n" + none;
				}
				else if (f.filesAt == 3)
				{
					item.enabled = false;
					item.value = "With all the files";
				}
				items.push_back(item);
			}
			{
				Item item = action(icon::Sync, "Bring my files up to date now", "Sends what changed here to the network "
						"share and brings what changed there, now, instead of when PSSwanStation starts or a game closes.\n\n"
						+ (netfiles::status().empty() ? std::string("Nothing done yet this run.") : netfiles::status()),
						[] { netfiles::now(); }, netfiles::wanted() && !netfiles::working());
				item.value = netfiles::working() ? "Working\xe2\x80\xa6"
						: noShare && cloud::service() == cloud::None ? "No files folder" : "";
				items.push_back(item);
			}
		}

		items.push_back(header("Cloud"));
		{
			Item item = action(icon::Upload, "Cloud saves", "The memory cards (and the save states, if you want) kept in "
					"your Google Drive or Dropbox too, so another console, or this one after a reinstall, has them. Signing "
					"in takes a phone: no password is typed here.", [] { push(Page::Cloud); });
			const cloud::Service service = cloud::service();
			item.value = service == cloud::None ? "Off" : cloud::serviceName(service);
			items.push_back(item);
		}

		items.push_back(header("More"));
		{
			Item item = action(icon::Network, "Phone and web control", "Control PSSwanStation from a phone or a computer "
					"on the same network, in its browser: scan the code this opens.", [] { push(Page::Web); });
			item.value = web::listening() ? "On" : "Off";
			items.push_back(item);
		}
		{
			Item item = action(icon::Download, "Fetch the newest cheat database", "The cheats and patches come from the "
					"chtdb project's cheat collection, which grows. A release of PSSwanStation does not carry it (its entries "
					"belong to their authors): this fetches the project's newest release from its own page and uses it "
					"from then on (it is kept in " + shownRoot() + "data). Now: " + cheats::summary() + ".\n\n"
					+ cheats::refreshStatus(),
					[] { cheats::refresh(); }, !cheats::refreshing() && httpAvailable());
			item.value = cheats::refreshing() ? "Fetching\xe2\x80\xa6" : !httpAvailable() ? "No network" : "";
			items.push_back(item);
		}
		{
			// The games whose cheats were downloaded from GameHacking.org, asked
			// again one after another (gamehacking.cpp): only those, never the site's whole list.
			const std::vector<std::string> downloaded = cheats::gameHackingDownloaded();
			const bool busy = cheats::gameHackingBusy();
			Item item = action(icon::Download, "Bring GameHacking.org's cheats up to date", "Asks GameHacking.org again for "
					"the codes of every game whose cheats were downloaded from it (" + std::to_string(downloaded.size())
					+ " now, in " + shownRoot() + "cheats), one after another with a pause between requests, and replaces "
					"each game's file only when its new download is whole. What you switched on stays on. A file you "
					"changed by hand is kept beside the new one (.edited)."
					+ (cheats::gameHackingStatus().empty() ? std::string() : "\n\nLast: " + cheats::gameHackingStatus()),
					[downloaded] {
						std::vector<cheats::GameHackingGame> games;
						for (const std::string& serial : downloaded)
						{
							cheats::GameHackingGame g;
							g.serial = serial;
							g.discName = gamedb::redumpName(serial);
							gamedb::Info info;
							if (gamedb::find(serial, info) && !info.name.empty())
								g.titles.push_back(info.name);
							if (!g.discName.empty())
								g.titles.push_back(g.discName);
							games.push_back(std::move(g));
						}
						cheats::updateAllGameHacking(games);
					},
					!busy && !downloaded.empty() && httpAvailable());
			item.value = busy ? "Asking\xe2\x80\xa6" : !httpAvailable() ? "No network" : downloaded.empty() ? "None yet"
					: std::to_string(downloaded.size()) + (downloaded.size() == 1 ? " game" : " games");
			items.push_back(item);
		}
		break;
	}
	case 5:
		items.push_back(header("Shortcuts"));
		items.push_back(toggle("Shortcuts", &f.hotkeys,
				"While a game runs, OPTIONS held with another button does something at once: R2 fast forward, L2 "
				"rewind, R1 and L1 save and load a state. With this on, the menu opens when "
				"OPTIONS is let go; with it off, the moment it is pressed."));
		items.push_back(action(icon::List, "What the shortcuts are", "", [] { push(Page::Shortcuts); }));
		items.push_back(choice("Fast forward speed", f.fastForward, { "2x", "3x", "4x", "8x", "As fast as it goes" },
				"How fast the game runs while OPTIONS and R2 are held. The console may not manage the highest.",
				[](int i) { options::frontend().fastForward = i; }));
		items.push_back(header("Rewind"));
		items.push_back(toggle("Rewind", &f.rewind,
				"Keeps the last while of play so that OPTIONS and L2 can go back through it. The states are kept in "
				"memory only, never written to the console's storage, and are gone when the game closes. Taking them "
				"costs a little speed while it is on. Off in netplay and in RetroAchievements' hardcore mode."));
		{
			Item detail = choice("Rewind steps", f.rewindDetail, { "Fine (20 a second)", "Normal (10 a second)",
					"Coarse (5 a second)" },
					"How often a state is kept. Finer steps rewind more smoothly, cost more speed and fill the memory sooner.",
					[](int i) { options::frontend().rewindDetail = i; });
			detail.enabled = f.rewind;
			items.push_back(detail);
			Item memory = choice("Rewind memory", f.rewindMemory, { "128 MB", "256 MB", "512 MB", "1 GB" },
					"How much memory the kept states may take. How long that is depends on the game: a quiet scene "
					"changes little from state to state, a busy one much." + (host::running() && f.rewind
					? format("\n\nKept now: %.0f seconds of play.", host::rewindSeconds()) : std::string()),
					[](int i) { options::frontend().rewindMemory = i; });
			memory.enabled = f.rewind;
			items.push_back(memory);
		}
		break;
	case 6:
	{
		const achievements::Summary summary = achievements::summary();
		items.push_back(toggle("RetroAchievements", &f.achievements,
				"Achievements for PlayStation games from retroachievements.org: goals made by its community, earned "
				"while you play and kept on your account there. Needs an account (free) and the console on the "
				"internet. A game's achievements are in its menu while it runs.",
				[] { host::achievementsApply(); }));
		{
			Item item = action(icon::User, "Account", "Sign in or out.", [] { push(Page::Account); }, f.achievements);
			item.value = summary.loggedIn ? summary.user : summary.loggingIn ? "Signing in\xe2\x80\xa6"
					: host::achievementsUser().empty() ? "Not signed in" : host::achievementsUser() + " (not signed in)";
			if (!summary.lastError.empty() && !summary.loggedIn)
				item.info += "\n\n" + summary.lastError;
			items.push_back(item);
		}
		{
			Item item = toggle("Hardcore mode", &f.hardcore,
					"RetroAchievements' stricter way to play, which earns more: no save states are loaded, no cheats, no "
					"rewind. Switching it on while a game runs resets the game.",
					[] { host::achievementsApply(); });
			item.enabled = f.achievements;
			items.push_back(item);
			Item unofficial = toggle("Unofficial achievements", &f.unofficial,
					"Also shows achievements that are still being made and tested. They earn nothing. From the next game "
					"that starts.", [] { host::achievementsApply(); });
			unofficial.enabled = f.achievements;
			items.push_back(unofficial);
			Item trophies = toggle("As the console's trophy notifications", &f.trophyNotices,
					"An achievement earned is announced by the PlayStation 5 itself, as a trophy is: its notification "
					"with the badge and the trophy sound, and the platinum trophy's when every achievement of the game "
					"is earned. It follows the console's own settings for trophy notifications. Off, or when the console "
					"does not let the title post one: PSSwanStation's notice over the game.", {});
			trophies.enabled = f.achievements;
			items.push_back(trophies);
		}
		break;
	}
	}
}

void detailsMoreItems(std::vector<Item>& items)
{
	const library::Game game = detailsGame();
	{
		Item item;
		item.icon = icon::Heart;
		item.label = "Favourite";
		item.choices = { "No", "Yes" };
		item.current = library::favourite(game.path) ? 1 : 0;
		item.value = item.choices[(size_t)item.current];
		item.info = "Favourites have a heart on their cover, and the library can show them alone (Square, in the library).";
		item.choose = [path = game.path](int i) {
			library::setFavourite(path, i != 0);
			cue(i != 0 ? sound::FavouriteOn : sound::FavouriteOff);
			if (i != 0)
				swanCue(SwanCue::Love);
		};
		items.push_back(item);
	}
	{
		Item item;
		item.icon = icon::EyeOff;
		item.label = "Hidden";
		item.choices = { "No", "Yes" };
		item.current = library::hidden(game.path) ? 1 : 0;
		item.value = item.choices[(size_t)item.current];
		item.info = "A hidden game is out of the library and the search. It comes back from \"Hidden games\" (Square, in the library).";
		item.choose = [path = game.path](int i) { library::setHidden(path, i != 0); };
		items.push_back(item);
	}
	items.push_back(action(icon::Picture, "Cover", "Another picture as this game's cover: its box, its title screen or a "
			"moment of the game.", [] { push(Page::Cover); }));
	{
		const std::string serial = detailsSerial_();
		std::string where;
		const int files = host::texturePackFiles(serial, &where);
		items.push_back(fact("Texture pack", serial.empty() ? std::string("Needs the serial") : files > 0
				? format("%d files", files) : std::string("None"),
				serial.empty() ? std::string("The pack's folder is named by the disc's serial number, which is read when "
				"Options or Cheats is opened, or when the game starts.")
				: files > 0 ? "In " + where + ". HD packs of texture blocks (block-....png) are used with the "
				"Vulkan renderer while \"HD Texture Packs\" is on; packs of whole uploads (vram-write-....png) when "
				"\"Enable VRAM Write Texture Replacement\" is on (Options)."
				: "Replacement pictures for this game go in " + shownRoot() + "textures/" + serial + "/ or, on a USB "
				"drive, in " + std::string(storage::UsbFolder) + "/textures/" + serial + "/. \"Write Out Texture "
				"Blocks\" (Options) puts the pictures a pack replaces in its dump folder."));
	}
}

// ------------------------------------------------- what is not the original

void originalPage(Frame& f)
{
	std::vector<Item> items;
	const std::vector<Difference> list = differences();
	const bool game = !options::gameSerial().empty();
	if (list.empty())
		items.push_back(fact("Nothing", "", "Every setting that shapes the picture, its timing and its speed is as the "
				"PlayStation had it."));
	else
	{
		items.push_back(action(icon::Undo, "Put it all back", "Every setting below as the PlayStation had it (the "
				"Original preset)" + std::string(game ? ", for every game; this game's own values too." : "."), [game] {
			applyPreset(1, false);
			if (game)
				applyPreset(1, true);
		}));
		items.push_back(header(format("NOT AS THE PLAYSTATION HAD IT  \xc2\xb7  %zu", list.size())));
	}
	for (const Difference& d : list)
	{
		Item item = action(icon::Sliders, d.label, "Now: " + d.now + ".  The PlayStation: " + d.original + ".\n\nCross "
				"puts it back" + std::string(game ? " (for this game where it has its own value, else for every game)." : "."),
				d.reset);
		item.value = d.now;
		items.push_back(item);
	}
	standardHints(menuPage(f, "Differences From Original", game ? host::game().title : std::string(), items, 1100));
}

size_t originalDifferences()
{
	return differences().size();
}

void pauseMoreItems(std::vector<Item>& items)
{
	if (options::frontend().achievements)
	{
		const achievements::Summary summary = achievements::summary();
		Item item = action(icon::Trophy, "Achievements", "This game's achievements at RetroAchievements, and what is "
				"earned of them.", [] { push(Page::Achievements); });
		item.value = summary.gameLoaded ? format("%d of %d", summary.unlocked, summary.total)
				: summary.gameLoading ? "Asking\xe2\x80\xa6" : !summary.loggedIn ? "Not signed in" : "None";
		items.push_back(item);
	}
	{
		Item item = action(icon::Users, "Netplay", "Play this game with someone on another console, over the network: "
				"one console hosts, the other joins it.", [] { push(Page::Netplay, netplay::active() ? 1 : 0); });
		if (netplay::active())
			item.value = netplay::state() == netplay::State::Playing ? "Playing" : "Starting";
		items.push_back(item);
	}
	items.push_back(action(icon::Clock, "Speedrun Timer", "A timer with splits over the game, started and split by hand "
			"or by the game's memory, with your personal best.", [] { push(Page::Speedrun); }));
	{
		Item item = action(icon::Search, "Memory Search", "Looks for a number in the game's memory (the lives, the "
				"money) step by step, as cheats are found; what is found can be watched over the game, held at a value, "
				"or made a cheat.", [] { push(Page::Memory); }, !host::restricted());
		if (!memsearch::watches().empty())
			item.value = format("%d watched", (int)memsearch::watches().size());
		items.push_back(item);
	}
	if (options::frontend().hotkeys)
		items.push_back(action(icon::Forward, "Hotkey List", "Fast forward, rewind and states without the "
				"menu: what to hold.", [] { push(Page::Shortcuts); }));
}

// ------------------------------------------------- a disc in a USB drive

// How the disc in `chosen` is to be played: copied to a folder and played
// from there, copied into memory, or played from the drive.
void discDrivePage(Frame& f)
{
	discdrive::Disc disc;
	if (!discdrive::discOf(chosen.path, disc))
	{
		deferred = [] {
			pop();
			message("The disc is not there", "The disc came out of the drive, or the drive was unplugged.");
		};
		return;
	}
	const std::string device = disc.device;
	auto ejectRow = [device] {
		return action(icon::Upload, "Eject the disc", "Opens the drive's tray. Turn the console on with the drive "
				"empty: started with a disc in it, the console locks the tray (PSSwanStation lets it go when it first sees "
				"the drive) and then cannot turn itself off, only by holding its power button.", [device] {
					std::string why;
					if (discdrive::eject(device, why))
					{
						pop();
						host::addMessage("The tray is open.");
					}
					else
						message("The tray did not open", why);
				});
	};
	if (disc.device == discdrive::NoDrive)
	{
		// No USB drive found: why, and a way to look again at once.
		std::vector<Item> items;
		items.push_back(action(icon::Disc, "Look again", "Looks for drives now; PSSwanStation also looks every two "
				"seconds by itself.", [] {
					pop();
					library::scan(library::Optical, true);
				}));
		const Item *focused = panelList(f, "No USB disc drive found", items, 860, 60 + 10, disc.problem);
		standardHints(focused);
		return;
	}
	if (!disc.playable)
	{
		std::vector<Item> items;
		items.push_back(ejectRow());
		const Item *focused = panelList(f, "Nothing to play in the drive", items, 860, 60 + 10, disc.problem);
		standardHints(focused);
		return;
	}
	const int slot = f.a;
	const unsigned mb = (unsigned)(disc.bytes >> 20);
	std::vector<Item> items;
	{
		Item item = action(icon::Download, "Copy it, then play the copy",
				format("Reads the whole disc (%u MB) and writes it as a .bin and .cue, with an .sbi for a LibCrypt-protected "
				"disc, to the place you choose; the copy is then in the library and plays without the disc. Reading it "
				"takes a few minutes, as fast as the drive goes. A USB drive is the better place for more than a disc "
				"or two: the console slows a title's writes to its own storage to about 2 MB a second after the "
				"first GB or so.", mb), {});
		item.menu = true;
		for (int d = 0; d < discdrive::DestinationCount; d++)
		{
			std::string why;
			const bool can = !discdrive::destinationFolder(d, &why).empty();
			std::string name = discdrive::destinationName(d);
			name[0] = (char)std::toupper((unsigned char)name[0]);
			item.choices.push_back(can ? name : name + "  (cannot be written)");
		}
		item.confirmHint = "Choose where";
		item.choose = [disc, slot](int destination) {
			std::string why;
			if (discdrive::destinationFolder(destination, &why).empty())
			{
				message("The copy cannot go there", why);
				return;
			}
			discdrive::startCopy(disc, destination);
			pop();
			loadingBegin();
			push(Page::Loading, slot, 0, "disc:copy", chosen.name);
		};
		items.push_back(item);
	}
	{
		const uint64_t memory = freeMemory();
		std::string info = format("Reads the whole disc (%u MB) into memory first, which takes a minute or two; the game then "
				"never waits for the drive, and the drive can rest. The memory is given back when the game closes.", mb);
		if (memory != 0)
			info += format(" %u MB are free now.", (unsigned)(memory >> 20));
		items.push_back(action(icon::Memory, "Copy it into memory and play it", info, [disc, slot] {
			discdrive::startRam(disc);
			chosen.path = discdrive::ramPath(disc);
			pop();
			loadingBegin();
			push(Page::Loading, slot, 0, "disc:ram", chosen.name);
		}, memory == 0 || memory > disc.bytes + (64ull << 20)));
	}
	items.push_back(action(icon::Disc, "Play it from the drive", "Starts at once. The drive spins while you play, reading a "
			"little ahead of the game; loading waits for the drive, as on a PlayStation.", [slot] {
		const library::Game game = chosen;
		pop();
		begin(game, slot, 0);
	}));
	items.push_back(ejectRow());
	std::string note = disc.serial.empty() ? disc.name : disc.name + "   " + disc.serial;
	if (!disc.reading.empty())
		note += "\nThe drive gives " + disc.reading + ".";
	if (!disc.fullSectors)
		note += " Copies made from this drive lose the same.";
	const Item *focused = panelList(f, "Play the disc", items, 860, 4 * 60 + 10, note);
	standardHints(focused);
}

// ------------------------------------------------------ Adjust HDR brightness

// OGBox's test screen: the highlights' step (an X in a square at the
// brightest, which can no longer be seen where its level reaches the TV's
// peak), then the white level's (grey steps and white). hdr.frag draws the
// pattern in the middle over this page; the values are the settings'
// choices, saved at the end.
void hdrTestPage(Frame& f)
{
	static int peak, white;
	options::Frontend& o = options::frontend();
	// A PC has no HDR output: SWANSTATION_HDR_PAGE opens the page there anyway,
	// for its test (ps5/docs/dev/testing.md).
	const bool pcTest = getenv("SWANSTATION_HDR_PAGE") != nullptr;
	if (!display::hdrOn() && !pcTest)
	{
		pop();
		return;
	}
	if (f.fresh)
	{
		peak = o.hdrHighlights > 0 ? o.hdrHighlights : 1000;
		white = o.hdrWhite;
		diag::mark("hdr test: opened (highlights %d, white %d nits)", peak, white);
		// Taken: the values are this page's from now on. (Only a list clears
		// fresh by itself, and this page has none: left set, it read the
		// settings again every frame and undid every step.)
		f.fresh = false;
	}
	static const std::vector<int> peaks = { 400, 500, 600, 700, 800, 900, 1000, 1250, 1500, 1750, 2000, 2500, 3000, 4000 };
	static const std::vector<int> whites = [] {
		std::vector<int> v;
		for (int n = 80; n <= 400; n += 10)
		{
			v.push_back(n);
			if (n == 200)
				v.push_back(203);
		}
		return v;
	}();
	const bool peakStep = f.a == 0;
	int& value = peakStep ? peak : white;
	const std::vector<int>& list = peakStep ? peaks : whites;
	if (nav(Left) || nav(Right))
	{
		int at = 0;
		for (int i = 0; i < (int)list.size(); i++)
			if (std::abs(list[(size_t)i] - value) < std::abs(list[(size_t)at] - value))
				at = i;
		at = std::clamp(at + (nav(Right) ? 1 : -1), 0, (int)list.size() - 1);
		if (list[(size_t)at] != value)
		{
			value = list[(size_t)at];
			cue(sound::Move);
		}
	}
	if (hit(Triangle))
		value = peakStep ? 1000 : 203;
	if (hit(confirmButton))
	{
		if (peakStep)
			f.a = 1;
		else
		{
			o.hdrHighlights = peak;
			o.hdrWhite = white;
			options::saveFrontend();
			diag::mark("hdr test: saved: highlights %d nits, white %d nits", peak, white);
			pop();
			inform("HDR", "Highlights " + std::to_string(peak) + " nits, white " + std::to_string(white) + " nits.");
			return;
		}
	}
	else if (hit(cancelButton))
	{
		if (peakStep)
		{
			diag::mark("hdr test: left without a change");
			pop();
			return;
		}
		f.a = 0;
	}
	display::hdrTest(f.a == 0 ? 1 : 2, f.a == 0 ? peak : white);

	const float w = (float)display::width(), h = (float)display::height();
	draw()->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), IM_COL32(0, 0, 0, 255));
	const ImU32 bright = IM_COL32(235, 235, 235, 255), dim = IM_COL32(170, 170, 170, 255);
	const float x = px(96), wrap = w - 2 * x;
	text(ImVec2(x, px(64)), bright, peakStep ? "Adjust HDR: highlights (1 of 2)" : "Adjust HDR: white level (2 of 2)",
			Title, 40);
	textWrapped(ImVec2(x, px(128)), wrap, dim, peakStep
			? "Press Left or Right until the X in the square can only just no longer be seen: that is your TV's peak, "
			"and the game's brightest parts will go up to it."
			: "Choose what looks bright but comfortable; 203 nits is HDR's reference. The grey steps should all look "
			"different.", Body, 22);
	const std::string shown = std::to_string(value) + " nits";
	const ImVec2 size = measure(shown, Huge, 46);
	text(ImVec2((w - size.x) * 0.5f, h * 0.72f + px(18)), bright, shown, Huge, 46);
	hintBar({ { Left | Right, "Adjust" }, { confirmButton, peakStep ? "Next" : "Save" },
		{ cancelButton, peakStep ? "Cancel" : "Back" }, { Triangle, "Default" } });
}

// ------------------------------------------------------ the Sinden Lightgun

namespace
{
// What the gun's buttons held now are, and what each is to the GunCon.
std::string sindenPressed(const sinden::Buttons& b)
{
	std::vector<std::string> said;
	const uint32_t pressed = b.mouse | b.joystick;
	if ((pressed & 1u) != 0)
		said.push_back("trigger (fire)");
	if ((pressed & 2u) != 0)
		said.push_back("pump (a shot off the screen: reload)");
	if ((pressed & 4u) != 0)
		said.push_back("third button (B)");
	for (uint32_t bit = 3; bit < 32; bit++)
		if ((pressed & (1u << bit)) != 0)
			said.push_back(format("button %u (nothing)", bit + 1));
	for (const uint8_t key : b.keys)
	{
		if (key >= 0x04 && key <= 0x07)
			said.push_back(format("key %c (%s)", 'a' + (key - 0x04), key == 0x04 || key == 0x06 ? "A" : "B"));
		else if (key != 0)
			said.push_back(format("key %02X (nothing)", key));
	}
	if (said.empty())
		return "Nothing";
	std::string out;
	for (size_t i = 0; i < said.size(); i++)
		out += (i == 0 ? "" : ", ") + said[i];
	out[0] = (char)std::toupper((unsigned char)out[0]);
	return out;
}

std::string sindenPercent(float v)
{
	// -1 to 1 across the picture: per cent of the way from its middle to its edge.
	return format("%+.1f%%", v * 100.f);
}

// The camera's view, small, in the box a0-a1 (pixels): its cells of
// brightness, where the screen was found in it, and the middle (where the gun
// points).
void sindenPreview(ImVec2 a0, ImVec2 a1)
{
	const Theme& t = theme();
	const sinden::AimView& v = sinden::aimView();
	ImDrawList *list = draw();
	list->AddRectFilled(a0, a1, IM_COL32(0, 0, 0, 255));
	if (v.thumbW <= 0 || v.thumbH <= 0 || v.cameraWidth <= 0 || v.cameraHeight <= 0)
	{
		const std::string none = "No picture from the camera";
		const ImVec2 size = measure(none, Body, 24);
		text(ImVec2((a0.x + a1.x - size.x) * 0.5f, (a0.y + a1.y - size.y) * 0.5f), t.dim, none, Body, 24);
		return;
	}
	// The camera's shape, as large as fits.
	const float boxW = a1.x - a0.x, boxH = a1.y - a0.y;
	const float camAspect = (float)v.cameraWidth / (float)v.cameraHeight;
	float w = boxW, h = boxW / camAspect;
	if (h > boxH)
	{
		h = boxH;
		w = boxH * camAspect;
	}
	const ImVec2 o(a0.x + (boxW - w) * 0.5f, a0.y + (boxH - h) * 0.5f);
	const float cw = w / (float)v.thumbW, ch = h / (float)v.thumbH;
	for (int y = 0; y < v.thumbH; y++)
		for (int x = 0; x < v.thumbW; x++)
		{
			const int l = v.thumb[y * v.thumbW + x];
			list->AddRectFilled(ImVec2(o.x + (float)x * cw, o.y + (float)y * ch),
					ImVec2(o.x + (float)(x + 1) * cw + 0.5f, o.y + (float)(y + 1) * ch + 0.5f), IM_COL32(l, l, l, 255));
		}
	const float sx = w / (float)v.cameraWidth, sy = h / (float)v.cameraHeight;
	if (v.found)
	{
		ImVec2 q[4];
		for (int i = 0; i < 4; i++)
			q[i] = ImVec2(o.x + v.corners[i][0] * sx, o.y + v.corners[i][1] * sy);
		list->AddPolyline(q, 4, t.good, ImDrawFlags_Closed, px(3));
	}
	// The middle of the camera's picture is where the gun points.
	const ImVec2 c(o.x + w * 0.5f, o.y + h * 0.5f);
	const ImU32 mark = v.found && !v.offScreen ? t.good : t.bad;
	const float r = px(14);
	list->AddLine(ImVec2(c.x - r, c.y), ImVec2(c.x + r, c.y), mark, px(3));
	list->AddLine(ImVec2(c.x, c.y - r), ImVec2(c.x, c.y + r), mark, px(3));
	list->AddCircle(c, r * 0.6f, mark, 24, px(2));
}
}

// What the gun and its camera do, for the player to see (in place of the boot
// log's "sinden:" lines): found, how, the camera, the screen in its pictures,
// where it aims, the buttons pressed now with what they are to the GunCon.
// Over the game, with its border kept bright, so the camera finds the screen
// while the page is open.
void sindenStatusPage(Frame& f)
{
	(void)f;
	sinden::watchFrame();
	const options::Frontend& o = options::frontend();
	const sinden::Status st = sinden::status();
	const sinden::AimView& v = sinden::aimView();
	const sinden::Buttons b = sinden::buttons();
	std::vector<Item> items;

	items.push_back(header("The gun"));
	{
		std::string state = sinden::stateName(st.state);
		state[0] = (char)std::toupper((unsigned char)state[0]);
		if (o.sinden < 1 || o.sinden > 2)
			state = "Off in the settings";
		items.push_back(fact("State", state, st.why.empty() ? "What PSSwanStation has done with the gun so far. The console "
				"shows a notice of a keyboard and, when it is let go, of a device disconnected: that is the gun's "
				"buttons, which it sends as a keyboard does, and is expected." : "Now: " + st.why + "."));
	}
	items.push_back(fact("USB", st.vendor == 0 && st.product == 0 ? "Not found"
			: format("%04x:%04x", st.vendor, st.product) + (st.route.empty() ? "" : ", " + st.route),
			"The gun's USB vendor and product, and how it is read: through the console's USB library (libSceUsbd) or "
			"the kernel's own nodes (ugen)."));
	items.push_back(fact("Serial port", !st.serial ? "No answer"
			: (st.firmware.empty() ? std::string("Answered") : "Firmware " + st.firmware)
					+ (st.camera.empty() ? "" : ", " + st.camera),
			"The gun's settings port: its firmware, its camera and its own calibration are read from it."));
	items.push_back(fact("Camera", st.width <= 0 ? "No pictures"
			: format("%s %dx%d, %.0f a second", st.format.c_str(), st.width, st.height, st.framesPerSecond),
			"What the gun's camera sends. About 60 pictures a second keep the aim up with the gun."));
	{
		Item item = fact("Buttons now", st.buttons || b.reports > 0 ? sindenPressed(b) : "No reports",
				format("Press the gun's buttons to test them: each shows here with what it is to the GunCon. The trigger "
						"fires; the pump fires off the screen, which is the GunCon's reload; the keys a and c are its A, "
						"b and d its B (Sinden's setup for emulators sends them from the front buttons). %llu reports "
						"read.", (unsigned long long)b.reports));
		items.push_back(item);
	}

	items.push_back(header("The screen in its camera"));
	{
		const bool fresh = v.at >= 0 && now() - v.at < 1.0;
		items.push_back(fact("Border found", !fresh ? "No pictures"
				: format("In %d of %d pictures", v.foundIn, v.seen),
				"In how many of the camera's pictures of the last two seconds the white border round the game was "
				"found. Fewer than all: the gun is too far, the border too thin (Settings, the Border row), or "
				"something bright beside the screen."));
		std::string level = "-";
		if (fresh && v.found)
		{
			level = format("Quality %.2f, white at %.0f of 255", v.quality, v.borderLevel);
			if (v.borderLevel > 230)
				level += " (too bright)";
			else if (v.borderLevel < 110)
				level += " (dim)";
		}
		items.push_back(fact("Border", level, "How sure the tracker is of the screen's edges (1 is sure), and how "
				"bright the white border is to the camera. Above about 230 it is clipped: the camera's exposure is too "
				"high for this room, and the aim wobbles; below about 110 the border is hard to tell from the room."));
		std::string aim = "-";
		if (fresh)
			aim = !v.found ? "The screen is not in view"
					: v.offScreen ? "Off the picture" : sindenPercent(v.x) + " across, " + sindenPercent(v.y) + " down";
		items.push_back(fact("Aim", aim, "Where the gun points, from the middle of the game's picture to its "
				"edges. The game gets a shot off the screen while the gun points away from the picture."));
	}

	items.push_back(header("Calibration"));
	{
		const sinden::Calibration gun = sinden::calibration();
		items.push_back(fact("The gun's own", gun.known ? format("%+.2f%%, %+.2f%%", (gun.rawX - 10000) / 100.0,
				(gun.rawY - 10000) / 100.0) : "Not read", "The calibration kept in the gun, set with Sinden's software "
				"on a PC. PSSwanStation uses it as it is."));
		Item mine = action(icon::Screen, "Calibrate", "Aim at a cross in the middle of the game's picture and pull the "
				"trigger: the shots land where the gun points from then on, for every game. On top of the gun's own "
				"calibration.", [] { push(Page::SindenAim); });
		mine.value = o.sindenOffsetX == 0 && o.sindenOffsetY == 0 ? "None"
				: format("%+.2f%%, %+.2f%%", o.sindenOffsetX / 100.0, o.sindenOffsetY / 100.0);
		mine.enabled = o.sinden >= 1 && o.sinden <= 2 && st.state == sinden::State::Streaming;
		items.push_back(mine);
		if (o.sindenOffsetX != 0 || o.sindenOffsetY != 0)
			items.push_back(action(icon::Undo, "Take the calibration away", "Back to the gun's own calibration only.", [] {
				options::frontend().sindenOffsetX = 0;
				options::frontend().sindenOffsetY = 0;
				options::saveFrontend();
				diag::mark("sinden: the title's calibration taken away");
			}));
	}

	const Item *focused = menuPage(f, "Sinden Lightgun", "", items, 720);
	// The camera's view at the right, under the explanation.
	const float W = unitsWide(), H = unitsHigh();
	const float x0 = 64 + 720 + 24, x1 = std::min(x0 + 700, W - 64);
	const float boxW = x1 - x0 - 32, boxH = boxW * 3.f / 4.f;
	const float y1 = H - 88, y0 = y1 - boxH - 32 - 40;
	panel(at(x0, y0), at(x1, y1), withAlpha(theme().panel, 0.85f), 16);
	text(at(x0 + 16, y0 + 8), theme().dim, "What the gun's camera sees", Body, 22);
	sindenPreview(at(x0 + 16, y0 + 48), at(x1 - 16, y1 - 16));
	standardHints(focused);
}

// The calibration: the game's picture, undimmed, with its border and a cross in
// its middle. The trigger pulled with the gun on the cross: the aim of the
// last few pictures, averaged, is what the middle must be, and the title's
// calibration takes it away. Circle leaves without a change.
void sindenAimPage(Frame& f)
{
	struct Sample
	{
		double at;
		float x, y;
	};
	static std::vector<Sample> samples;
	static uint64_t lastPicture;
	static bool triggerWas;
	if (f.fresh)
	{
		samples.clear();
		lastPicture = 0;
		triggerWas = true;	// a pull already held is not the one that sets it
		f.fresh = false;
		diag::mark("sinden: calibration opened (the title's %d, %d)", options::frontend().sindenOffsetX,
				options::frontend().sindenOffsetY);
	}
	sinden::watchFrame();
	const sinden::AimView& v = sinden::aimView();
	const double t = now();
	if (v.picture != lastPicture)
	{
		lastPicture = v.picture;
		if (v.found)
			samples.push_back({ v.at, v.rawX, v.rawY });
	}
	while (!samples.empty() && t - samples.front().at > 0.3)
		samples.erase(samples.begin());

	const sinden::Buttons b = sinden::buttons();
	const bool trigger = ((b.mouse | b.joystick) & 1u) != 0;
	const bool pulled = trigger && !triggerWas;
	triggerWas = trigger;

	// The cross, in the middle of the picture.
	ImDrawList *list = draw();
	const float W = width(), H = height();
	const ImVec2 c(W * 0.5f, H * 0.5f);
	const float r = px(40);
	const ImU32 ink = IM_COL32(255, 40, 40, 255);
	list->AddLine(ImVec2(c.x - r, c.y), ImVec2(c.x + r, c.y), ink, px(4));
	list->AddLine(ImVec2(c.x, c.y - r), ImVec2(c.x, c.y + r), ink, px(4));
	list->AddCircle(c, r * 0.5f, ink, 32, px(3));
	if (v.found && !samples.empty())
	{
		// Where the gun points now, with the title's calibration as it is.
		const float gx = gameB.x > gameA.x ? (gameA.x + gameB.x) * 0.5f + v.x * (gameB.x - gameA.x) * 0.5f : c.x;
		const float gy = gameB.y > gameA.y ? (gameA.y + gameB.y) * 0.5f + v.y * (gameB.y - gameA.y) * 0.5f : c.y;
		list->AddCircle(ImVec2(gx, gy), px(10), theme().good, 20, px(3));
	}
	const std::string say = !v.found ? "Point the gun at the screen: its camera does not see the border"
			: "Aim at the red cross in the middle and pull the trigger";
	const ImVec2 size = measure(say, Body, 28);
	const ImVec2 at0((W - size.x) * 0.5f, c.y + r + px(30));
	list->AddRectFilled(ImVec2(at0.x - px(20), at0.y - px(10)), ImVec2(at0.x + size.x + px(20), at0.y + size.y + px(10)),
			IM_COL32(0, 0, 0, 200), px(10));
	text(at0, IM_COL32(255, 255, 255, 255), say, Body, 28);

	options::Frontend& o = options::frontend();
	if ((pulled || hit(confirmButton)) && !samples.empty())
	{
		float sx = 0, sy = 0;
		for (const Sample& s : samples)
		{
			sx += s.x;
			sy += s.y;
		}
		sx /= (float)samples.size();
		sy /= (float)samples.size();
		// -1 to 1 across the picture is two ten-thousandths a unit.
		o.sindenOffsetX = std::clamp(-(int)std::lround(sx / 2e-4f), -2000, 2000);
		o.sindenOffsetY = std::clamp(-(int)std::lround(sy / 2e-4f), -2000, 2000);
		options::saveFrontend();
		diag::mark("sinden: calibrated: the gun at %.4f, %.4f over %zu pictures; the title's calibration %d, %d", sx, sy,
				samples.size(), o.sindenOffsetX, o.sindenOffsetY);
		cue(sound::Select);
		pop();
		inform("Sinden Lightgun", format("Calibrated: %+.2f%% across, %+.2f%% down.", o.sindenOffsetX / 100.0,
				o.sindenOffsetY / 100.0));
		return;
	}
	if (hit(cancelButton))
	{
		diag::mark("sinden: calibration left without a change");
		pop();
		return;
	}
	hintBar({ { confirmButton, "Set (or the trigger)" }, { cancelButton, "Cancel" } });
}

}
