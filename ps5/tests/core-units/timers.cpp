// Two things of the console's timers (psx-spx, "Timers"): a write of the mode
// sets the interrupt line high again, and timer 2's sync modes 0 and 3 stop it
// where 1 and 2 let it run. The emulator's timers.cpp.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/interrupt_controller.h"
#include "core/system.h"
#include "core/timers.h"
#include "core/timing_event.h"
#include <cstdio>

namespace System {
TickCount GetMaxSliceTicks() { return 1000000; }
} // namespace System
static int interrupts;
void InterruptController::InterruptRequest(IRQ) { interrupts++; }
InterruptController::InterruptController() = default;
InterruptController::~InterruptController() = default;
InterruptController g_interrupt_controller;
// Read by nothing the test reaches.
alignas(16) char no_settings[sizeof(Settings)] asm("g_settings");
TimingEvent::TimingEvent(std::string name, TickCount period, TickCount interval, TimingEventCallback callback, void* param)
  : m_callback(callback), m_callback_param(param), m_downcount(interval), m_time_since_last_run(0), m_period(period),
    m_interval(interval), m_name(std::move(name))
{
}
TimingEvent::~TimingEvent() = default;
void TimingEvent::InvokeEarly(bool) {}
void TimingEvent::Schedule(TickCount) {}
void TimingEvent::Deactivate() {}

int main()
{
  int failures = 0;
  const auto check = [&](const char* what, bool ok) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
  };
  Timers& t = g_timers;
  t.m_sysclk_event = std::make_unique<TimingEvent>("", 1, 1, nullptr, nullptr);
  for (int mode = 0; mode < 4; mode++)
  {
    t.WriteRegister(0x24, 1 | (mode << 1));
    t.AddSysClkTicks(1000);
    const bool ran = (t.m_states[2].counter != 0);
    char what[64];
    std::snprintf(what, sizeof(what), "timer 2, sync mode %d: %s", mode, ran ? "counts" : "stands still");
    check(what, ran == (mode == 1 || mode == 2));
  }
  // One interrupt, toggled, at the target: each arming gives one, at the target.
  t.WriteRegister(0x28, 100);
  for (int arming = 1; arming <= 3; arming++)
  {
    interrupts = 0;
    t.WriteRegister(0x24, 0x0090);
    const int at_once = interrupts;
    t.AddSysClkTicks(150);
    check("an arming gives nothing at once and one interrupt at its target", at_once == 0 && interrupts == 1);
  }
  // In one-shot mode with the toggled signal, the line goes low once and stays (ps1-tests' "timer-dump").
  t.WriteRegister(0x24, 0x0098);
  interrupts = 0;
  t.AddSysClkTicks(500);
  check("one-shot, toggled: one interrupt in several turns, and the line stays low",
        interrupts == 1 && (t.m_states[2].mode.bits & 0x400) == 0);
  return failures != 0;
}
