// PSSwanStation - the processor on its own: rare code that the recompiler
// took another way than the interpreter, checked in both, with the blocks
// linked and not. See run.sh.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "common/log.h"
#include "core/bus.h"
#include "core/cpu_code_cache.h"
#include "core/cpu_core.h"
#include "core/cpu_core_private.h"
#include "core/pgxp.h"
#include "core/settings.h"
#include "core/system.h"
#include "core/timing_event.h"
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unistd.h>
#include <vector>

static int flushes, failures;
static uint32_t frame;

namespace Log {
void Writef(const char*, const char*, LogLevel, const char* format, ...) { flushes += strstr(format, "Out of code space") != nullptr; }
}
namespace System {
TickCount GetMaxSliceTicks() { return 1000000; }
uint32_t GetFrameNumber() { return frame; }
}

using namespace CPU;
enum Mode { Interpreter, Cached, Recompiler, Linked, Modes };
static const char* const names[] = {"interpreter", "cached interpreter", "recompiler", "recompiler, linked"};
static std::unique_ptr<TimingEvent> stop;

static void setup(Mode mode, bool pgxp = false)
{
	g_settings.cpu_execution_mode = mode == Interpreter ? CPUExecutionMode::Interpreter :
		mode == Cached ? CPUExecutionMode::CachedInterpreter : CPUExecutionMode::Recompiler;
	g_settings.cpu_recompiler_block_linking = mode == Linked;
	g_settings.cpu_recompiler_icache = g_settings.cpu_recompiler_memory_exceptions = false;
	g_settings.cpu_fastmem_mode = CPUFastmemMode::Disabled;
	g_settings.gpu_pgxp_enable = g_settings.gpu_pgxp_cpu = pgxp;
	if (pgxp) { PGXP::Initialize(); PGXP::Reset(); }
	memset(Bus::g_ram, 0, Bus::g_ram_size);
	CPU::Reset();
	CodeCache::Reinitialize();
}

static void run(Mode mode, int ticks)
{
	stop->Schedule(ticks);
	TimingEvents::UpdateCPUDowncount();
	mode == Interpreter ? CPU::Execute() : mode == Cached ? CodeCache::Execute() : CodeCache::ExecuteRecompiler();
}

static void put(uint32_t address, const std::vector<uint32_t>& words) { memcpy(Bus::g_ram + address, words.data(), words.size() * 4); }
static uint32_t imm(uint32_t op, uint32_t rs, uint32_t rt, uint32_t value) { return op << 26 | rs << 21 | rt << 16 | (value & 0xffff); }
static uint32_t jump(uint32_t to) { return 2u << 26 | (to >> 2 & 0x3ffffff); }
static uint32_t call(uint32_t to) { return 3u << 26 | (to >> 2 & 0x3ffffff); }
static uint32_t jr(uint32_t reg) { return reg << 21 | 8; }
enum : uint32_t { v0 = 2, v1 = 3, t0 = 8, t1 = 9, k0 = 26, sp = 29, ra = 31, lui = 15, addiu = 9, ori = 13, lw = 0x23, sw = 0x2b, syscall_ = 12 };

// Starts at an address, out of the reset vector.
static void from(Mode mode, uint32_t pc, int ticks)
{
	// The first word was fetched when the processor was reset.
	const uint32_t code[] = {0, imm(lui, 0, k0, pc >> 16), imm(ori, k0, k0, pc), jr(k0), 0};
	memcpy(Bus::g_bios, code, sizeof code);
	run(mode, ticks);
}

static void check(const char* what, Mode mode, bool good, uint32_t got)
{
	printf("  %s  %s (%s)", good ? "ok  " : "FAIL", what, names[mode]);
	if (!good) printf(": %08x", got);
	putchar('\n');
	fflush(stdout);
	failures += !good;
}

// Short blocks until the memory for code has been full several times.
static void fill(bool pgxp, bool divides)
{
	setup(Linked, pgxp);
	const uint32_t begin = 0x10000, end = 0x1f0000;
	uint32_t at = begin;
	while (at + 64 < end)
	{
		std::vector<uint32_t> block = divides ? std::vector<uint32_t>{0x00850018, 0x0085001a, jump(at + 16), 0x00001012} :
			std::vector<uint32_t>{imm(5, t0, 0, 1), imm(lw, sp, 4, 16)};
		put(at, block);
		at += uint32_t(block.size()) * 4;
	}
	put(at, {jump(0x80000000 | begin), 0});
	flushes = 0;
	// As a rule 12 are enough for the old allowance to fail.
	for (int pass = 0; pass < 400 && flushes < 16; pass++)
	{
		frame += 1000;
		g_state.regs.sp = 0x80008000;
		g_state.regs.pc = g_state.regs.npc = 0x80000000 | begin;
		run(Linked, 4000000);
		CodeCache::InvalidateAll();
		for (uint32_t a = begin; a < at; a += 4)
		{
			uint32_t word;
			memcpy(&word, Bus::g_ram + a, 4);
			if (word >> 26 == lw) word ^= 4;
			else if ((word & 0xfc00003f) == 0x12) word ^= 0x1000;
			memcpy(Bus::g_ram + a, &word, 4);
		}
	}
	check(divides ? "the code memory full, divisions" : pgxp ? "the code memory full, PGXP" : "the code memory full", Linked, flushes >= 16, uint32_t(flushes));
}

