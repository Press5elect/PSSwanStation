/*
	PSSwanStation - the test of what the output's sound chain (audio.cpp) does
	to a tone.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	Tones at the emulator's 44.1 kHz go in as a game's sound (and as a video's)
	and what comes out for the 48 kHz output is measured: how loud the tone
	still is, and how loud everything is that was not in it. Also: that a
	constant stays one, that the middle of an impulse comes out once, that the
	left does not reach the right, and what a second of sound costs.
*/
#include "fe.h"

#include <chrono>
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

using Sound = std::vector<int16_t>;

// Sound in as the emulator hands it over (a frame's 735 at a time), out as
// the output asks for it, kept in step so nothing is dropped or runs dry.
Sound through(const Sound& in, int rate, bool video)
{
	audio::clear();
	audio::clearStream();
	audio::setPaused(video);
	audio::setVolume(100);
	audio::setStreamVolume(100);
	Sound out;
	int16_t grain[256 * 2];
	const size_t frames = in.size() / 2;
	double owed = 0;
	for (size_t at = 0; at < frames; at += 735)
	{
		const size_t n = std::min<size_t>(735, frames - at);
		if (video)
			audio::pushStream(&in[at * 2], n, 2, rate);
		else
			audio::push(&in[at * 2], n);
		owed += (double)n * 48000 / rate;
		// The first 100 ms are kept ahead.
		while (owed >= 4800 + 256)
		{
			audio::render(grain, 256);
			out.insert(out.end(), grain, grain + 512);
			owed -= 256;
		}
	}
	return out;
}

Sound tone(double hz, int rate, double seconds)
{
	Sound s((size_t)(rate * seconds) * 2);
	for (size_t i = 0; i < s.size() / 2; i++)
		s[i * 2] = s[i * 2 + 1] = (int16_t)std::lround(16000 * std::sin(6.283185307179586 * hz * (double)i / rate));
	return s;
}

// The tone's level, and all the rest's, in dB of what went in. The ratio is
// nudged as the ring fills, so the tone's pitch is looked for.
void measure(const Sound& s, double hz, double& level, double& rest)
{
	const size_t n = 24000, from = s.size() / 2 - n - 2000;
	double best = 0, all = 0;
	for (size_t i = 0; i < n; i++)
	{
		const double w = 0.5 - 0.5 * std::cos(6.283185307179586 * (double)i / n);
		all += std::pow(s[(from + i) * 2] * w, 2);
	}
	auto power = [&](double f, double *remains) {
		// Least squares of a windowed sine and cosine.
		double cc = 0, ss = 0, cs = 0, xc = 0, xs = 0;
		for (size_t i = 0; i < n; i++)
		{
			const double w = 0.5 - 0.5 * std::cos(6.283185307179586 * (double)i / n);
			const double a = 6.283185307179586 * f * (double)i / 48000, c = std::cos(a) * w, d = std::sin(a) * w;
			const double x = s[(from + i) * 2] * w;
			cc += c * c; ss += d * d; cs += c * d; xc += x * c; xs += x * d;
		}
		const double det = cc * ss - cs * cs, p = (xc * ss - xs * cs) / det, q = (xs * cc - xc * cs) / det;
		if (remains != nullptr)
			*remains = std::max(all - (p * xc + q * xs), 1e-9);
		return p * p + q * q;
	};
	double centre = hz, width = hz * 0.006;
	for (int round = 0; round < 9; round++, width /= 4)
	{
		double found = centre;
		best = 0;
		for (int k = -12; k <= 12; k++)
		{
			const double f = centre + width * k / 12, p = power(f, nullptr);
			if (p > best)
				best = p, found = f;
		}
		centre = found;
	}
	double remains = 0;
	best = power(centre, &remains);
	level = 10 * std::log10(best / (16000.0 * 16000.0));
	rest = 10 * std::log10(remains / (16000.0 * 16000.0 * 0.375 * n / 2));
}
}

