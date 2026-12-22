/*
	PSSwanStation - sound from one rate to another.

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later

	Between two samples of a recording the sound does not run in a straight
	line: drawn so, the high notes get quieter and mirror images of them are
	added. What it does is given by all samples around, each weighted by a
	sine over its distance (sin(pi x) / pi x), here under a Kaiser window over
	32 samples (more when the rate goes down, to take away what the lower one
	cannot carry). The weights are worked out once, for 256 places between two
	samples, and taken in a straight line from one place to the next.

	push() gives the next sample, at() the sound between the two in the middle
	of those kept: half of taps() samples behind the last one given. At a
	sample itself it is that sample exactly.
*/
#pragma once

#include <xmmintrin.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace fe
{

class Resampler
{
public:
	Resampler(int from, int to) { setRates(from, to); }

	void setRates(int from, int to)
	{
		if (from == rateFrom && to == rateTo)
			return;
		rateFrom = from;
		rateTo = to;
		// What part of its band is kept: all of it on the way up.
		const double band = std::clamp((double)to / (double)from, 1.0 / 16, 1.0);
		count = ((size_t)std::ceil(32 / band) + 7) / 8 * 8;
		weights.resize((Places + 1) * count);
		const double half = (double)count / 2, edge = bessel(Beta);
		for (size_t place = 0; place <= Places; place++)
		{
			float *row = &weights[place * count];
			double sum = 0;
			for (size_t i = 0; i < count; i++)
			{
				const double x = (double)i - (half - 1) - (double)place / Places, u = x / half;
				const double window = u * u < 1 ? bessel(Beta * std::sqrt(1 - u * u)) / edge : 0;
				const double y = 3.14159265358979323846 * x * band;
				const double weight = window * (std::fabs(y) < 1e-9 ? 1.0 : std::sin(y) / y);
				row[i] = (float)weight;
				sum += weight;
			}
			// A constant stays what it is.
			for (size_t i = 0; i < count; i++)
				row[i] = (float)(row[i] / sum);
		}
		reset();
	}

	void reset()
	{
		left.assign(count * 2, 0.f);
		right.assign(count * 2, 0.f);
		next = 0;
	}

	size_t taps() const { return count; }

	void push(int16_t l, int16_t r)
	{
		// Each kept twice, so that the last ones always lie in one piece.
		left[next] = left[next + count] = l;
		right[next] = right[next + count] = r;
		next = next + 1 == count ? 0 : next + 1;
	}

	// `phase`: 0 to 1, from the sample before the middle to the one after it.
	void at(double phase, int16_t& l, int16_t& r) const
	{
		const double place = phase * (double)Places;
		const size_t row = std::min((size_t)place, Places - 1);
		const __m128 part = _mm_set1_ps((float)(place - (double)row));
		const float *a = &weights[row * count], *b = a + count, *ls = &left[next], *rs = &right[next];
		__m128 suml = _mm_setzero_ps(), sumr = _mm_setzero_ps();
		for (size_t i = 0; i < count; i += 4)
		{
			const __m128 from = _mm_loadu_ps(a + i);
			const __m128 weight = _mm_add_ps(from, _mm_mul_ps(_mm_sub_ps(_mm_loadu_ps(b + i), from), part));
			suml = _mm_add_ps(suml, _mm_mul_ps(weight, _mm_loadu_ps(ls + i)));
			sumr = _mm_add_ps(sumr, _mm_mul_ps(weight, _mm_loadu_ps(rs + i)));
		}
		l = whole(suml);
		r = whole(sumr);
	}

private:
	static constexpr size_t Places = 256;
	static constexpr double Beta = 8.0;		// what is not wanted: 80 dB down

	static double bessel(double x)
	{
		double sum = 1, term = 1;
		for (int k = 1; k < 40; k++)
		{
			term *= (x / 2 / k) * (x / 2 / k);
			sum += term;
		}
		return sum;
	}

	static int16_t whole(__m128 sum)
	{
		alignas(16) float s[4];
		_mm_store_ps(s, sum);
		// Between two loud samples the sound can go over the top: cut there.
		return (int16_t)std::lrint(std::clamp(s[0] + s[1] + s[2] + s[3], -32768.f, 32767.f));
	}

	int rateFrom = 0, rateTo = 0;
	size_t count = 0, next = 0;
	std::vector<float> weights, left, right;
};

}
