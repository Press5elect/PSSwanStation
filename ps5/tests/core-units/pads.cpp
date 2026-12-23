// What a controller, a multitap and a memory card answer, byte for byte, as
// psx-spx has it: the multitap's access to all four, a DualShock's commands,
// a restart, and sectors that a card does not have.
//
// SPDX-FileCopyrightText: 2026 Press5elect
// SPDX-License-Identifier: GPL-3.0-or-later
#include "common/byte_stream.h"
#include "common/state_wrapper.h"
#include "core/analog_controller.h"
#include "core/digital_controller.h"
#include "core/host_interface.h"
#include "core/memory_card.h"
#include "core/multitap.h"
#include "core/pad.h"
#include "core/save_state_version.h"
#include "core/system.h"
#include "core/timing_event.h"
#include <cstdio>
#include <string>
#include <vector>

alignas(16) static char nobody[4096];
HostInterface* g_host_interface = reinterpret_cast<HostInterface*>(nobody);
void HostInterface::AddFormattedOSDMessage(float, const char*, ...) {}
TinyString HostInterface::TranslateString(const char*, const char* text, const char*, int) const { return text; }
namespace System {
TickCount g_ticks_per_second = 33868800;
void SetRunaheadReplayFlag() {}
} // namespace System
TimingEvent::TimingEvent(std::string name, TickCount period, TickCount interval, TimingEventCallback callback, void* param)
  : m_callback(callback), m_callback_param(param), m_downcount(interval), m_time_since_last_run(0), m_period(period),
    m_interval(interval), m_name(std::move(name))
{
}
TimingEvent::~TimingEvent() = default;
void TimingEvent::Schedule(TickCount) { m_active = true; }
void TimingEvent::Deactivate() { m_active = false; }
namespace TimingEvents {
uint32_t GetGlobalTickCounter() { return 0; }
std::unique_ptr<TimingEvent> CreateTimingEvent(std::string name, TickCount period, TickCount interval,
                                               TimingEventCallback callback, void* param, bool)
{
  return std::make_unique<TimingEvent>(std::move(name), period, interval, callback, param);
}
} // namespace TimingEvents

static int failures;
static void check(const char* what, const std::string& got, const std::string& want)
{
  const bool ok = got == want;
  std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    std::printf("        got  %s\n        want %s\n", got.c_str(), want.c_str());
  failures += !ok;
}

// The answers to these bytes; "." when the last was not acknowledged, and nothing after it.
template<typename T>
static std::string talk(T& device, const std::vector<uint8_t>& bytes)
{
  std::string text;
  device.ResetTransferState();
  for (uint8_t b : bytes)
  {
    uint8_t answer = 0xEE;
    const bool ack = device.Transfer(b, &answer);
    char hex[4];
    std::snprintf(hex, sizeof(hex), "%02X", answer);
    text += hex;
    if (!ack)
      return text + ".";
    text += ' ';
  }
  return text;
}