int main()
{
	options::frontend().audioLatency = 0;
	for (int video = 0; video < 2; video++)
		for (double hz : { 100.0, 1000.0, 5000.0, 10000.0, 15000.0, 18000.0 })
		{
			double level, rest;
			// The game's ring settles first; a video's ratio is fixed.
			measure(through(tone(hz, 44100, video ? 2 : 90), 44100, video != 0), hz, level, rest);
			char what[80];
			snprintf(what, sizeof(what), "%s, %.0f Hz", video ? "a video's sound" : "a game's sound", hz);
			// A game's pitch is still nudged a little, the more to be seen the higher the tone.
			const double limit = video ? -80 : -38 - 16 * std::log10(18000 / hz);
			check(std::fabs(level) < 0.1 && rest < limit, what, "tone %+.2f dB, the rest %.1f dB", level, rest);
		}
	{
		const Sound in = tone(9000, 48000, 1), out = through(in, 48000, true);
		int most = 0;
		for (int lag = -64; lag <= 64; lag++)
		{
			int diff = 0;
			for (size_t i = 9600; i < 19200; i++)
				diff = std::max(diff, std::abs(in[i * 2] - out[(i + lag) * 2]));
			if (lag == -64 || diff < most)
				most = diff;
		}
		check(most == 0, "a video's sound at 48 kHz is left alone", "off by %d at most", most);
	}
	{
		Sound in(44100 * 2 * 2);
		for (size_t i = 0; i < in.size() / 2; i++)
			in[i * 2] = 32767, in[i * 2 + 1] = 0;
		const Sound out = through(in, 44100, false);
		int low = 32767, high = -32768, right = 0;
		for (size_t i = 9600; i < out.size() / 2; i++)
		{
			low = std::min<int>(low, out[i * 2]);
			high = std::max<int>(high, out[i * 2]);
			right = std::max(right, std::abs(out[i * 2 + 1]));
		}
		check(low >= 32765 && high <= 32767 && right == 0, "a constant, full on the left", "%d to %d, right %d", low, high,
				right);
	}
	{
		// The loudest square wave there is: cut at the top, never wrapped round.
		Sound in(44100 * 2 * 2);
		for (size_t i = 0; i < in.size() / 2; i++)
			in[i * 2] = in[i * 2 + 1] = (i / 50) & 1 ? -32768 : 32767;
		const Sound out = through(in, 44100, false);
		int turns = 0;
		for (size_t i = 9600; i + 1 < out.size() / 2; i++)
			turns += (out[i * 2] > 0) != (out[i * 2 + 2] > 0);
		const double wanted = (double)(out.size() / 2 - 9600) / (50.0 * 48000 / 44100);
		check(std::fabs(turns - wanted) < wanted * 0.01, "a full square wave does not wrap", "%d turns, %.0f wanted", turns,
				wanted);
	}
	// A game a little fast or slow against the output, its frames coming early and late, with
	// every "Audio Latency": nothing runs dry and nothing is dropped.
	for (int latency = 0; latency < 3; latency++)
		for (double speed : { 0.999, 1.0, 1.001 })
		{
			options::frontend().audioLatency = latency;
			audio::clear();
			audio::setPaused(false);
			const Sound frame = tone(1000, 44100, 735.0 / 44100);
			int16_t grain[512];
			double now = 0, output = 0;
			unsigned before = 0;
			float least = 1, most = 0;
			uint32_t random = 1;
			for (int i = 0; i < 60 * 300; i++, now += 735 / 44100.0 / speed)
			{
				random = random * 1664525u + 1013904223u;
				const double late = now + (random >> 16) / 65536.0 * (latency == 2 ? 0.002 : 0.008);
				for (; output < late; output += 256 / 48000.0)
				{
					audio::render(grain, 256);
					if (i > 600)
						least = std::min(least, audio::fill());
				}
				audio::push(frame.data(), 735);
				if (i > 600)
					most = std::max(most, audio::fill());
				else
					before = audio::underruns();
			}
			char what[80];
			snprintf(what, sizeof(what), "latency %d, game at %.1f %%, five minutes", latency, speed * 100);
			check(audio::underruns() == before && most < 0.95f, what, "%u dry, %.0f to %.0f ms kept",
					audio::underruns() - before, least * 200, most * 200);
		}
	options::frontend().audioLatency = 0;
	{
		const Sound in = tone(1000, 44100, 60);
		const auto start = std::chrono::steady_clock::now();
		through(in, 44100, false);
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 60;
		check(ms < 10, "a second of sound costs", "%.2f ms", ms);
	}
	printf(wrong ? "%d wrong\n" : "all right\n", wrong);
	return wrong != 0;
}
