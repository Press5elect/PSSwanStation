/*
	PSSwanStation - the test of what is heard where a game's sound breaks off
	and starts again (audio.cpp).

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	A 440 Hz tone is a game's sound. It is paused, let run dry, emptied by a
	loaded state, and given in one burst; frames come late again and again.
	A click is a corner in what comes out: the largest change of slope from
	one sample to the next, 53 for the tone itself, thousands for a hard cut.
*/
#include "fe.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <vector>

namespace fe
{
namespace diag { void mark(const char *, ...) {} }
namespace platform { bool audioOpen() { return true; } void audioClose() {} }
namespace options { Frontend& frontend() { static Frontend f; return f; } }
}

using namespace fe;

namespace
{
int wrong = 0;

void check(bool ok, const char *what, const char *how, ...)
{
	char text[200];
	va_list args;
	va_start(args, how);
	vsnprintf(text, sizeof(text), how, args);
	va_end(args);
	printf("%s %-44s %s\n", ok ? "ok  " : "BAD ", what, text);
	wrong += !ok;
}

// The game and the output on one clock.
struct Bench
{
	std::vector<int16_t> out;
	double given = 0, taken = 0;		// seconds
	size_t sample = 0;

	explicit Bench(int latency)
	{
		options::frontend().audioLatency = latency;
		audio::clear();
		audio::setPaused(false);
		audio::setMuted(false);
	}
	void frame()
	{
		int16_t in[735 * 2];
		for (size_t i = 0; i < 735; i++, sample++)
			in[i * 2] = in[i * 2 + 1] = (int16_t)std::lround(16000 * std::sin(6.283185307179586 * 440 * (double)sample / 44100));
		audio::push(in, 735);
		given += 735 / 44100.0;
	}
	void output(double until)
	{
		int16_t grain[512];
		for (; taken < until; taken += 256 / 48000.0)
		{
			audio::render(grain, 256);
			out.insert(out.end(), grain, grain + 512);
		}
	}
	void run(double seconds)
	{
		for (const double end = given + seconds; given < end;)
		{
			frame();
			output(given);
		}
	}
	void stand(double seconds)
	{
		given += seconds;
		output(given);
	}
	// The sharpest corner since `from` (frames).
	int corner(size_t from) const
	{
		int most = 0;
		for (size_t i = std::max<size_t>(from, 1); i + 1 < out.size() / 2; i++)
			most = std::max(most, std::abs(out[i * 2 + 2] - 2 * out[i * 2] + out[i * 2 - 2]));
		return most;
	}
	size_t now() const { return out.size() / 2; }
};

// The worst of many moments, as a cut may fall where the tone is at zero.
template<typename Event> int worst(Event event)
{
	int most = 0;
	for (int i = 0; i < 40; i++)
	{
		Bench bench(1);
		bench.run(0.5 + 0.0171 * i);
		const size_t from = bench.now() - 2;
		event(bench);
		most = std::max(most, bench.corner(from));
	}
	return most;
}
}

int main()
{
	constexpr int Smooth = 400;
	auto corner = [](const char *what, int most) { check(most < Smooth, what, "corner of %d at most", most); };
	corner("no break at all", worst([](Bench& b) { b.run(0.3); }));
	corner("paused", worst([](Bench& b) { audio::setPaused(true); b.stand(0.2); }));
	corner("paused and going on", worst([](Bench& b) {
		audio::setPaused(true);
		b.stand(0.2);
		audio::setPaused(false);
		b.run(0.3);
	}));
	corner("run dry and going on", worst([](Bench& b) { b.stand(0.2); b.run(0.4); }));
	corner("a state loaded", worst([](Bench& b) { audio::clear(); b.run(0.4); }));
	corner("fast forward and back", worst([](Bench& b) {
		audio::setMuted(true);
		b.run(0.2);
		audio::setMuted(false);
		b.run(0.4);
	}));
	auto burst = [](Bench& b) { for (int i = 0; i < 14; i++) { b.frame(); b.given -= 735 / 44100.0; } b.run(0.4); };
	corner("fourteen frames at once", worst(burst));
	{
		Bench b(2);
		b.run(2);
		burst(b);
		b.run(1.6);
		check(audio::fill() * 200 < 90, "two seconds after those, at 16 ms", "%.0f ms late", audio::fill() * 200);
	}
	// One frame in ninety comes late, for ten minutes: how often the sound breaks.
	for (int latency = 0; latency < 3; latency++)
	{
		const double late[3] = { 0.080, 0.045, 0.026 };
		Bench b(latency);
		const unsigned before = audio::underruns();
		for (int i = 0; i < 36000; i++)
		{
			if (i % 90 == 89)
			{
				b.output(b.given + late[latency]);
				b.frame();
			}
			else
				b.run(0.001);
			if (i % 900 == 0)
				b.out.clear();
		}
		const unsigned dry = audio::underruns() - before;
		const float ahead = audio::fill() * 200;
		char what[80];
		snprintf(what, sizeof(what), "latency %d, 400 frames %.0f ms late", latency, late[latency] * 1e3);
		check(dry <= 12, what, "%u breaks, %.0f ms kept at the end", dry, ahead);
		// Then even again: what was added goes away.
		for (int i = 0; i < 30; i++)
		{
			b.run(60);
			b.out.clear();
		}
		const float limits[3] = { 85, 57, 41 };
		check(audio::fill() * 200 < limits[latency], "  and half an hour without", "%.0f ms kept", audio::fill() * 200);
	}
	{
		// One long stall is nobody's timing: nothing is added for it.
		Bench b(2);
		b.run(5);
		b.stand(0.5);
		b.run(20);
		b.stand(0.5);
		b.run(20);
		check(audio::fill() * 200 < 41, "two stalls of half a second", "%.0f ms kept", audio::fill() * 200);
	}
	printf(wrong ? "%d wrong\n" : "all right\n", wrong);
	return wrong != 0;
}