int main()
{
	std::set_terminate([] { puts("  FAIL  an exception nobody takes"); fflush(stdout); _exit(1); });
	std::signal(SIGALRM, [](int) { puts("  FAIL  no end"); fflush(stdout); _exit(1); });
	alarm(100);
	Bus::Initialize();
	CPU::Initialize();
	g_settings.cpu_execution_mode = CPUExecutionMode::Recompiler;
	CodeCache::Initialize();
	stop = TimingEvents::CreateTimingEvent("stop", 1, 1, [](void*, TickCount, TickCount) { CPU::ForceDispatcherExit(); }, nullptr, true);

	for (int m = 0; m < Modes; m++)
	{
		const Mode mode = Mode(m);
		const uint32_t here = 0x80001000;

		setup(mode);
		put(0x80, {imm(addiu, 0, v0, 7), jump(0x80000084), 0});
		put(0x1000, {jump(0x80002000), syscall_});
		put(0x2000, {imm(addiu, 0, v1, 9), jump(0x80002004), 0});
		// The exception vector is the BIOS's until the BIOS says otherwise.
		g_state.cop0_regs.sr.BEV = false;
		from(mode, here, 300);
		check("a syscall in a jump's delay slot is taken", mode, g_state.regs.v0 == 7 && g_state.regs.v1 != 9, g_state.regs.v0);

		setup(mode);
		put(0x1000, {imm(lui, 0, t0, 0x8000), imm(ori, t0, t0, 0x2000), imm(lui, 0, t1, 0x8000), imm(ori, t1, t1, 0x1000),
			jr(t0), imm(sw, t1, 0, 0), jump(0x80001018), 0});
		put(0x2000, {imm(addiu, 0, v0, 7), jump(0x80002004), 0});
		from(mode, here, 300);
		check("a jump whose delay slot writes to its own block arrives", mode, g_state.regs.v0 == 7, g_state.regs.pc);

		setup(mode);
		put(0x3000, {0x12345678});
		put(0x1000, {imm(lui, 0, t0, 0x8000), imm(lw, t0, ra, 0x3000), call(0x80002000), 0, 0});
		put(0x2000, {0x03e01025, jump(0x80002004), 0});
		from(mode, here, 300);
		check("a call right after a load of ra keeps its own return address", mode, g_state.regs.v0 == 0x80001010, g_state.regs.v0);

		setup(mode);
		put(0x1000, {jump(here), jump(here)});
		if (mode == Interpreter) from(mode, here, 300); else from(mode, here, 30000);
		check("jumps in each other's delay slots come to an end", mode, true, 0);

		setup(mode);
		put(0x80, {jump(0x80000080), 0});
		g_state.cop0_regs.sr.BEV = false;
		from(mode, 0xbf900000, 300);
		check("a jump to where nothing is: a bus error, with its address", mode,
			g_state.cop0_regs.EPC == 0xbf900000 && g_state.cop0_regs.cause.Excode == Exception::IBE, g_state.cop0_regs.EPC);

		// Blocks that end at a jump, with nothing to read behind it.
		setup(mode);
		put(0x1000, {0, jump(0x80f00000), jump(0x80002000), 0});
		put(0x2000, {jump(0x80002000), 0});
		put(0x80, {jump(0x80000080), 0});
		g_state.cop0_regs.sr.BEV = false;
		from(mode, here, 3000);
		check("a jump in the delay slot of one to where nothing is", mode, true, 0);
		setup(mode);
		put(0x1ffffc, {jump(0x80002000)});
		put(0x2000, {imm(addiu, 0, v0, 7), jump(0x80002004), 0});
		put(0x80, {jump(0x80000080), 0});
		g_state.cop0_regs.sr.BEV = false;
		from(mode, 0x807ffffc, 3000);
		check("a jump in memory's last word", mode, true, 0);
	}

	// The geometry engine works on while the processor reads; how long the read takes is part of the wait for it.
	for (const uint32_t from_where : {0x80003000u, 0x1f800010u, 0xa0003000u})
	{
		uint32_t turns[Modes] = {};
		for (int m = Cached; m < Modes; m++)
		{
			setup(Mode(m));
			g_state.cop0_regs.sr.CE2 = true;
			put(0x1000, {imm(lui, 0, t0, from_where >> 16), imm(ori, t0, t0, from_where),
				0x4a280030 /* RTPT */, imm(lw, t0, t1, 0), 0x480a7000 /* mfc2 t2, 14 */, imm(addiu, v0, v0, 1), jump(0x80001008), 0});
			from(Mode(m), 0x80001000, 30000);
			turns[m] = g_state.regs.v0;
			if (m > Cached)
			{
				char what[100];
				snprintf(what, sizeof what, "the geometry engine's time with a read of %08x: %u turns, %u", from_where, turns[Cached], turns[m]);
				check(what, Mode(m), turns[m] > 100 && turns[m] + 1 >= turns[Cached] && turns[m] <= turns[Cached] + 1, turns[m]);
			}
		}
	}

	setup(Cached);
	uint32_t word = 0;
	SafeWriteMemoryWord(0x80001002, 0x11223344);
	SafeReadMemoryWord(0x80001002, &word);
	check("a cheat's word at an address that is not a multiple of 4", Cached, word == 0x11223344, word);

	fill(false, false);
	fill(true, false);
	fill(false, true);
	fflush(stdout);
	_exit(failures != 0);
}
