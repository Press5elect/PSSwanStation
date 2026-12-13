/*
	PSSwanStation - the Sinden Lightgun's aim: the camera's newest picture
	(sinden.h, read over USB on the gun's own thread) through the title's
	tracker (sinden_track.h) into the GunCon (host::lightgunAim), with the
	gun's buttons.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	Called once a frame on the frame's thread (host.cpp, before the GunCon's
	aim is moved), only while "Sinden Lightgun" is on and that player has the
	GunCon. The tracker is told the border's thickness and the picture's shape
	as ui.cpp draws them (ui::sindenPicture), so it does not have to guess
	them, and is made again when they change. A picture in which the screen is
	not found, or whose aim is off the picture, is an aim off the screen: a
	shot then reloads, as the GunCon's games expect.

	The buttons, by Sinden's defaults (its software sets them: the boot log's
	"sinden: buttons:" lines say what each press sends): the trigger (the
	first mouse or joystick button) fires; the pump (the second) fires off the
	screen, which is how the GunCon's games reload; the third is the GunCon's
	B. The keys a and c are its A, b and d its B, as Sinden's setup for other
	emulators has the gun's front buttons send them (gunconButtons).

	The title's own calibration (Sinden Lightgun Status, Calibrate: the gun
	aimed at the middle of the picture) is added to the gun's own. The status
	page reads aimView(): the last picture made small, where the screen was
	found in it and where the gun points.

	Every ten seconds of play the boot log has a "sinden: aim:" line: how many
	pictures came, in how many the screen was found, the median quality, the
	border's level in the camera (above about 230 it is clipped: the camera's
	exposure is too high), and the tracker's time.
*/
#include "fe.h"
#include "sinden.h"
#include "sinden_track.h"
#include "ui.h"

