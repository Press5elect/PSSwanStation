// The memory card's file: states loaded and run-ahead going back around a
// save, rewinding through one, a long save, and a card whose file appears after the game has started. The emulator's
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
#include <csignal>
#include <sys/resource.h>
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
  // (With the time, and the flush when it is pending in both, as TimingEvents::DoState has them.)
  const auto state = [](MemoryCard& card, ByteStream* stream, StateWrapper::Mode mode, bool run_ahead = false) {
    stream->SeekAbsolute(0);
    StateWrapper sw(stream, mode, SAVE_STATE_VERSION);
    sw.SetMemoryState(run_ahead);
    card.DoState(sw);
    bool active = card.m_save_event->m_active;
    TickCount left = card.m_save_event->m_downcount;
    sw.Do(&ticks);
    sw.Do(&active);
    sw.Do(&left);
    if (active && card.m_save_event->m_active)
      card.m_save_event->m_downcount = left;
  };
  const auto stream_for_state = [] { return ByteStream_CreateGrowableMemoryStream(nullptr, 200000); };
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
    // Run-ahead goes back over the end of a save when a button is pressed: the save still reaches the file.
    auto card = MemoryCard::Open(path);
    auto before = stream_for_state();
    save(*card, 0x81);
    pass(0.03);
    state(*card, before.get(), StateWrapper::Mode::Write, true);
    pass(0.05);
    state(*card, before.get(), StateWrapper::Mode::Read, true);
    pass(6);
    check(path, "run-ahead goes back just after a save: the save, in time", 0x81);
    // And with a stick that never rests: every frame goes back two.
    save(*card, 0x82);
    for (int i = 0; i < 360; i++)
    {
      state(*card, before.get(), StateWrapper::Mode::Write, true);
      pass(0.05);
      state(*card, before.get(), StateWrapper::Mode::Read, true);
      pass(0.02);
    }
    check(path, "and with a stick that never rests", 0x82);
  }
  {
    // Rewinding through a save that the file has: it goes through half-written cards.
    auto card = MemoryCard::Open(path);
    std::vector<std::unique_ptr<GrowableMemoryByteStream>> tape;
    for (int i = 0; i < 64; i++)
    {
      sector(*card, 64 + i, 0x91);
      pass(0.03);
      if (i % 8 == 0)
      {
        tape.push_back(stream_for_state());
        state(*card, tape.back().get(), StateWrapper::Mode::Write);
      }
    }
    pass(6);
    check(path, "a save to rewind through", 0x91);
    for (; !tape.empty(); tape.pop_back())
    {
      state(*card, tape.back().get(), StateWrapper::Mode::Read);
      pass(0.02);
    }
    check(path, "after rewinding to its start: the whole save", 0x91);
    pass(10);
    check(path, "and ten seconds later", 0x91);
    save(*card, 0x92);
    pass(6);
    check(path, "the game saves again from there", 0x92);
  }
  {
    // A state whose card differs from the file, closed without a save; then with one that changes nothing.
    auto old = stream_for_state();
    {
      auto card = MemoryCard::Open(path);
      state(*card, old.get(), StateWrapper::Mode::Write);
      save(*card, 0xA1);
      pass(1);
    }
    {
      auto card = MemoryCard::Open(path);
      state(*card, old.get(), StateWrapper::Mode::Read);
      pass(8);
    }
    check(path, "an old state loaded and closed: the file keeps its save", 0xA1);
    auto card = MemoryCard::Open(path);
    state(*card, old.get(), StateWrapper::Mode::Read);
    save(*card, 0x92);
    pass(6);
    check(path, "the game saves in it what its card had: the file has it", 0x92);
    // A state made and loaded in the half second after a save.
    save(*card, 0xB1);
    pass(0.05);
    state(*card, old.get(), StateWrapper::Mode::Write);
    pass(0.05);
    state(*card, old.get(), StateWrapper::Mode::Read);
    pass(7);
    check(path, "a state made and loaded right after a save: the save", 0xB1);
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
  {
    // The player's own load of an old state: the card stays as it is, and the game finds it taken out and put in again.
    const std::string own = std::string(argv[1]) + "/own_1.mcd";
    auto card = MemoryCard::Open(own);
    auto old = stream_for_state();
    save(*card, 0xC1);
    pass(6);
    state(*card, old.get(), StateWrapper::Mode::Write);
    save(*card, 0xC2);
    pass(6);
    const auto tell = [](const char* what, bool ok) {
      std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
      failures += !ok;
    };
    uint8_t answer = 0;
    MemoryCard::SetKeptWhenLoading(true);
    state(*card, old.get(), StateWrapper::Mode::Read);
    MemoryCard::SetKeptWhenLoading(false);
    tell("an old state the player loads: the card keeps the newer save", card->GetData()[64 * 128 + 5] == 0xC2);
    tell("the slot is empty at first", !card->Transfer(0x81, &answer));
    pass(0.5);
    tell("and half a second later", !card->Transfer(0x81, &answer));
    pass(0.6);
    tell("then a card is there", card->Transfer(0x81, &answer));
    tell("a new one, by its flag", card->Transfer(0x52, &answer) && (answer & 8) != 0);
    card->ResetTransferState();
    for (int i = 0; i < 2; i++)
      sector(*card, 64 + i, 0xC2);
    pass(6);
    check(own, "the game saves: the file has the newer save still", 0xC2);
    state(*card, old.get(), StateWrapper::Mode::Write);
    MemoryCard::SetKeptWhenLoading(true);
    state(*card, old.get(), StateWrapper::Mode::Read);
    MemoryCard::SetKeptWhenLoading(false);
    tell("a state with the same card: it stays in its slot", card->Transfer(0x81, &answer));
    card->ResetTransferState();

    // A drive with no room for the new file.
    std::signal(SIGXFSZ, SIG_IGN);
    rlimit before{}, small{};
    getrlimit(RLIMIT_FSIZE, &before);
    small = before;
    small.rlim_cur = 60000;
    setrlimit(RLIMIT_FSIZE, &small);
    save(*card, 0xC3);
    pass(6);
    setrlimit(RLIMIT_FSIZE, &before);
    check(own, "a full drive: the file keeps the save it had", 0xC2);
    save(*card, 0xC4);
    pass(6);
    check(own, "and takes the next one when there is room", 0xC4);
  }
  return failures != 0;
}
