// PSSwanStation - rewind (src/rewind.cpp), on a PC: every state kept comes back
// whole and in turn, each with the achievements' progress of its moment.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/fe.h"

#include <cstdio>
#include <cstdlib>

using Bytes = std::vector<uint8_t>;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

int main()
{
	namespace rw = fe::rewind;
	Bytes got, progress;
	CHECK(!rw::takeProgress(progress));
	std::vector<Bytes> states, progresses;
	Bytes state(300000);
	srand(7);
	for (int i = 0; i < 40; i++)
	{
		for (int n = 0; n < 500; n++)
			state[(size_t)rand() % state.size()] = (uint8_t)rand();
		states.push_back(state);
		progresses.push_back(Bytes((size_t)(i % 5) * 10, (uint8_t)i));
	}
	rw::configure(64u << 20);
	const auto keep = [&] { for (size_t i = 0; i < states.size(); i++) rw::push(states[i], progresses[i]); };
	keep();
	CHECK(rw::count() == states.size());
	for (size_t i = states.size(); i-- > 0;)
	{
		CHECK(rw::pop(got) && got == states[i]);
		CHECK(rw::takeProgress(progress) && progress == progresses[i]);
		CHECK(!rw::takeProgress(progress));		// once
	}
	CHECK(!rw::pop(got) && rw::count() == 0);
	// Forgotten with the states.
	keep();
	CHECK(rw::pop(got));
	rw::clear();
	CHECK(!rw::takeProgress(progress) && rw::count() == 0 && rw::bytes() == 0);
	// A small budget: the newest stay, and the size counted stays right.
	rw::configure(400000);
	keep();
	const size_t kept = rw::count();
	CHECK(kept > 1 && kept < states.size() && rw::bytes() <= 400000);
	for (size_t i = 0; i < kept; i++)
	{
		CHECK(rw::pop(got) && got == states[states.size() - 1 - i]);
		CHECK(rw::takeProgress(progress) && progress == progresses[states.size() - 1 - i]);
	}
	CHECK(rw::count() == 0 && rw::bytes() == 0);
	printf("all passed\n");
}
