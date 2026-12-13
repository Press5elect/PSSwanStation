// PSSwanStation - the console's own notifications: plain ones, and rich ones
// that look and sound like a trophy (RetroAchievements' unlocks).
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
//
// From Crux2 (frontend/ps5_notify.{h,cpp}, "Crux2 by Press5elect",
// GPL-3.0-or-later), from Porpoise 1679c95 (src/porpoise_notify.{hpp,cpp}),
// after PS5SX2's ProsperoNotify.cpp (GPL-3.0-or-later). Callers only queue: a
// thread of its own sends, one at a time, spaced so the system shows each
// picture. A rich notification is posted through libSceNotification when the
// title may load it; else a copy of the small relay payload (notify-relay.elf
// in the title folder, ps5/notify-relay) carries it to the payload loader on
// 127.0.0.1:9021; without either, its text goes out as a plain notification.
#pragma once

#include <string>

namespace fe::notify
{
enum class Sound
{
	Default,	// the system's usual notification sound
	Trophy,		// the trophy sound ("psfx_trophy_toast")
	Platinum,	// the platinum trophy sound ("psfx_platinum_trophy_toast")
	Silent,
};

// Two lines, `message` and `sub`. `icon`: an https address, or a PNG under
// /data (empty for none; anything else is dropped). `trophy`: in the Trophies
// channel, so that it follows the player's trophy notification settings, as a
// real trophy does.
// False when not taken (the queue full, or the title closing).
bool rich(const std::string& message, const std::string& sub, const std::string& icon, Sound sound, bool trophy);
// The system's plain notification, through the same queue.
void plain(const std::string& text);
// No rich notification before `seconds` from now (one in a game's first
// seconds loses its picture).
void hold(int seconds);
// -1: not known yet; 1: rich notifications reach the console; 0: they did
// not the last time (then the title shows its own).
int richState();

// RetroAchievements: true when the console's notification was queued, in
// place of the title's own notice.
bool achievementUnlocked(const std::string& title, const std::string& description, const std::string& badgeUrl);
bool achievementsMastered(const std::string& title, const std::string& text, const std::string& iconUrl);
// A game with achievements started: its first notification waits a moment.
void gameLoaded();

// Until the queue is empty, at most `ms` (the tests).
void flush(int ms);
// The title closing: what still waits is shown at once as plain notifications,
// and one being sent is waited for, at most `ms`. Nothing is taken after it.
void closing(int ms);

// For the tests: the rich notification's JSON, and the relay payload with it
// written into its room (empty when the relay has no room or it does not fit).
std::string payload(const std::string& message, const std::string& sub, const std::string& icon, Sound sound,
		bool trophy, const char *created, const char *id);
std::string relayImage(const std::string& relay, const std::string& json);
}
