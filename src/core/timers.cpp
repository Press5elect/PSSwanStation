#include "timers.h"
#include "common/state_wrapper.h"
#include "gpu.h"
#include "interrupt_controller.h"
#include "system.h"
#include <algorithm>
#include <limits>

Timers g_timers;

Timers::Timers() = default;

Timers::~Timers() = default;

void Timers::Initialize()
{
  m_sysclk_event = TimingEvents::CreateTimingEvent(
    "Timer SysClk Interrupt", 1, 1,
    [](void* param, TickCount ticks, TickCount ticks_late) { static_cast<Timers*>(param)->AddSysClkTicks(ticks); },
    this, false);
  Reset();
}

void Timers::Shutdown()
{
  m_sysclk_event.reset();
}

void Timers::Reset()
{
  for (CounterState& cs : m_states)
  {
    cs.mode.bits = 0;
    cs.mode.interrupt_request_n = true;
    cs.counter = 0;
    cs.target = 0;
    cs.gate = false;
    cs.external_counting_enabled = false;
    cs.counting_enabled = true;
    cs.irq_done = false;
    cs.held_ticks = 0;
  }

  m_syclk_ticks_carry = 0;
  m_sysclk_div_8_carry = 0;
  UpdateSysClkEvent();
}

bool Timers::DoState(StateWrapper& sw)
{
  for (CounterState& cs : m_states)
  {
    sw.Do(&cs.mode.bits);
    sw.Do(&cs.counter);
    sw.Do(&cs.target);
    sw.Do(&cs.gate);
    sw.Do(&cs.use_external_clock);
    sw.Do(&cs.external_counting_enabled);
    sw.Do(&cs.counting_enabled);
    sw.Do(&cs.irq_done);
    sw.DoEx(&cs.held_ticks, 58, static_cast<uint8_t>(0));
  }

  sw.Do(&m_syclk_ticks_carry);
  sw.Do(&m_sysclk_div_8_carry);

  if (sw.IsReading())
  {
    /* The counter and target registers are 16 bits wide. A rejected state must not leave values here
     * that the GPU's CRTC scheduling would read before the timers are loaded again. */
    bool valid = (m_syclk_ticks_carry >= 0 && m_sysclk_div_8_carry < 8);
    for (const CounterState& cs : m_states)
      valid = valid && cs.counter <= 0xFFFFu && cs.target <= 0xFFFFu && cs.held_ticks <= 1;
    if (!valid)
    {
      Reset();
      return false;
    }

    UpdateSysClkEvent();
  }

  return !sw.HasError();
}

void Timers::CPUClocksChanged()
{
  m_syclk_ticks_carry = 0;
  UpdateSysClkEvent();
}

void Timers::Settle()
{
  m_sysclk_event->InvokeEarly(true);
}

static ALWAYS_INLINE_RELEASE TickCount UnscaleTicksToOverclock(TickCount ticks, TickCount* remainder)
{
  const uint64_t num =
    (static_cast<uint32_t>(ticks) * static_cast<uint64_t>(g_settings.cpu_overclock_denominator)) + static_cast<uint32_t>(*remainder);
  const TickCount t = static_cast<uint32_t>(num / g_settings.cpu_overclock_numerator);
  *remainder = static_cast<uint32_t>(num % g_settings.cpu_overclock_numerator);
  return t;
}

void Timers::SetGate(uint32_t timer, bool state, TickCount ticks_late)
{
  CounterState& cs = m_states[timer];
  if (cs.gate == state)
    return;

  if (!cs.mode.sync_enable)
  {
    cs.gate = state;
    return;
  }

  // Every counter is brought up to now first, also when this one stands still: the time it stood is not to be counted
  // afterwards, and the other timers' interrupts are planned again below.
  m_sysclk_event->InvokeEarly();
  cs.gate = state;

  const bool counted = cs.counting_enabled;
  bool was_reset = false;
  if (state)
  {
    switch (cs.mode.sync_mode)
    {
      case SyncMode::ResetOnGate:
      case SyncMode::ResetAndRunOnGate:
        was_reset = true;
        break;

      case SyncMode::FreeRunOnGate:
        cs.mode.sync_enable = false;
        break;

      default:
        break;
    }
  }
  else if (cs.mode.sync_mode == SyncMode::ResetAndRunOnGate)
  {
    // Outside of the blanking it stands at 0, not at what it had reached (ps1-tests' "timers", from a console).
    was_reset = true;
  }

  UpdateCountingEnabled(cs);

  if (was_reset)
  {
    cs.counter = 0;
    cs.held_ticks = 0;
  }
  if (!cs.use_external_clock && ticks_late > 0)
  {
    // The system clock's ticks since the change belong to the time after it.
    TickCount remainder = 0;
    const TickCount late = g_settings.cpu_overclock_active ? UnscaleTicksToOverclock(ticks_late, &remainder) : ticks_late;
    if (cs.counting_enabled && (was_reset || !counted))
      AddTicks(timer, late);
    else if (!cs.counting_enabled && counted && !was_reset)
      cs.counter -= std::min<uint32_t>(cs.counter, static_cast<uint32_t>(late));
  }

  UpdateSysClkEvent();
}

