// The memory card's file: a state loaded in the middle of a save, a long save,
// and a card whose file appears after the game has started. The emulator's
// memory_card.cpp, with a clock of this test's own.
//
//   card FOLDER
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "common/byte_stream.h"
#include "common/state_wrapper.h"
#include "core/host_interface.h"
#include "core/memory_card.h"
#include "core/save_state_version.h"
#include "core/system.h"
#include "core/timing_event.h"
#include <cstdio>
#include <string>
#include <vector>

// Only its messages are asked for, below, which use nothing of it.
alignas(16) static char nobody[4096];
HostInterface* g_host_interface = reinterpret_cast<HostInterface*>(nobody);
static std::string said;
void HostInterface::AddFormattedOSDMessage(float, const char* format, ...) { said = format; }
namespace System {
TickCount g_ticks_per_second = 33868800;
}
static uint32_t ticks;
static std::vector<TimingEvent*> events;
TimingEvent::TimingEvent(std::string name, TickCount period, TickCount interval, TimingEventCallback callback, void* param)
  : m_callback(callback), m_callback_param(param), m_downcount(interval), m_time_since_last_run(0), m_period(period),
    m_interval(interval), m_name(std::move(name))
{
  events.push_back(this);
}
TimingEvent::~TimingEvent()
{
  std::erase(events, this);
}
void TimingEvent::Schedule(TickCount in)
{
  m_active = true;
  m_downcount = in;
}
void TimingEvent::Deactivate()
{
  m_active = false;
}
namespace TimingEvents {
uint32_t GetGlobalTickCounter() { return ticks; }
std::unique_ptr<TimingEvent> CreateTimingEvent(std::string name, TickCount period, TickCount interval,
                                               TimingEventCallback callback, void* param, bool)
{
  return std::make_unique<TimingEvent>(std::move(name), period, interval, callback, param);
}
} // namespace TimingEvents

static void pass(double seconds)
{
  const TickCount step = System::g_ticks_per_second / 100;
  for (int i = 0; i < static_cast<int>(seconds * 100 + 0.5); i++)
  {
    ticks += step;
    for (TimingEvent* event : std::vector<TimingEvent*>(events))
      if (event->m_active && (event->m_downcount -= step) <= 0)
      {
        event->m_active = false;
        event->m_callback(event->m_callback_param, step, 0);
      }
  }
}

static void sector(MemoryCard& card, int at, uint8_t value)
{
  uint8_t answer;
  card.ResetTransferState();
  uint8_t sum = static_cast<uint8_t>(at >> 8) ^ static_cast<uint8_t>(at);
  for (uint8_t b : {0x81, 0x57, 0, 0, at >> 8, at & 0xff})
    card.Transfer(b, &answer);
  for (int i = 0; i < 128; i++, sum ^= value)
    card.Transfer(value, &answer);
  card.Transfer(sum, &answer);
  for (int i = 0; i < 3; i++)
    card.Transfer(0, &answer);
}

// Block 1, a sector every two frames, as games write it.
static void save(MemoryCard& card, uint8_t value, int sectors = 64)
{
  for (int i = 0; i < sectors; i++)
  {
    sector(card, 64 + i, value);
    pass(0.03);
  }
}

static int failures;
static void check(const std::string& path, const char* what, uint8_t value)
{
  std::vector<uint8_t> file(131072);
  std::FILE* f = std::fopen(path.c_str(), "rb");
  const bool read = f && std::fread(file.data(), 1, file.size(), f) == file.size();
  if (f)
    std::fclose(f);
  int is = 0;
  for (int i = 64; read && i < 128; i++)
    is += file[i * 128 + 5] == value;
  std::printf("  %s  %s: %d of 64 sectors\n", is == 64 ? "ok  " : "FAIL", what, is);
  failures += is != 64;
}

int main(int, char** argv)
{
  const std::string path = std::string(argv[1]) + "/card_1.mcd";
  const auto state = [](MemoryCard& card, ByteStream* stream, StateWrapper::Mode mode) {
    stream->SeekAbsolute(0);
    StateWrapper sw(stream, mode, SAVE_STATE_VERSION);
    card.DoState(sw);
  };
  {
    auto card = MemoryCard::Open(path);
    save(*card, 0x11);
    pass(6);
    check(path, "a save, six seconds later", 0x11);
    auto stream = ByteStream_CreateGrowableMemoryStream(nullptr, 200000);
    state(*card, stream.get(), StateWrapper::Mode::Write);
    save(*card, 0x22, 32);
    state(*card, stream.get(), StateWrapper::Mode::Read);
    check(path, "a state loaded in the middle of the next: the whole old save", 0x11);
    pass(6);
    check(path, "and six seconds later", 0x11);
    save(*card, 0x33);
    pass(1);
    state(*card, stream.get(), StateWrapper::Mode::Read);
    check(path, "a state loaded a second after a save: the save", 0x33);
  }
  {
    auto card = MemoryCard::Open(path);
    for (int round = 0; round < 4; round++)
      save(*card, 0x44, round == 3 ? 40 : 64);
    save(*card, 0x55, 45); // past the five seconds: the file is not written with half of it
    check(path, "in the middle of a long save: the whole old save", 0x33);
    save(*card, 0x55);
    pass(1);
    check(path, "and at its end the new one", 0x55);
  }
  {
    const std::string late = std::string(argv[1]) + "/late_1.mcd", there = std::string(argv[1]) + "/there_1.mcd";
    {
      auto card = MemoryCard::Open(there);
      save(*card, 0x66);
    }
    auto card = MemoryCard::Open(late);
    std::rename(there.c_str(), late.c_str());
    save(*card, 0x77);
    pass(6);
    check(late, "a card that appeared after the start is left as it was", 0x66);
    check(late + ".new", "and what is saved is beside it", 0x77);
    std::printf("  %s  the player is told\n", said.empty() ? "FAIL" : "ok  ");
    failures += said.empty();
  }
  return failures != 0;
}