int main()
{
  {
    Multitap tap;
    tap.SetEnable(true, 0);
    auto a = std::make_unique<DigitalController>();
    auto b = std::make_unique<AnalogController>(1);
    auto c = std::make_unique<DigitalController>();
    DigitalController *pa = a.get(), *pc = c.get();
    b->SetButtonState(AnalogController::Button::Analog, true);
    g_pad.m_controllers[0] = std::move(a);
    g_pad.m_controllers[1] = std::move(b);
    g_pad.m_controllers[2] = std::move(c);
    const auto reset = [] { for (auto& pad : g_pad.m_controllers) if (pad) pad->ResetTransferState(); };
    // 01h 42h REQ, then what is sent in the four places.
    const auto access = [&](uint8_t request, uint8_t command) {
      std::vector<uint8_t> bytes = {0x01, 0x42, request};
      for (int i = 0; i < 32; i++)
        bytes.push_back(i % 8 ? 0 : command);
      reset();
      return talk(tap, bytes);
    };
    const std::string alone = "FF 41 5A FF FF.";
    pa->SetButtonState(DigitalController::Button::Cross, true);
    pc->SetButtonState(DigitalController::Button::Start, true);
    check("slot A alone", access(1, 0), "FF 41 5A FF BF.");
    check("then all four, as they are now", access(0, 0x42),
          "FF 80 5A 41 5A FF BF FF FF FF FF 73 5A FF FF 80 80 80 80 41 5A F7 FF FF FF FF FF FF FF FF FF FF FF FF FF.");
    pa->SetButtonState(DigitalController::Button::Cross, false);
    check("then slot A alone", access(1, 0), alone);
    pa->SetButtonState(DigitalController::Button::Up, true);
    pc->SetButtonState(DigitalController::Button::Start, false);
    const std::string all = "FF 80 5A 41 5A EF FF FF FF FF FF 73 5A FF FF 80 80 80 80 41 5A FF FF FF FF FF FF FF FF FF FF FF FF FF FF.";
    check("a button pressed since is in it", access(1, 0), all);
    check("asked for with every access, 00h in the places: garbage in turns", access(1, 0), "FF 80 5A 41.");
    check("and all four again", access(1, 0x42), "FF 80 5A 41.");
    check("with 42h in the places: all four each time", access(1, 0x42), all);
    check("each time", access(1, 0x42), all);
    reset();
    check("another slot, asked while all are due: that one", talk(tap, {0x03, 0x42, 0, 0, 0}), "FF 41 5A FF FF.");
    auto stream = ByteStream_CreateGrowableMemoryStream();
    {
      StateWrapper sw(stream.get(), StateWrapper::Mode::Write, SAVE_STATE_VERSION);
      tap.DoState(sw);
      stream->SeekAbsolute(0);
      StateWrapper old(stream.get(), StateWrapper::Mode::Read, 58);
      tap.m_transfer_buffer.fill(0xFF);
      tap.DoState(old);
    }
    access(1, 0);
    check("after a state of an older version", access(0, 0), all);
    for (auto& pad : g_pad.m_controllers)
      pad.reset();
    reset();
    check("no controller in slot A", talk(tap, {0x01, 0x42, 1}), "FF.");
  }
  {
    AnalogController pad(0);
    using Button = AnalogController::Button;
    pad.SetButtonState(Button::L3, true);
    pad.SetButtonState(Button::Start, true);
    check("digital: a pressed stick is not told", talk(pad, {0x01, 0x42, 0, 0, 0}), "FF 41 5A F7 FF.");
    const auto config = [&](bool on) { talk(pad, {0x01, 0x43, 0, static_cast<uint8_t>(on), 0, 0, 0, 0, 0}); };
    config(true);
    check("while it is configured, it is", talk(pad, {0x01, 0x42, 0, 0, 0, 0, 0, 0, 0}), "FF F3 5A F5 FF 80 80 80 80.");
    check("48h", talk(pad, {0x01, 0x48, 0, 1, 0, 0, 0, 0, 0}), "FF F3 5A 00 00 00 00 01 00.");
    check("48h, 2", talk(pad, {0x01, 0x48, 0, 2, 0, 0, 0, 0, 0}), "FF F3 5A 00 00 00 00 00 00.");
    for (uint8_t command : {0x40, 0x41, 0x49, 0x4A, 0x4B, 0x4E, 0x4F})
      check("a command without a use: zeros", talk(pad, {0x01, command, 0, 0, 0, 0, 0, 0, 0}), "FF F3 5A 00 00 00 00 00 00.");
    talk(pad, {0x01, 0x4D, 0, 0xFF, 0xFF, 0x01, 0xFF, 0x00, 0xFF});
    config(false);
    check("digital, a motor at the seventh byte: the answer is that long", talk(pad, {0x01, 0x42, 0, 0, 0, 0x90, 0, 1, 0}),
          "FF 43 5A F7 FF 00 00 00 00.");
    check("and the motors run", std::to_string(pad.m_motor_state[0]) + " " + std::to_string(pad.m_motor_state[1]), "144 255");
    config(true);
    talk(pad, {0x01, 0x4D, 0, 0x00, 0x01, 0xFF, 0xFF, 0xFF, 0xFF});
    config(false);
    check("motors at the usual bytes: as short as ever", talk(pad, {0x01, 0x42, 0, 0, 0}), "FF 41 5A F7 FF.");
    config(true);
    talk(pad, {0x01, 0x44, 0, 1, 3, 0, 0, 0, 0});
    config(false);
    pad.SetButtonState(Button::Analog, true);
    check("analog, locked by the game", talk(pad, {0x01, 0x42, 0, 0, 0, 0, 0, 0, 0}), "FF 73 5A F5 FF 80 80 80 80.");
    config(true);
    talk(pad, {0x01, 0x44, 0, 1, 0, 0, 0, 0, 0});
    config(false);
    pad.SetButtonState(Button::Analog, true);
    check("a lock byte of 0 unlocks", talk(pad, {0x01, 0x42, 0, 0, 0}).substr(0, 5), "FF 41");
    config(true);
    talk(pad, {0x01, 0x44, 0, 0, 3, 0, 0, 0, 0});
    pad.Reset();
    pad.SetButtonState(Button::Analog, true);
    check("a restart takes the lock away", talk(pad, {0x01, 0x42, 0, 0, 0, 0, 0, 0, 0}).substr(0, 5), "FF 73");
    pad.m_force_analog = true;
    pad.SetButtonState(Button::Cross, false);
    pad.m_analog_mode = true;
    pad.Reset();
    pad.SetButtonState(Button::Cross, false);
    check("\"always analog\" holds after a restart", talk(pad, {0x01, 0x42, 0, 0, 0, 0, 0, 0, 0}).substr(0, 5), "FF 73");
  }
  {
    MemoryCard card;
    card.Format();
    const auto before = card.m_data;
    const std::vector<uint8_t> id = {0x81, 0x53, 0, 0, 0, 0, 0, 0, 0, 0};
    check("a card's number", talk(card, id), "FF 08 5A 5D 5C 5D 04 00 00 80.");
    std::vector<uint8_t> read = {0x81, 0x52, 0, 0, 0x04, 0x00, 0, 0, 0, 0, 0, 0};
    check("a sector it does not have, read: confirmed as FFFFh, the end", talk(card, read), "FF 08 5A 5D 00 04 5C 5D FF FF.");
    std::vector<uint8_t> write = {0x81, 0x57, 0, 0, 0x04, 0x00};
    write.insert(write.end(), 128, 0x55);
    write.insert(write.end(), {0x04, 0, 0, 0});
    std::string answer = talk(card, write);
    check("written: refused", answer.substr(answer.size() - 9), "5C 5D FF.");
    check("and nothing was stored", card.m_data == before ? "same" : "changed", "same");
    read.assign({0x81, 0x52, 0, 0, 0x00, 0x3F});
    read.insert(read.end(), 140, 0);
    answer = talk(card, read);
    check("a sector it has: whole, and the last byte is the end", std::to_string(answer.size()) + answer.substr(answer.size() - 3), "42047.");
  }
  return failures != 0;
}