// A counter runs from 0 to FFFFh, a turn of 65536 ticks, or from 0 to its target. On the system clock it stays where it
// is for one tick more after it was written, and at 0 after it was reset by its target (psx-spx, "Timers", Reset and
// Wrap), so that a turn takes the target and two ticks. The other clocks tick far slower than that: the counter is back
// at 0 long before their next tick, and a turn takes the target.
static constexpr uint32_t COUNTER_TURN = 0x10000;
static constexpr uint32_t COUNTER_MAX = 0xFFFF;
static constexpr TickCount NEVER = std::numeric_limits<TickCount>::max();

TickCount Timers::GetTicksUntilTarget(const CounterState& cs)
{
  uint32_t ticks;
  if (cs.counter < cs.target)
    ticks = cs.target - cs.counter;
  else if (cs.counter == cs.target && cs.mode.reset_at_target && cs.target > 0)
    ticks = cs.target + (cs.use_external_clock ? 0 : 2);
  else
    ticks = COUNTER_TURN - cs.counter + cs.target;

  return static_cast<TickCount>(ticks + cs.held_ticks);
}

TickCount Timers::GetTicksUntilOverflow(const CounterState& cs)
{
  if (cs.mode.reset_at_target && cs.target > 0 && cs.counter <= cs.target)
    return (cs.target == COUNTER_MAX) ? GetTicksUntilTarget(cs) : NEVER;

  const uint32_t ticks = (cs.counter < COUNTER_MAX) ? (COUNTER_MAX - cs.counter) : COUNTER_TURN;
  return static_cast<TickCount>(ticks + cs.held_ticks);
}

TickCount Timers::GetTicksUntilIRQ(uint32_t timer) const
{
  const CounterState& cs = m_states[timer];
  if (!cs.counting_enabled)
    return NEVER;

  TickCount ticks_until_irq = NEVER;
  if (cs.mode.irq_at_target)
    ticks_until_irq = GetTicksUntilTarget(cs);
  if (cs.mode.irq_on_overflow)
    ticks_until_irq = std::min(ticks_until_irq, GetTicksUntilOverflow(cs));

  return ticks_until_irq;
}

void Timers::AddTicks(uint32_t timer, TickCount count)
{
  CounterState& cs = m_states[timer];
  uint32_t ticks = static_cast<uint32_t>(count);
  const uint32_t held = std::min<uint32_t>(cs.held_ticks, ticks);
  cs.held_ticks -= static_cast<uint8_t>(held);
  ticks -= held;
  if (ticks == 0)
    return;

  const bool resets = (cs.mode.reset_at_target && cs.target > 0);
  bool reached_target = false;
  bool reached_overflow = false;

  if (resets && cs.counter > cs.target)
  {
    // Past the target already: on to the end first, the target counts from then on.
    const uint32_t ticks_to_wrap = COUNTER_TURN - cs.counter;
    reached_overflow = (cs.counter < COUNTER_MAX && ticks >= ticks_to_wrap - 1u);
    if (ticks < ticks_to_wrap)
    {
      cs.counter += ticks;
      ticks = 0;
    }
    else
    {
      cs.counter = 0;
      ticks -= ticks_to_wrap;
    }
  }

  if (ticks > 0)
  {
    const uint32_t old_counter = cs.counter;
    const uint32_t end = old_counter + ticks;
    if (!resets)
    {
      reached_target |= (old_counter < cs.target && end >= cs.target) || (end >= COUNTER_TURN + cs.target);
      reached_overflow |= (old_counter < COUNTER_MAX && end >= COUNTER_MAX) || (end >= COUNTER_TURN + COUNTER_MAX);
      cs.counter = end % COUNTER_TURN;
    }
    else
    {
      const uint32_t held_at_zero = cs.use_external_clock ? 0 : 2;
      reached_target = (old_counter < cs.target && end >= cs.target) || (end >= cs.target * 2 + held_at_zero);
      reached_overflow |= (reached_target && cs.target == COUNTER_MAX);
      if (cs.use_external_clock)
      {
        cs.counter = end % cs.target;
      }
      else if (end <= cs.target)
      {
        cs.counter = end;
      }
      else
      {
        // The turn's first two ticks are both 0.
        const uint32_t position = (end - cs.target - 1u) % (cs.target + 2u);
        cs.counter = (position > 0) ? (position - 1u) : 0;
        cs.held_ticks = (position == 0) ? 1 : 0;
      }
    }
  }

  RaiseIRQ(timer, reached_target, reached_overflow);
}

