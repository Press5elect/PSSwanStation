/*
	PSSwanStation - what the interface's files share (ui.cpp, ui_more.cpp).

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	ui.cpp has the page stack, the lists every menu page is made of, the
	library, the settings and a game's details; ui_more.cpp has the pages that
	came later (memory cards, achievements, netplay, updates, the text
	keyboard and others) and what is drawn over a running game.
*/
#pragma once

#include "ui.h"

#include <functional>
#include <string>
#include <vector>

namespace fe::ui
{

// ------------------------------------------------------------------- input

struct Input
{
	uint32_t held = 0, pressed = 0, repeat = 0;
};
extern Input in;
extern uint32_t confirmButton, cancelButton;
bool hit(uint32_t button);
bool nav(uint32_t button);
void consumeInput();
// The sound this frame's confirm makes, instead of the usual (sound::Id).
void cue(int id);
// When a button was last pressed, by the animations' clock.
extern double lastInputAt;

// ------------------------------------------------------------------- pages

enum class Page
{
	MainMenu,
	Settings,	// a: category, b: 1 for the running game's own values
	Pause,
	States,		// a: 0 save, 1 load
	Discs,
	Cheats,
	Details,	// the game in `chosen`
	Launch,		// the swan sees the game in `chosen` off; a: state slot, b: disc
	Loading,	// a network game being read; a: state slot
	Search,		// a game looked for by its name
	Message,	// s: title, s2: text
	Confirm,	// s: title, s2: text, action
	// ui_more.cpp
	LibraryOptions,	// how the library is sorted and what it shows
	Cover,			// a cover chosen for the game the details are of
	Cards,			// the memory cards
	Card,			// one card (s: its file); a: 1 when it is one to bring in
	CardPick,		// which card a save is copied to (s: from, a: the save's block)
	Buttons,		// which button of the pad is which of the PlayStation's
	Achievements,	// the running game's
	Account,		// the RetroAchievements account
	Netplay,
	Text,			// the keyboard: s: what is asked for, s2: the text so far, a: 1 hides it, b: 1 numbers and dots
	Update,
	SafeStart,
	Shortcuts,		// what the shortcuts are
	Memory,			// values found in the game's memory, and watched
	Speedrun,		// the speedrun timer and the game's splits
	Web,			// the web panel: its switch, the address and the QR code
	Cloud,			// cloud saves: the account, signing in (a QR code), what is kept
	Original,		// what is not as the PlayStation had it, to put back
	Shaders,		// shader presets brought in from a USB drive
	WhatsNew,		// what changed: a: the build the console had before (0: every build)
	DiscDrive,		// how to play the disc in a drive (the game in `chosen`); a: state slot
	Shares,			// the network shares: network.cfg's folders, the account, servers found
	HdrTest,		// Adjust HDR brightness: a: the step (0 the highlights, 1 the white level)
	SettingsSearch,	// settings found by a word (ui_board.cpp): s: the words, b: 1 for the game's own values
	GameFolders,	// the game folders added (ui_folders.cpp)
	FolderBrowse,	// a folder browser: s: its title, s2: the folder shown ("" the places)
	SindenStatus,	// the Sinden Lightgun: what it and its camera do, a picture, the buttons (ui_more.cpp)
	SindenAim,		// the Sinden Lightgun's calibration: the gun aimed at a cross in the middle
	// ui_esde.cpp
	Themes,			// the ES-DE theme: which, its variant, colours, sizes
	ThemeDownload,	// ES-DE themes to fetch
};

struct Frame
{
	Page page;
	int a = 0, b = 0;
	std::string s, s2;
	std::function<void()> action;
	int cursor = 0;
	float scroll = 0, scrollTarget = 0;
	bool fresh = true;
	int picker = -1, pickCursor = 0;
	float pickScroll = 0;
	double opened = 0;
};

extern std::vector<Frame> stack;
// What a page asked for; done after the frame is drawn, when no reference
// into the stack or a page's list is alive.
extern std::function<void()> deferred;
// Closing the game takes its picture away, and the frame being drawn still
// shows it: that waits for the start of the next frame.
extern bool closeGame;
extern bool quit;
extern library::Game chosen;

void push(Page page, int a = 0, int b = 0, const std::string& s = "", const std::string& s2 = "",
		std::function<void()> action = {});
void pop();
// A page that says something went wrong, and one that only says something.
void message(const std::string& title, const std::string& text);
void inform(const std::string& title, const std::string& text);
// Back to the game, from any depth of menus.
void resume();

// Logical size of the screen, in units (1920 x 1080 at the normal size).
float unitsWide();
float unitsHigh();
ImVec2 at(float x, float y);
float toUnits(float pixels);
// How high wrapped body text is, in units.
float fontsHeight(const std::string& value, float wrapUnits, float size = 23);
float smooth(float x);
float glide(float x);

// ------------------------------------------------------------------- lists

struct Item
{
	std::string label, value, info;
	const char *icon = nullptr;
	bool enabled = true, header = false;
	int mark = 0;		// 1: the game's own value, 2: held by a patch
	bool ticked = false;
	// One of several: Left/Right steps through them, confirm opens the list
	// (or flips, when there are two).
	std::vector<std::string> choices;
	int current = -1;
	std::function<void(int)> choose;
	// A number: Left/Right steps it.
	std::function<void(int)> adjust;
	std::function<void()> activate;
	std::function<void()> alt;		// Square
	std::string altHint;
	std::string confirmHint;
	// A small picture at the row's left (a save's icon, an achievement's badge).
	Image picture;
	// The choices are things to do with the row, not values of it: confirm
	// opens them as a list, and Left and Right leave them alone.
	bool menu = false;
	// What the settings board knows of the row (ui_board.cpp): the emulator's
	// option key ("swanstation_...") or a picture setting ("picture:scaling");
	// for an emulator option its default's choice and a note of this title's.
	std::string key;
	int defaultChoice = -1;
	std::string note;
	// Not at its default: a light beside it.
	bool lit = false;
};

Item header(const std::string& label);
Item action(const char *icon, const std::string& label, const std::string& info, std::function<void()> activate,
		bool enabled = true);
Item fact(const std::string& label, const std::string& value, const std::string& info = "");
// The games' videos: the switch, their sound and (withDelay) how long the
// cursor stays on a game before its video starts in the library's own views.
void videoSettingItems(std::vector<Item>& items, bool withDelay);
// A switch of the frontend's settings (saved when it is changed).
Item toggle(const std::string& label, bool *value, const std::string& info, std::function<void()> changed = {});
Item choice(const std::string& label, int current, std::vector<std::string> names, const std::string& info,
		std::function<void(int)> set);

// Draws a list in the box and works it with the pad. The item under the
// cursor, or null.
const Item *runList(Frame& f, std::vector<Item>& items, float x0, float y0, float x1, float y1);
// A list in a panel in the middle of the screen, over whatever is behind
// (`rowsHigh` units of rows), with a note under it.
const Item *panelList(Frame& f, const std::string& title, std::vector<Item>& items, float panelW, float rowsHigh,
		const std::string& note = "");
// A page that is one list at the left with an explanation at the right.
const Item *menuPage(Frame& f, const std::string& title, const std::string& subtitle, std::vector<Item>& items,
		float listWidth = 780);
void standardHints(const Item *focused, const char *confirm = "Select");
// Which build this is, in the top right corner.
void buildTag(float alpha = 1.f);

// ------------------------------------------------------------- the library

// The game the details page is of.
const library::Game& detailsGame();
const std::string& detailsSerial_();
// Starts a game. `slot`: a state to start from, -1 none; `disc`: the one in
// the tray, -1 the one last played.
void launch(const library::Game& game, int slot, int disc = -1);
// Starts it now, with no animation and no page before it (ui.cpp).
void begin(const library::Game& game, int slot, int disc);
// The loading page's state, fresh for a game being read (ui.cpp).
void loadingBegin();
void openDetails(const library::Game& game);
void openSearch();
void scanEverything();
std::string agoText(int64_t when);
// The library's lists are made anew (sorting, filters, favourites changed).
void libraryChanged();

// ----------------------------------------------------------- ui_flow.cpp

// The games a view in space shows, as the library has them.
struct FlowGames
{
	int count = 0;
	std::function<Image(int)> cover;
	std::function<const library::Game&(int)> game;
	// One line about a game (its region, year, kind), and what is known of it.
	std::function<std::string(int)> facts, about;
};
// The views in space: this title's own, then the Aurora layout files of
// <root>layouts. The library's "View" setting is 3 and up for these.
std::vector<std::string> flowNames();
// Every view the library has, as the "view" setting counts them: the
// shelves, the grid, the list, then those.
std::vector<std::string> libraryViewNames();
bool flowIsOwn(int index);
// The layouts folder is read again when the names are next asked for.
void flowRescan();
// Draws view `index` between `top` and `bottom` (in units) and, when `active`,
// moves the cursor with the pad. False when there is no such view.
bool flowView(int index, const FlowGames& games, int& cursor, bool active, bool fresh, float top, float bottom);

// ----------------------------------------------------------- ui_esde.cpp

// The games an ES-DE theme's gamelist view shows, as the library has them.
struct EsdeGames
{
	int count = 0;
	std::function<const library::Game&(int)> game;
	// What the game database knows of a game, or null.
	std::function<const gamedb::Info *(int)> info;
};
// The library's "view" setting for "the ES-DE theme chosen" (themes.cfg names it).
constexpr int EsdeView = 62;
// The ES-DE themes found, as the View choice names them ("ES-DE: Art Book Next").
std::vector<std::string> esdeViewNames();
// The chosen theme among those (-1: none), and choosing one.
int esdeViewIndex();
void esdeChooseView(int index);
// The themes folders are read again when next looked at.
void esdeRescan();
// The library is set to an ES-DE theme that is there.
bool esdeChosen();
// Draws the chosen theme's gamelist view over the whole screen and moves its
// list with the pad (when `active`); `hints` go in the theme's help. False
// when the theme cannot be drawn (esdeProblem says why): the caller draws
// the library its own way.
bool esdeView(const EsdeGames& games, int& cursor, bool active, bool fresh, const std::vector<Hint>& hints);
std::string esdeProblem();
// The "View" choice as libraryViewNames() lists it: the current one, and choosing.
int libraryViewChoice();
void chooseLibraryView(int index);
void themesPage(Frame& f);
void themeDownloadPage(Frame& f);

// ----------------------------------------------------------- ui_more.cpp

void libraryOptionsPage(Frame& f);
void coverPage(Frame& f);
void cardsPage(Frame& f);
void cardPage(Frame& f);
void cardPickPage(Frame& f);
void buttonsPage(Frame& f);
void achievementsPage(Frame& f);
void accountPage(Frame& f);
void netplayPage(Frame& f);
void textPage(Frame& f);
void updatePage(Frame& f);
void safeStartPage(Frame& f);
void shortcutsPage(Frame& f);
void memoryPage(Frame& f);
void speedrunPage(Frame& f);
void webPage(Frame& f);
void cloudPage(Frame& f);
void originalPage(Frame& f);
// How many settings in force are not as the PlayStation had them.
size_t originalDifferences();
void shadersPage(Frame& f);
void sharesPage(Frame& f);
void hdrTestPage(Frame& f);
void sindenStatusPage(Frame& f);
void sindenAimPage(Frame& f);
// The Sinden pages: is the border drawn round the game now; one with no game.
bool sindenBorderShown();
void sindenBorderAlone();
void whatsNewPage(Frame& f);
void discDrivePage(Frame& f);
// ui_folders.cpp: Settings, Library, Folders.
void gameFoldersPage(Frame& f);
void folderBrowsePage(Frame& f);
void folderItems(std::vector<Item>& items);
// With `makeName`, a folder's list also offers making a folder of that name in
// it and choosing that (as OGBox's "Make a folder named OGBox here").
void browseFolder(const std::string& title, std::function<void(const std::string&)> done,
		const std::string& makeName = std::string());

// The keyboard: asks for a text and hands it to `done` when it is confirmed.
void askText(const std::string& title, const std::string& initial, bool hidden, bool address,
		std::function<void(const std::string&)> done);
// The hexadecimal keypad: asks for GameShark codes, one "80012345 0063" a line.
void askCode(const std::string& title, const std::string& initial, std::function<void(const std::string&)> done);

// Over a running game, with no menu open: the shortcuts (OPTIONS held with
// another button), which take the pads from the game while they are pressed.
// True when OPTIONS was tapped by itself: the menu is to open.
bool gameShortcuts();
// What is drawn over the game: the scanlines and the border round it are
// drawGame's (ui.cpp); this is the speed and rewind marks, a light gun's
// aim, netplay's state.
void gameMarks();
// A notice with a heading and a picture (an achievement), bottom left.
// Returns its height in units.
float drawNotice(const host::Message& message, float y);
// Where the game's picture is on the screen, in pixels (drawGame sets it).
extern ImVec2 gameA, gameB;
// OPTIONS closed a menu and is still held: until it is let go it opens none.
extern bool optionsSpent;
// The picture's surroundings and the scanlines over it: `p0`..`p1` is where
// the picture is, in pixels.
void drawBorder(ImDrawList *list, void *texture, float u, float v, ImVec2 p0, ImVec2 p1);
void drawScanlines(ImDrawList *list, ImVec2 p0, ImVec2 p1);

// The swan takes the screen when nothing was pressed for a while. True while
// it has it (nothing else is drawn or worked).
bool idleSwan(bool allowed);
// What must be said once the library is first on the screen: files that are
// kept outside and cannot be reached, a start made safely, an update.
void startNotices();
// The settings rows of the frontend's later pages.
void moreSettings(int kind, std::vector<Item>& items);
// The Picture page's rows: for every game, or the loaded game's own.
void pictureItems(bool forGame, std::vector<Item>& items);
// Rows for a game's details ("More"): favourite, hidden, cover, texture pack.
void detailsMoreItems(std::vector<Item>& items);
// Rows the pause menu gains.
void pauseMoreItems(std::vector<Item>& items);

}
