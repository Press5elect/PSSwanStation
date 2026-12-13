/*
	PSSwanStation - the Sinden Lightgun on a PC (sinden.h). The gun is read
	over the console's USB only (src/ps5/sinden_ps5.cpp); here its state stays
	Off, so the host build links and runs without it.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	For the PC tests (ps5/tests/sinden-aim) a stand-in gun:
	SWANSTATION_SINDEN_FAKE="x,y[,mouse[,key]]" makes it a gun that streams
	at 60 pictures a second, each one the camera's view of the screen with the
	gun pointing at (x, y) of the picture inside the border (-1 to 1, as the
	tracker reports it; beyond that it points off the picture), the white
	border as ui.cpp draws it round a mid-grey picture in a dark room, and the
	mouse buttons (bit 0 the trigger, 1 the pump, 2 the middle one) and one
	keyboard key (a HID usage: 4 is a) held. Everything after the gun's
	pictures (the tracker, the GunCon, the status page) is the title's own.
*/
#include "fe.h"
#include "sinden.h"
#include "ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace fe::sinden
{
namespace
{
struct Fake
{
	bool on = false;
	float x = 0, y = 0;
	uint32_t mouse = 0;
	uint8_t key = 0;
	std::vector<uint8_t> picture;
	uint64_t number = 0;
	double last = -1;
};

Fake& fake()
{
	static Fake f = [] {
		Fake f;
		if (const char *v = getenv("SWANSTATION_SINDEN_FAKE"))
		{
			unsigned mouse = 0, key = 0;
			f.on = sscanf(v, "%f,%f,%u,%u", &f.x, &f.y, &mouse, &key) >= 2;
			f.mouse = mouse;
			f.key = (uint8_t)key;
		}
		return f;
	}();
	return f;
}

constexpr int CamW = 640, CamH = 480;

// The camera's view: the gun points at the middle of the frame, so the
// picture is placed with (x, y) there.
void draw(Fake& f)
{
	float aspect = 4.f / 3.f, borderX = 0, borderY = 0;
	ui::sindenPicture(aspect, borderX, borderY);
	f.picture.assign((size_t)CamW * CamH, 24);	// the room
	const float pw = 360.f, ph = pw / aspect;		// the picture inside the border, in camera pixels
	const float cx = CamW * 0.5f - f.x * pw * 0.5f, cy = CamH * 0.5f - f.y * ph * 0.5f;
	const float bx = std::max(2.f, borderX * pw), by = std::max(2.f, borderY * ph);
	const float ix0 = cx - pw * 0.5f, ix1 = cx + pw * 0.5f, iy0 = cy - ph * 0.5f, iy1 = cy + ph * 0.5f;
	for (int y = 0; y < CamH; y++)
	{
		for (int x = 0; x < CamW; x++)
		{
			const float px = (float)x + 0.5f, py = (float)y + 0.5f;
			uint8_t v = 24;
			if (px >= ix0 - bx && px < ix1 + bx && py >= iy0 - by && py < iy1 + by)
				v = 210;		// the border
			if (px >= ix0 && px < ix1 && py >= iy0 && py < iy1)
				v = 90;			// the game's picture
			f.picture[(size_t)y * CamW + (size_t)x] = v;
		}
	}
}
}

void start(const Options&) {}

void stop() {}

bool startIfAsked()
{
	return false;
}

bool claims(uint16_t, uint16_t)
{
	return false;
}

Status status()
{
	Status s;
	if (!fake().on)
		return s;
	s.state = State::Streaming;
	s.why = "a stand-in gun (SWANSTATION_SINDEN_FAKE)";
	s.vendor = 0x16c0;
	s.product = 0x0f38;
	s.route = "stand-in";
	s.serial = true;
	s.buttons = true;
	s.firmware = "test";
	s.camera = "drawn";
	s.format = "Y";
	s.width = CamW;
	s.height = CamH;
	s.framesPerSecond = 60;
	return s;
}

State state()
{
	return fake().on ? State::Streaming : State::Off;
}

bool latestFrame(Frame& out)
{
	Fake& f = fake();
	if (!f.on)
		return false;
	const double t = now();
	if (f.last >= 0 && t - f.last < 1.0 / 60.0)
		return false;
	f.last = t;
	draw(f);
	out.luma = f.picture.data();
	out.width = CamW;
	out.height = CamH;
	out.stride = CamW;
	out.time = t;
	out.number = ++f.number;
	return true;
}

Buttons buttons()
{
	Buttons b;
	if (fake().on)
	{
		b.mouse = fake().mouse;
		b.keys[0] = fake().key;
		b.reports = fake().number;
	}
	return b;
}

Calibration calibration()
{
	return Calibration();
}

}