void Timers::CheckWrittenCounter(uint32_t timer)
{
  // Strictly speaking these checks should probably happen on the next tick.
  const CounterState& cs = m_states[timer];
  RaiseIRQ(timer, cs.counter == cs.target, cs.counter == COUNTER_MAX);
}

void Timers::RaiseIRQ(uint32_t timer, bool reached_target, bool reached_overflow)
{
  CounterState& cs = m_states[timer];
  const bool interrupt_request =
    (reached_target && cs.mode.irq_at_target) || (reached_overflow && cs.mode.irq_on_overflow);
  if (reached_target)
    cs.mode.reached_target = true;
  if (reached_overflow)
    cs.mode.reached_overflow = true;

  if (interrupt_request)
  {
    if (!cs.mode.irq_pulse_n)
    {
      // this is actually low for a few cycles
      cs.mode.interrupt_request_n = false;
      UpdateIRQ(timer);
      cs.mode.interrupt_request_n = true;
    }
    else if (cs.mode.irq_repeat || !cs.irq_done)
    {
      // In one-shot mode it stays low after the first (ps1-tests' "timer-dump", from a console).
      cs.mode.interrupt_request_n ^= true;
      UpdateIRQ(timer);
    }
  }
}

void Timers::AddSysClkTicks(TickCount sysclk_ticks)
{
  sysclk_ticks = g_settings.cpu_overclock_active ? UnscaleTicksToOverclock(sysclk_ticks, &m_syclk_ticks_carry) : sysclk_ticks;

  if (!m_states[0].external_counting_enabled && m_states[0].counting_enabled)
    AddTicks(0, sysclk_ticks);
  if (!m_states[1].external_counting_enabled && m_states[1].counting_enabled)
    AddTicks(1, sysclk_ticks);
  if (m_states[2].external_counting_enabled)
  {
    TickCount sysclk_div_8_ticks = (sysclk_ticks + m_sysclk_div_8_carry) / 8;
    m_sysclk_div_8_carry = (sysclk_ticks + m_sysclk_div_8_carry) % 8;
    AddTicks(2, sysclk_div_8_ticks);
  }
  else if (m_states[2].counting_enabled)
  {
    AddTicks(2, sysclk_ticks);
  }

  UpdateSysClkEvent();
}

uint32_t Timers::ReadRegister(uint32_t offset)
{
  const uint32_t timer_index = (offset >> 4) & uint32_t(0x03);
  const uint32_t port_offset = offset & uint32_t(0x0F);
  if (timer_index >= 3)
    return UINT32_C(0xFFFFFFFF);

  CounterState& cs = m_states[timer_index];

  switch (port_offset)
  {
    case 0x00:
    {
      if (timer_index < 2 && (cs.external_counting_enabled || cs.mode.sync_enable))
      {
        // timers 0/1 depend on the GPU
        if (timer_index == 0 || cs.mode.sync_enable || g_gpu->IsCRTCScanlinePending())
          g_gpu->SynchronizeCRTC();
      }

      m_sysclk_event->InvokeEarly();

      return cs.counter;
    }

    case 0x04:
    {
      if (timer_index < 2 && (cs.external_counting_enabled || cs.mode.sync_enable))
      {
        // timers 0/1 depend on the GPU
        if (timer_index == 0 || cs.mode.sync_enable || g_gpu->IsCRTCScanlinePending())
          g_gpu->SynchronizeCRTC();
      }

      m_sysclk_event->InvokeEarly();

      const uint32_t bits = cs.mode.bits;
      cs.mode.reached_overflow = false;
      cs.mode.reached_target = false;
      return bits;
    }

    case 0x08:
      return cs.target;

    default:
      break;
  }
  return UINT32_C(0xFFFFFFFF);
}