#include <libretro.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace fe::sinden
{
namespace
{
std::unique_ptr<track::Tracker> tracker;
float madeFor[3] = { -1, -1, -1 };	// the picture's aspect and the border's fractions the tracker was made for

// For the boot log's line every ten seconds.
struct Tally
{
	double since = -1;
	int pictures = 0, found = 0, offScreen = 0;
	double trackSeconds = 0, worstSeconds = 0;
	std::vector<float> quality, level;
	bool firstSaid = false;
} tally;

void sayTally(double now)
{
	Tally& t = tally;
	if (t.since < 0)
		t.since = now;
	if (now - t.since < 10.0)
		return;
	auto median = [](std::vector<float>& v) {
		if (v.empty())
			return 0.f;
		std::nth_element(v.begin(), v.begin() + (long)(v.size() / 2), v.end());
		return v[v.size() / 2];
	};
	diag::mark("sinden: aim: %d pictures in %.0f s, the screen found in %d (%d off the picture); quality %.2f, the "
			"border's level %.0f of 255; the tracker %.2f ms a picture (worst %.2f)", t.pictures, now - t.since, t.found,
			t.offScreen, median(t.quality), median(t.level), t.pictures > 0 ? t.trackSeconds * 1000.0 / t.pictures : 0.0,
			t.worstSeconds * 1000.0);
	const bool first = t.firstSaid;
	t = Tally();
	t.since = now;
	t.firstSaid = first;
}

// What the status page shows.
AimView view;
// The pictures of the last two seconds, for its counts.
struct Seen
{
	double at;
	bool found;
};
std::vector<Seen> recent;

void keepView(const Frame& frame, const track::Result& r, float rawX, float rawY, double at)
{
	AimView& v = view;
	v.picture = frame.number;
	v.at = at;
	v.cameraWidth = frame.width;
	v.cameraHeight = frame.height;
	// The picture made small: the mean of each cell.
	const int tw = std::min(AimView::Thumb, frame.width), th = std::min(AimView::Thumb * 3 / 4, frame.height);
	v.thumbW = tw;
	v.thumbH = th;
	for (int ty = 0; ty < th; ty++)
	{
		const int y0 = ty * frame.height / th, y1 = std::max(y0 + 1, (ty + 1) * frame.height / th);
		for (int tx = 0; tx < tw; tx++)
		{
			const int x0 = tx * frame.width / tw, x1 = std::max(x0 + 1, (tx + 1) * frame.width / tw);
			// Every second pixel each way is enough for a cell's level.
			uint32_t sum = 0, n = 0;
			for (int y = y0; y < y1; y += 2)
				for (int x = x0; x < x1; x += 2, n++)
					sum += frame.luma[(size_t)y * (size_t)frame.stride + (size_t)x];
			v.thumb[ty * tw + tx] = (uint8_t)(n > 0 ? sum / n : 0);
		}
	}
	v.found = r.found;
	v.offScreen = !r.found || r.offScreen;
	v.x = r.x;
	v.y = r.y;
	v.rawX = rawX;
	v.rawY = rawY;
	v.quality = r.quality;
	v.borderLevel = r.borderLevel;
	for (int i = 0; i < 4; i++)
	{
		v.corners[i][0] = r.corners[i].x;
		v.corners[i][1] = r.corners[i].y;
	}
	recent.push_back({ at, r.found });
	size_t old = 0;
	while (old < recent.size() && at - recent[old].at > 2.0)
		old++;
	recent.erase(recent.begin(), recent.begin() + (long)old);
	v.seen = (int)recent.size();
	v.foundIn = (int)std::count_if(recent.begin(), recent.end(), [](const Seen& s) { return s.found; });
}

// The newest picture, if there is one, through the tracker: true with `r` its
// result (the title's calibration added) when there was a picture.
bool process(track::Result& r)
{
	Frame frame;
	if (!latestFrame(frame) || frame.luma == nullptr)
		return false;
	float aspect = 4.f / 3.f, borderX = 0, borderY = 0;
	ui::sindenPicture(aspect, borderX, borderY);
	if (!tracker || std::fabs(madeFor[0] - aspect) > 1e-3f || std::fabs(madeFor[1] - borderX) > 1e-4f
			|| std::fabs(madeFor[2] - borderY) > 1e-4f)
	{
		track::Options o;
		o.pictureAspect = aspect;
		o.borderX = borderX;
		o.borderY = borderY;
		tracker = std::make_unique<track::Tracker>(o);
		madeFor[0] = aspect;
		madeFor[1] = borderX;
		madeFor[2] = borderY;
		diag::mark("sinden: aim: the tracker made for a picture %.3f wide to its height, a border of %.4f x %.4f of it",
				aspect, borderX, borderY);
	}
	// The gun's own calibration (its serial port): hundredths of a per cent.
	track::Calibration c;
	const sinden::Calibration gun = calibration();
	if (gun.known && std::abs(gun.rawX - 10000) <= 9900 && std::abs(gun.rawY - 10000) <= 9900)
	{
		c.offsetX = gun.rawX - 10000;
		c.offsetY = gun.rawY - 10000;
	}
	const double began = now();
	r = tracker->update(track::Frame{ frame.luma, frame.width, frame.height, frame.stride }, c, frame.time);
	const double took = now() - began;
	// The title's own calibration, in the same units (ten-thousandths of the
	// picture, -1 to 1 being its whole width: two ten-thousandths a unit).
	const float rawX = r.x, rawY = r.y;
	if (r.found)
	{
		const options::Frontend& f = options::frontend();
		r.x += (float)f.sindenOffsetX * 2e-4f;
		r.y += (float)f.sindenOffsetY * 2e-4f;
		r.offScreen = r.x < -1.f || r.x > 1.f || r.y < -1.f || r.y > 1.f;
	}
	keepView(frame, r, rawX, rawY, began);

	Tally& t = tally;
	t.pictures++;
	t.found += r.found ? 1 : 0;
	t.offScreen += r.found && r.offScreen ? 1 : 0;
	t.trackSeconds += took;
	t.worstSeconds = std::max(t.worstSeconds, took);
	if (r.found)
	{
		t.quality.push_back(r.quality);
		t.level.push_back(r.borderLevel);
		if (!t.firstSaid)
		{
			t.firstSaid = true;
			diag::mark("sinden: aim: the screen found first at picture %llu: aim %.3f, %.3f%s, quality %.2f, turned %.1f "
					"degrees, the border's level %.0f", (unsigned long long)frame.number, r.x, r.y,
					r.offScreen ? " (off the picture)" : "", r.quality, r.roll, r.borderLevel);
		}
	}
	sayTally(began);
	return true;
}
}

uint16_t gunconButtons(const Buttons& b)
{
	const uint32_t pressed = b.mouse | b.joystick;
	bool keyA = false, keyB = false;
	for (const uint8_t key : b.keys)
	{
		// HID usages 4 to 7: the keys a, b, c, d.
		keyA |= key == 0x04 || key == 0x06;
		keyB |= key == 0x05 || key == 0x07;
	}
	uint16_t bits = 0;
	if ((pressed & 1u) != 0)
		bits |= (uint16_t)(1u << RETRO_DEVICE_ID_JOYPAD_R2);
	if ((pressed & 2u) != 0)
		bits |= (uint16_t)(1u << RETRO_DEVICE_ID_JOYPAD_L2);
	if ((pressed & 4u) != 0 || keyB)
		bits |= (uint16_t)(1u << RETRO_DEVICE_ID_JOYPAD_X);
	if (keyA)
		bits |= (uint16_t)(1u << RETRO_DEVICE_ID_JOYPAD_Y);
	return bits;
}

const AimView& aimView()
{
	return view;
}

void watchFrame()
{
	const options::Frontend& f = options::frontend();
	if (f.sinden < 1 || f.sinden > 2 || state() == State::Off)
		return;
	track::Result r;
	process(r);
}

void aimFrame()
{
	const options::Frontend& f = options::frontend();
	if (f.sinden < 1 || f.sinden > 2)
		return;
	const int port = f.sinden - 1;
	if (f.controller[port] != 5 || state() == State::Off)
		return;

	host::lightgunButtons(port, gunconButtons(buttons()));

	track::Result r;
	if (!process(r))
		return;
	const bool off = !r.found || r.offScreen;
	host::lightgunAim(port, r.found ? r.x : 0.f, r.found ? r.y : 0.f, off);
}

}