void Timers::WriteRegister(uint32_t offset, uint32_t value)
{
  const uint32_t timer_index = (offset >> 4) & uint32_t(0x03);
  const uint32_t port_offset = offset & uint32_t(0x0F);
  if (timer_index >= 3)
    return;

  CounterState& cs = m_states[timer_index];

  // Timers 0/1 depend on the GPU. One that is only now given its clock must not count what has passed before.
  const bool depends_on_gpu =
    (timer_index < 2 && (cs.external_counting_enabled || cs.mode.sync_enable || port_offset == 0x04));
  if (depends_on_gpu)
    g_gpu->SynchronizeCRTC();

  m_sysclk_event->InvokeEarly();

  switch (port_offset)
  {
    case 0x00:
    {
      cs.counter = value & uint32_t(0xFFFF);
      cs.held_ticks = cs.use_external_clock ? 0 : 1;
      CheckWrittenCounter(timer_index);
      if (timer_index == 2 || !cs.external_counting_enabled)
        UpdateSysClkEvent();
    }
    break;

    case 0x04:
    {
      static constexpr uint32_t WRITE_MASK = 0b1110001111111111;

      cs.mode.bits = (value & WRITE_MASK) | (cs.mode.bits & ~WRITE_MASK);
      if (timer_index == 0)
        cs.gate = g_gpu->IsInHBlank(); // only followed while it matters
      if (timer_index < 2 && cs.mode.sync_enable && cs.mode.sync_mode == SyncMode::FreeRunOnGate && cs.gate)
        cs.mode.sync_enable = false; // what it waits for is there already
      cs.use_external_clock = (cs.mode.clock_source & (timer_index == 2 ? 2 : 1)) != 0;
      cs.counter = 0;
      cs.held_ticks = cs.use_external_clock ? 0 : 1;
      cs.irq_done = false;
      cs.mode.interrupt_request_n = true; // set by every write of the mode (psx-spx, "Timers")

      UpdateCountingEnabled(cs);
      CheckWrittenCounter(timer_index);
      UpdateIRQ(timer_index);
      UpdateSysClkEvent();
    }
    break;

    case 0x08:
    {
      cs.target = value & uint32_t(0xFFFF);
      CheckWrittenCounter(timer_index);
      if (timer_index == 2 || !cs.external_counting_enabled)
        UpdateSysClkEvent();
    }
    break;

    default:
      break;
  }

  // When the GPU looks at them next hangs on what was written.
  if (depends_on_gpu)
    g_gpu->UpdateCRTCTickEvent();
}

void Timers::UpdateCountingEnabled(CounterState& cs)
{
  if (cs.mode.sync_enable && &cs == &m_states[2])
  {
    // Timer 2 has no blanking to wait for: modes 0 and 3 stop it, 1 and 2 let it run.
    cs.counting_enabled =
      (cs.mode.sync_mode == SyncMode::ResetOnGate || cs.mode.sync_mode == SyncMode::ResetAndRunOnGate);
  }
  else if (cs.mode.sync_enable)
  {
    switch (cs.mode.sync_mode)
    {
      case SyncMode::PauseOnGate:
        cs.counting_enabled = !cs.gate;
        break;

      case SyncMode::ResetOnGate:
        cs.counting_enabled = true;
        break;

      case SyncMode::ResetAndRunOnGate:
      case SyncMode::FreeRunOnGate:
        cs.counting_enabled = cs.gate;
        break;
    }
  }
  else
    cs.counting_enabled = true;

  cs.external_counting_enabled = cs.use_external_clock && cs.counting_enabled;
}

void Timers::UpdateIRQ(uint32_t index)
{
  CounterState& cs = m_states[index];
  if (cs.mode.interrupt_request_n || (!cs.mode.irq_repeat && cs.irq_done))
    return;

  cs.irq_done = true;
  g_interrupt_controller.InterruptRequest(
    static_cast<InterruptController::IRQ>(static_cast<uint32_t>(InterruptController::IRQ::TMR0) + index));
}

TickCount Timers::GetTicksUntilNextInterrupt() const
{
  TickCount min_ticks = System::GetMaxSliceTicks();
  for (uint32_t i = 0; i < NUM_TIMERS; i++)
  {
    const CounterState& cs = m_states[i];
    if (!cs.counting_enabled || (i < 2 && cs.external_counting_enabled))
      continue;

    TickCount ticks = GetTicksUntilIRQ(i);
    if (ticks != NEVER && cs.external_counting_enabled) // sysclk/8 for timer 2
      ticks = ticks * 8 - static_cast<TickCount>(m_sysclk_div_8_carry);

    min_ticks = std::min(min_ticks, ticks);
  }

  return System::ScaleTicksToOverclock(std::max<TickCount>(1, min_ticks));
}

void Timers::UpdateSysClkEvent()
{
  m_sysclk_event->Schedule(GetTicksUntilNextInterrupt());
}
