#include "mdec.h"
#include "mdec_deblock.h"
#include "common/state_wrapper.h"
#include "cpu_core.h"
#include "dma.h"
#include "gpu_types.h"
#include "interrupt_controller.h"
#include "system.h"
#include "texture_replacements.h"

#include <cstring>
MDEC g_mdec;

MDEC::MDEC() = default;

MDEC::~MDEC() = default;

void MDEC::Initialize()
{
  m_block_copy_out_event = TimingEvents::CreateTimingEvent(
    "MDEC Block Copy Out", 1, 1,
    [](void* param, TickCount ticks, TickCount ticks_late) { static_cast<MDEC*>(param)->CopyOutBlock(); }, this, false);
  m_total_blocks_decoded = 0;
  Reset();
}

void MDEC::Shutdown()
{
  m_block_copy_out_event.reset();
}

void MDEC::Reset()
{
  m_block_copy_out_event->Deactivate();
  MDECDeblock::Reset();
  SoftReset();
}

bool MDEC::DoState(StateWrapper& sw)
{
  sw.Do(&m_status.bits);
  sw.Do(&m_enable_dma_in);
  sw.Do(&m_enable_dma_out);
  sw.Do(&m_data_in_fifo);
  sw.Do(&m_data_out_fifo);
  sw.Do(&m_state);
  sw.Do(&m_remaining_halfwords);
  sw.Do(&m_iq_uv);
  sw.Do(&m_iq_y);
  sw.Do(&m_scale_table);
  sw.Do(&m_blocks);
  sw.Do(&m_current_block);
  sw.Do(&m_current_coefficient);
  sw.Do(&m_current_q_scale);
  sw.Do(&m_block_rgb);

  bool block_copy_out_pending = HasPendingBlockCopyOut();
  sw.Do(&block_copy_out_pending);
  if (sw.IsReading())
  {
    /* A block write-out is only ever in progress with its copy-out scheduled. */
    const bool valid_state =
      m_state <= State::NoCommand && (m_state == State::WritingMacroblock) == block_copy_out_pending &&
      (m_state != State::SetIqTable || m_remaining_halfwords == 32 || m_remaining_halfwords == 64) &&
      (m_state != State::SetScaleTable || m_remaining_halfwords == 64);
    if (!valid_state)
    {
      SoftReset();
      return false;
    }

    m_block_copy_out_event->SetState(block_copy_out_pending);
  }

  return !sw.HasError();
}

uint32_t MDEC::ReadRegister(uint32_t offset)
{
  switch (offset)
  {
    case 0:
      return ReadDataRegister();

    case 4:
      return m_status.bits;

    default:
      break;
  }
  return UINT32_C(0xFFFFFFFF);
}

void MDEC::WriteRegister(uint32_t offset, uint32_t value)
{
  switch (offset)
  {
    case 0:
    {
      WriteCommandRegister(value);
      return;
    }

    case 4:
    {
      const ControlRegister cr{value};
      if (cr.reset)
        SoftReset();

      m_enable_dma_in = cr.enable_dma_in;
      m_enable_dma_out = cr.enable_dma_out;
      Execute();
      return;
    }

    default:
      break;
  }
}

void MDEC::DMARead(uint32_t* words, uint32_t word_count)
{
  const uint32_t words_to_read = std::min(word_count, m_data_out_fifo.GetSize());
  if (words_to_read > 0)
  {
    m_data_out_fifo.PopRange(words, words_to_read);
    words += words_to_read;
    word_count -= words_to_read;
  }

  if (m_data_out_fifo.IsEmpty() || m_status.data_output_depth <= DataOutputDepth_8Bit)
    Execute();
}

void MDEC::DMAWrite(const uint32_t* words, uint32_t word_count)
{
  const uint32_t halfwords_to_write = std::min(word_count * 2, m_data_in_fifo.GetSpace() & ~uint32_t(1));
  m_data_in_fifo.PushRange(reinterpret_cast<const uint16_t*>(words), halfwords_to_write);
  Execute();
}

bool MDEC::HasPendingBlockCopyOut() const
{
  return m_block_copy_out_event->IsActive();
}

void MDEC::SoftReset()
{
  m_status.bits = 0;
  m_enable_dma_in = false;
  m_enable_dma_out = false;
  m_data_in_fifo.Clear();
  m_data_out_fifo.Clear();
  m_state = State::Idle;
  m_remaining_halfwords = 2; // shown as 0 (80040000h); "none" (FFFFh) is only after a command
  m_current_block = 0;
  m_current_coefficient = 64;
  m_current_q_scale = 0;
  m_block_copy_out_event->Deactivate();
  UpdateStatus();
}

void MDEC::ResetDecoder()
{
  m_current_block = 0;
  m_current_coefficient = 64;
  m_current_q_scale = 0;
}

void MDEC::UpdateStatus()
{
  m_status.data_out_fifo_empty = m_data_out_fifo.IsEmpty();
  m_status.data_in_fifo_full = m_data_in_fifo.IsFull();

  m_status.command_busy = (m_state != State::Idle);
  m_status.parameter_words_remaining = static_cast<uint16_t>((m_remaining_halfwords / 2) - 1);
  m_status.current_block = (m_current_block + 4) % NUM_BLOCKS;

  // we always want data in if it's enabled
  const bool data_in_request = m_enable_dma_in && m_data_in_fifo.GetSpace() >= (32 * 2);
  m_status.data_in_request = data_in_request;
  g_dma.SetRequest(DMA::Channel::MDECin, data_in_request);

  // we only want to send data out if we have some in the fifo. A block of 4 or
  // 8 bits is smaller than the 32 words a DMA block should have (psx-spx): then
  // when there are that many, or no more will come.
  const bool data_out_ready = (m_status.data_output_depth <= DataOutputDepth_8Bit &&
                               (m_state == State::DecodingMacroblock || m_state == State::WritingMacroblock)) ?
                                (m_data_out_fifo.GetSize() >= MONO_WORDS_WAITED_FOR) :
                                !m_data_out_fifo.IsEmpty();
  const bool data_out_request = m_enable_dma_out && data_out_ready;
  m_status.data_out_request = data_out_request;
  g_dma.SetRequest(DMA::Channel::MDECout, data_out_request);
}

uint32_t MDEC::ReadDataRegister()
{
  if (m_data_out_fifo.IsEmpty())
  {
    // Stall the CPU until we're done processing.
    if (!HasPendingBlockCopyOut())
      return UINT32_C(0xFFFFFFFF);
    CPU::AddPendingTicks(m_block_copy_out_event->GetTicksUntilNextExecution());

    /* The copy-out event only runs with the next events; run it now so there is data to pop. */
    m_block_copy_out_event->InvokeEarly(true);
    if (m_data_out_fifo.IsEmpty())
      return UINT32_C(0xFFFFFFFF);
  }

  const uint32_t value = m_data_out_fifo.Pop();
  if (m_data_out_fifo.IsEmpty())
    Execute();
  else
    UpdateStatus();

  return value;
}

void MDEC::WriteCommandRegister(uint32_t value)
{
  /* Writes to a full data-in FIFO are dropped. */
  if (m_data_in_fifo.GetSpace() < 2)
    return;

  m_data_in_fifo.Push(static_cast<uint16_t>(value));
  m_data_in_fifo.Push(static_cast<uint16_t>(value >> 16));

  Execute();
}

void MDEC::Execute()
{
  for (;;)
  {
    switch (m_state)
    {
      case State::Idle:
      {
        if (m_data_in_fifo.GetSize() < 2)
          goto finished;

        // first word
        const CommandWord cw{static_cast<uint32_t>(m_data_in_fifo.Peek(0)) | (static_cast<uint32_t>(m_data_in_fifo.Peek(1)) << 16)};
        m_status.data_output_depth = cw.data_output_depth;
        m_status.data_output_signed = cw.data_output_signed;
        m_status.data_output_bit15 = cw.data_output_bit15;
        m_data_in_fifo.Remove(2);
        m_data_out_fifo.Clear();

        uint32_t num_words;
        State new_state;
        switch (cw.command)
        {
          case Command::DecodeMacroblock:
            num_words = static_cast<uint32_t>(cw.parameter_word_count.GetValue());
            new_state = State::DecodingMacroblock;
            break;

          case Command::SetIqTab:
            num_words = 16 + (((cw.bits & 1) != 0) ? 16 : 0);
            new_state = State::SetIqTable;
            break;

          case Command::SetScale:
            num_words = 32;
            new_state = State::SetScaleTable;
            break;

          default:
            // Commands 0 and 4 to 7 do nothing and take no parameters, whatever the count says (psx-spx).
            num_words = 0;
            new_state = State::NoCommand;
            break;
        }

        m_remaining_halfwords = num_words * 2;
        m_state = new_state;
        UpdateStatus();
        continue;
      }

      case State::DecodingMacroblock:
      {
        // we should be writing out now
        if (HandleDecodeMacroblockCommand())
          goto finished;

        if (m_remaining_halfwords == 0 && m_current_block != NUM_BLOCKS)
        {
          // expecting data, but nothing more will be coming. bail out
          ResetDecoder();
          m_state = State::Idle;
          continue;
        }

        goto finished;
      }

      case State::WritingMacroblock:
      {
        // this gets executed via the event, so if we get here, wait.
        goto finished;
      }

      case State::SetIqTable:
      {
        if (m_data_in_fifo.GetSize() < m_remaining_halfwords)
          goto finished;

        HandleSetQuantTableCommand();
        m_state = State::Idle;
        UpdateStatus();
        continue;
      }

      case State::SetScaleTable:
      {
        if (m_data_in_fifo.GetSize() < m_remaining_halfwords)
          goto finished;

        HandleSetScaleCommand();
        m_state = State::Idle;
        UpdateStatus();
        continue;
      }

      case State::NoCommand:
      {
        // can potentially have a large amount of halfwords, so eat them as we go
        const uint32_t words_to_consume = std::min(m_remaining_halfwords, m_data_in_fifo.GetSize());
        m_data_in_fifo.Remove(words_to_consume);
        m_remaining_halfwords -= words_to_consume;
        if (m_remaining_halfwords != 0)
          goto finished;

        m_state = State::Idle;
        UpdateStatus();
        continue;
      }

      default:
        return;
    }
  }

finished:
  // if we get here, it's because the FIFO is now empty
  UpdateStatus();
}

bool MDEC::UseOldRoutines()
{
  // The older arithmetic is further from the console's. Texture packs may
  // hold pictures named by what it gave, so the setting is asked only while
  // such a pack is in use.
  return g_settings.use_old_mdec_routines && g_texture_replacements.HasVRAMWriteReplacements();
}

bool MDEC::HandleDecodeMacroblockCommand()
{
#ifdef SWANSTATION_STANDALONE
  m_decoded_blocks++;
#endif
  if (m_status.data_output_depth <= DataOutputDepth_8Bit)
    return DecodeMonoMacroblock();
  else
    return DecodeColoredMacroblock();
}

bool MDEC::DecodeMonoMacroblock()
{
  // Blocks are gathered up to a DMA block.
  const uint32_t block_words = (m_status.data_output_depth == DataOutputDepth_4Bit) ? 8 : 16;
  if (m_data_out_fifo.GetSize() + block_words > MONO_WORDS_WAITED_FOR)
    return false;

  if (UseOldRoutines())
  {
    if (!DecodeRLE_Old(m_blocks[0].data(), m_iq_y.data()))
      return false;

    IDCT_Old(m_blocks[0].data());
  }
  else
  {
    if (!DecodeRLE_New(m_blocks[0].data(), m_iq_y.data()))
      return false;

    IDCT_New(m_blocks[0].data());
  }

  ResetDecoder();
  m_state = State::WritingMacroblock;

  YUVToMono(m_blocks[0]);
  m_last_colored = false;

  ScheduleBlockCopyOut(TICKS_PER_BLOCK);

  m_total_blocks_decoded++;
  return true;
}

bool MDEC::DecodeColoredMacroblock()
{
  if (UseOldRoutines())
  {
    for (; m_current_block < NUM_BLOCKS; m_current_block++)
    {
      if (!DecodeRLE_Old(m_blocks[m_current_block].data(), (m_current_block >= 2) ? m_iq_y.data() : m_iq_uv.data()))
        return false;

      if (m_current_block == 0)
        m_mb_qscale_max = 0;
      m_mb_qscale_max = std::max<uint8_t>(m_mb_qscale_max, static_cast<uint8_t>(m_current_q_scale & 0x3F));
      IDCT_Old(m_blocks[m_current_block].data());
    }

    if (!m_data_out_fifo.IsEmpty())
      return false;

    // done decoding
    ResetDecoder();
    m_state = State::WritingMacroblock;

    YUVToRGB_Old(0, 0, m_blocks[0], m_blocks[1], m_blocks[2]);
    YUVToRGB_Old(8, 0, m_blocks[0], m_blocks[1], m_blocks[3]);
    YUVToRGB_Old(0, 8, m_blocks[0], m_blocks[1], m_blocks[4]);
    YUVToRGB_Old(8, 8, m_blocks[0], m_blocks[1], m_blocks[5]);
  }
  else
  {
    for (; m_current_block < NUM_BLOCKS; m_current_block++)
    {
      if (!DecodeRLE_New(m_blocks[m_current_block].data(), (m_current_block >= 2) ? m_iq_y.data() : m_iq_uv.data()))
        return false;

      if (m_current_block == 0)
        m_mb_qscale_max = 0;
      m_mb_qscale_max = std::max<uint8_t>(m_mb_qscale_max, static_cast<uint8_t>(m_current_q_scale & 0x3F));
      IDCT_New(m_blocks[m_current_block].data());
    }

    if (!m_data_out_fifo.IsEmpty())
      return false;

    // done decoding
    ResetDecoder();
    m_state = State::WritingMacroblock;

    YUVToRGB_New(0, 0, m_blocks[0], m_blocks[1], m_blocks[2]);
    YUVToRGB_New(8, 0, m_blocks[0], m_blocks[1], m_blocks[3]);
    YUVToRGB_New(0, 8, m_blocks[0], m_blocks[1], m_blocks[4]);
    YUVToRGB_New(8, 8, m_blocks[0], m_blocks[1], m_blocks[5]);
  }

  m_total_blocks_decoded += 4;
  m_last_colored = true;

  ScheduleBlockCopyOut(TICKS_PER_BLOCK * 6);
  return true;
}

void MDEC::ScheduleBlockCopyOut(TickCount ticks)
{
  m_block_copy_out_event->SetIntervalAndSchedule(ticks);
}

void MDEC::CopyOutBlock()
{
  m_block_copy_out_event->Deactivate();

  switch (m_status.data_output_depth)
  {
    case DataOutputDepth_4Bit:
    {
      // Rounded to 4 bits, as the console does.
      const uint32_t flip = m_status.data_output_signed ? 0 : 0x80;
      const uint32_t* in_ptr = m_block_rgb.data();
      for (uint32_t i = 0; i < (64 / 8); i++)
      {
        uint32_t value = 0;
        for (uint32_t shift = 0; shift < 32; shift += 4)
        {
          const int32_t sample = static_cast<int8_t>(*(in_ptr++) ^ flip);
          value |= static_cast<uint32_t>((std::min((sample + 8) >> 4, 7) ^ static_cast<int32_t>(flip >> 4)) & 0xF) << shift;
        }
        m_data_out_fifo.Push(value);
      }
    }
    break;

    case DataOutputDepth_8Bit:
    {
      const uint32_t* in_ptr = m_block_rgb.data();
      for (uint32_t i = 0; i < (64 / 4); i++)
      {
        uint32_t value = *in_ptr++;
        value |= *in_ptr++ << 8;
        value |= *in_ptr++ << 16;
        value |= *in_ptr++ << 24;
        m_data_out_fifo.Push(value);
      }
    }
    break;

    case DataOutputDepth_24Bit:
    {
      // pack tightly
      uint32_t index = 0;
      uint32_t state = 0;
      uint32_t rgb = 0;
      while (index < m_block_rgb.size())
      {
        switch (state)
        {
          case 0:
            rgb = m_block_rgb[index++]; // RGB-
            state = 1;
            break;
          case 1:
            rgb |= (m_block_rgb[index] & 0xFF) << 24; // RGBR
            m_data_out_fifo.Push(rgb);
            rgb = m_block_rgb[index] >> 8; // GB--
            index++;
            state = 2;
            break;
          case 2:
            rgb |= m_block_rgb[index] << 16; // GBRG
            m_data_out_fifo.Push(rgb);
            rgb = m_block_rgb[index] >> 16; // B---
            index++;
            state = 3;
            break;
          case 3:
            rgb |= m_block_rgb[index] << 8; // BRGB
            m_data_out_fifo.Push(rgb);
            index++;
            state = 0;
            break;
        }
      }
      break;
    }

    case DataOutputDepth_15Bit:
    {
      if (!UseOldRoutines())
      {
        const uint32_t a = static_cast<uint32_t>(m_status.data_output_bit15.GetValue()) << 15;
        for (uint32_t i = 0; i < static_cast<uint32_t>(m_block_rgb.size());)
        {
#define E8TO5(color) (std::min<uint32_t>((((color) + 4) >> 3), 0x1F))
          uint32_t color = m_block_rgb[i++];
          uint32_t r = E8TO5(color & 0xFFu);
          uint32_t g = E8TO5((color >> 8) & 0xFFu);
          uint32_t b = E8TO5((color >> 16) & 0xFFu);
          const uint32_t color15a = r | (g << 5) | (b << 10) | a;

          color = m_block_rgb[i++];
          r = E8TO5(color & 0xFFu);
          g = E8TO5((color >> 8) & 0xFFu);
          b = E8TO5((color >> 16) & 0xFFu);
          const uint32_t color15b = r | (g << 5) | (b << 10) | a;
#undef E8TO5

          m_data_out_fifo.Push(color15a | (color15b << 16));
        }
      }
      else
      {
        // 'a' is the value of the data_output_bit15 status flag pre-shifted
        // to bit 15 of a uint16_t (so it's either 0x0000 or 0x8000). It
        // should be OR-combined into color15a/b directly to land in bit 15
        // of the 15bpp pixel. The previous '(a << 15)' shifted it a second
        // time, by 15 more bits, which on a uint16_t lvalue truncates the
        // mask bit to zero. That silently lost the PS1's per-pixel
        // semi-transparency / draw-mask flag for every 15bpp MDEC pixel
        // written through the Old path, breaking games that rely on the
        // mask bit being preserved through the MDEC->VRAM path - most
        // visibly Oddworld: Abe's Oddysee / Exoddus, whose backgrounds
        // composite with character sprites via the mask bit and present
        // as garbled high-contrast noise / mis-blended sprites when it
        // gets cleared (issue #127).
        const uint16_t a = static_cast<uint16_t>(m_status.data_output_bit15.GetValue()) << 15;
        for (uint32_t i = 0; i < static_cast<uint32_t>(m_block_rgb.size());)
        {
          uint32_t color = m_block_rgb[i++];
          uint16_t r = static_cast<uint16_t>((color >> 3) & 0x1Fu);
          uint16_t g = static_cast<uint16_t>((color >> 11) & 0x1Fu);
          uint16_t b = static_cast<uint16_t>((color >> 19) & 0x1Fu);
          const uint16_t color15a = static_cast<uint16_t>(r | (g << 5) | (b << 10)) | a;

          color = m_block_rgb[i++];
          r = static_cast<uint16_t>((color >> 3) & 0x1Fu);
          g = static_cast<uint16_t>((color >> 11) & 0x1Fu);
          b = static_cast<uint16_t>((color >> 19) & 0x1Fu);
          const uint16_t color15b = static_cast<uint16_t>(r | (g << 5) | (b << 10)) | a;

          m_data_out_fifo.Push(static_cast<uint32_t>(color15a) | (static_cast<uint32_t>(color15b) << 16));
        }
      }
    }
    break;

    default:
      break;
  }

  // MDEC deblocking: remember this colour macroblock's output, as it is, to
  // know it again when the game copies it to video memory.
  if (MDECDeblock::IsEnabled() && m_last_colored &&
      (m_status.data_output_depth == DataOutputDepth_15Bit || m_status.data_output_depth == DataOutputDepth_24Bit))
  {
    const bool depth24 = m_status.data_output_depth == DataOutputDepth_24Bit;
    const uint32_t count = depth24 ? 192u : 128u;
    if (m_data_out_fifo.GetSize() == count)
    {
      uint32_t words[192];
      for (uint32_t i = 0; i < count; i++)
        words[i] = m_data_out_fifo.Peek(i);
      MDECDeblock::NoteMacroblock(words, count, depth24, m_mb_qscale_max);
    }
  }

  // if we've copied out all blocks, command is complete
  m_state = (m_remaining_halfwords == 0) ? State::Idle : State::DecodingMacroblock;
  Execute();
}

bool MDEC::DecodeRLE_Old(int16_t* blk, const uint8_t* qt)
{
  // constexpr eliminates the C++11 thread-safe-static-init guard.
  // DecodeRLE_Old runs per macroblock during MDEC video decode (FMV
  // playback path).
  static constexpr uint8_t zagzig[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,
                                               12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
                                               35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
                                               58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
  
  if (m_current_coefficient == 64)
  {
    std::fill_n(blk, 64, int16_t(0));

    // skip padding at start
    uint16_t n;
    for (;;)
    {
      if (m_data_in_fifo.IsEmpty() || m_remaining_halfwords == 0)
        return false;

      n = m_data_in_fifo.Pop();
      m_remaining_halfwords--;

      if (n == 0xFE00)
        continue;
      else
        break;
    }

    m_current_coefficient = 0;
    m_current_q_scale = (n >> 10) & 0x3F;
    int32_t val =
      (static_cast<int32_t>(static_cast<uint32_t>(n & 0x3FF) << 22) >> 22) * static_cast<int32_t>(qt[m_current_coefficient]);

    if (m_current_q_scale == 0)
      val = (static_cast<int32_t>(static_cast<uint32_t>(n & 0x3FF) << 22) >> 22) * 2;

    val = std::clamp(val, -0x400, 0x3FF);
    if (m_current_q_scale > 0)
      blk[zagzig[m_current_coefficient]] = static_cast<int16_t>(val);
    else
      blk[m_current_coefficient] = static_cast<int16_t>(val);
  }

  while (!m_data_in_fifo.IsEmpty() && m_remaining_halfwords > 0)
  {
    uint16_t n = m_data_in_fifo.Pop();
    m_remaining_halfwords--;

    m_current_coefficient += ((n >> 10) & 0x3F) + 1;
    if (m_current_coefficient < 64)
    {
      int32_t val = ((static_cast<int32_t>(static_cast<uint32_t>(n & 0x3FF) << 22) >> 22) *
                   static_cast<int32_t>(qt[m_current_coefficient]) * static_cast<int32_t>(m_current_q_scale) +
                 4) /
                8;

      if (m_current_q_scale == 0)
        val = (static_cast<int32_t>(static_cast<uint32_t>(n & 0x3FF) << 22) >> 22) * 2;

      val = std::clamp(val, -0x400, 0x3FF);
      if (m_current_q_scale > 0)
        blk[zagzig[m_current_coefficient]] = static_cast<int16_t>(val);
      else
        blk[m_current_coefficient] = static_cast<int16_t>(val);
    }

    if (m_current_coefficient >= 63)
    {
      m_current_coefficient = 64;
      return true;
    }
  }

  return false;
}

void MDEC::IDCT_Old(int16_t* blk)
{
  int64_t temp_buffer[64];
  for (uint32_t x = 0; x < 8; x++)
  {
    for (uint32_t y = 0; y < 8; y++)
    {
      int64_t sum = 0;
      for (uint32_t u = 0; u < 8; u++)
        sum += int32_t(blk[u * 8 + x]) * int32_t(m_scale_table[u * 8 + y]);
      temp_buffer[x + y * 8] = sum;
    }
  }
  for (uint32_t x = 0; x < 8; x++)
  {
    for (uint32_t y = 0; y < 8; y++)
    {
      int64_t sum = 0;
      for (uint32_t u = 0; u < 8; u++)
        sum += int64_t(temp_buffer[u + y * 8]) * int32_t(m_scale_table[u * 8 + x]);

      blk[x + y * 8] =
        static_cast<int16_t>(std::clamp<int32_t>((static_cast<int32_t>(static_cast<uint32_t>((sum >> 32) + ((sum >> 31) & 1)) << 23) >> 23), -128, 127));
    }
  }
}

void MDEC::YUVToRGB_Old(uint32_t xx, uint32_t yy, const std::array<int16_t, 64>& Crblk, const std::array<int16_t, 64>& Cbblk,
                      const std::array<int16_t, 64>& Yblk)
{
  // The PSX MDEC is fixed-point integer hardware - the console has no FPU. The
  // previous implementation evaluated the BT.601 YUV->RGB matrix in float
  // (1.402f * Cr, etc.). That is a determinism hazard: those products can be
  // computed with x87 80-bit intermediates, SSE single precision, or an FMA
  // contraction depending on compiler/target/flags, so identical YUV could
  // decode to different RGB across builds and break frame-hash determinism
  // (netplay, runahead, rewind) for any title that drives the MDEC.
  //
  // The same coefficients are reproduced here in Q14 (16384-scale) fixed point.
  // Truncation toward zero (signed integer division, NOT an arithmetic shift -
  // a shift floors and diverges badly on negative chroma) matches the old
  // static_cast<int16_t>(float) rounding direction. Brute-forced over the
  // entire IDCT-clamped input domain (Cr, Cb, Y each in [-128,127], both addval
  // modes, 33554432 pixels): byte-identical RGB for 33538952 of them; the
  // remaining 0.046% differ by at most 1 LSB on a single channel - and those
  // boundary pixels were already build-dependent under the float path. This is
  // now fully deterministic.
  static constexpr int32_t COEF_CR_TO_R = 22970;   //  1.402
  static constexpr int32_t COEF_CB_TO_B = 29032;   //  1.772
  static constexpr int32_t COEF_CB_TO_G = -5631;   // -0.3437
  static constexpr int32_t COEF_CR_TO_G = -11703;  // -0.7143
  static constexpr int32_t COEF_ONE = 16384;       // Q14 scale (1 << 14)

  const int16_t addval = m_status.data_output_signed ? 0 : 0x80;
  for (uint32_t y = 0; y < 8; y++)
  {
    for (uint32_t x = 0; x < 8; x++)
    {
      const int32_t Cr = Crblk[((x + xx) / 2) + ((y + yy) / 2) * 8];
      const int32_t Cb = Cbblk[((x + xx) / 2) + ((y + yy) / 2) * 8];

      const int32_t Rc = (COEF_CR_TO_R * Cr) / COEF_ONE;
      const int32_t Bc = (COEF_CB_TO_B * Cb) / COEF_ONE;
      const int32_t Gc = ((COEF_CB_TO_G * Cb) + (COEF_CR_TO_G * Cr)) / COEF_ONE;

      const int32_t Y = Yblk[x + y * 8];
      const int16_t R = static_cast<int16_t>(std::clamp(Y + Rc, -128, 127)) + addval;
      const int16_t G = static_cast<int16_t>(std::clamp(Y + Gc, -128, 127)) + addval;
      const int16_t B = static_cast<int16_t>(std::clamp(Y + Bc, -128, 127)) + addval;

      m_block_rgb[(x + xx) + ((y + yy) * 16)] = static_cast<uint32_t>(static_cast<uint16_t>(R)) |
                                                (static_cast<uint32_t>(static_cast<uint16_t>(G)) << 8) |
                                                (static_cast<uint32_t>(static_cast<uint16_t>(B)) << 16);
    }
  }
}

// The arithmetic of the next two functions gives the console's pixels to the
// bit but for one value in about 1500, which is off by one (checked with a
// public test program's console recordings: single blocks and whole frames). A coefficient has half steps and is made odd, towards
// zero, as MPEG-1 does; it is kept with 4 bits of fraction.
ALWAYS_INLINE static int32_t DequantizeCoefficient(int32_t half_steps)
{
  if (half_steps != 0 && (half_steps & 1) == 0)
    half_steps += (half_steps < 0) ? 1 : -1;
  return half_steps * 8;
}

bool MDEC::DecodeRLE_New(int16_t* blk, const uint8_t* qt)
{
  // Swapped to row-major so we can vectorize the IDCT.
  static constexpr uint8_t zigzag[64] ={0,  8,  1,  2,  9,  16, 24, 17, 10, 3,  4,  11, 18, 25, 32, 40,
                                   33, 26, 19, 12, 5,  6,  13, 20, 27, 34, 41, 48, 56, 49, 42, 35,
                                   28, 21, 14, 7,  15, 22, 29, 36, 43, 50, 57, 58, 51, 44, 37, 30,
                                   23, 31, 38, 45, 52, 59, 60, 53, 46, 39, 47, 54, 61, 62, 55, 63};

  if (m_current_coefficient == 64)
  {
    std::fill_n(blk, 64, int16_t(0));

    // skip padding at start
    uint16_t n;
    for (;;)
    {
      if (m_data_in_fifo.IsEmpty() || m_remaining_halfwords == 0)
        return false;

      n = m_data_in_fifo.Pop();
      m_remaining_halfwords--;

      if (n == 0xFE00)
        continue;
      else
        break;
    }

    m_current_coefficient = 0;
    m_current_q_scale = n >> 10;

    const int32_t val = (static_cast<int32_t>(static_cast<uint32_t>(n) << 22) >> 22);
    const int32_t coeff = (m_current_q_scale == 0) ? (val * 32) : DequantizeCoefficient(val * qt[0] * 2);
    blk[zigzag[0]] = static_cast<int16_t>(std::clamp(coeff, -0x4000, 0x3FFF));
  }

  while (!m_data_in_fifo.IsEmpty() && m_remaining_halfwords > 0)
  {
    uint16_t n = m_data_in_fifo.Pop();
    m_remaining_halfwords--;

    m_current_coefficient += ((n >> 10) + 1);
    if (m_current_coefficient < 64)
    {
      const int32_t val = (static_cast<int32_t>(static_cast<uint32_t>(n) << 22) >> 22);
      const int32_t scq = static_cast<int32_t>(m_current_q_scale * qt[m_current_coefficient]);
      const int32_t coeff = (scq == 0) ? (val * 32) : DequantizeCoefficient((val * scq) >> 2);
      blk[zigzag[m_current_coefficient]] = static_cast<int16_t>(std::clamp(coeff, -0x4000, 0x3FFF));
    }

    if (m_current_coefficient >= 63)
    {
      m_current_coefficient = 64;
      return true;
    }
  }

  return false;
}

void MDEC::IDCT_New(int16_t* blk)
{
  // Only the upper 13 bits of the scale table are used (psx-spx). Every product
  // loses its low bits before it is added; the first pass drops its fraction,
  // the second rounds.
  int32_t scale[64];
  for (uint32_t i = 0; i < 64; i++)
    scale[i] = m_scale_table[i] >> 3;

  int32_t temp[64];
  for (uint32_t x = 0; x < 8; x++)
  {
    int32_t sums[8] = {};
    for (uint32_t z = 0; z < 8; z++)
    {
      const int32_t value = blk[x * 8 + z];
      for (uint32_t y = 0; y < 8; y++)
        sums[y] += (value * scale[z * 8 + y]) >> 10;
    }
    for (uint32_t y = 0; y < 8; y++)
      temp[y * 8 + x] = sums[y] >> 4;
  }
  for (uint32_t x = 0; x < 8; x++)
  {
    int32_t sums[8] = {};
    for (uint32_t z = 0; z < 8; z++)
    {
      const int32_t value = temp[x * 8 + z];
      for (uint32_t y = 0; y < 8; y++)
        sums[y] += (value * scale[z * 8 + y]) >> 8;
    }
    for (uint32_t y = 0; y < 8; y++)
    {
      const int32_t value = (sums[y] + 0x80) >> 8;
      blk[x * 8 + y] = static_cast<int16_t>(std::clamp((static_cast<int32_t>(static_cast<uint32_t>(value) << 23) >> 23), -128, 127));
    }
  }
}

void MDEC::YUVToRGB_New(uint32_t xx, uint32_t yy, const std::array<int16_t, 64>& Crblk, const std::array<int16_t, 64>& Cbblk,
                        const std::array<int16_t, 64>& Yblk)
{
  // Rounded once, from the full precision to the 8 or 5 bits that leave (the
  // console's 15-bit frames show it: 8 bits rounded again give other ties).
  const bool to_5_bits = (m_status.data_output_depth == DataOutputDepth_15Bit);
  const int32_t addval = m_status.data_output_signed ? 0 : 0x80;
  const auto convert = [to_5_bits, addval](int32_t value) -> uint32_t {
    value = static_cast<int32_t>(static_cast<uint32_t>(value) << 15) >> 15; // 9 bits and 8 of fraction
    value = to_5_bits ? (std::clamp((value + 0x400) >> 11, -16, 15) * 8) : std::clamp((value + 0x80) >> 8, -128, 127);
    return static_cast<uint32_t>(value + addval) & 0xFFu;
  };
  for (uint32_t y = 0; y < 8; y++)
  {
    for (uint32_t x = 0; x < 8; x++)
    {
      const int32_t Cr = Crblk[((x + xx) / 2) + ((y + yy) / 2) * 8];
      const int32_t Cb = Cbblk[((x + xx) / 2) + ((y + yy) / 2) * 8];
      const int32_t Y = Yblk[x + y * 8] * 256;

      // BT.601 YUV->RGB coefficients, rounding of green from Mednafen.
      m_block_rgb[(x + xx) + ((y + yy) * 16)] =
        convert(Y + (359 * Cr)) | (convert(Y + ((-88 * Cb) & ~0x1F) + ((-183 * Cr) & ~0x07)) << 8) |
        (convert(Y + (454 * Cb)) << 16);
    }
  }
}

void MDEC::YUVToMono(const std::array<int16_t, 64>& Yblk)
{
  const int32_t addval = m_status.data_output_signed ? 0 : 0x80;
  for (uint32_t i = 0; i < 64; i++)
    m_block_rgb[i] = static_cast<uint32_t>(std::clamp((static_cast<int32_t>(static_cast<uint32_t>(Yblk[i]) << 23) >> 23), -128, 127) + addval) & 0xFFu;
}

void MDEC::HandleSetQuantTableCommand()
{
  // TODO: Remove extra copies..
  std::array<uint16_t, 32> packed_data;
  m_data_in_fifo.PopRange(packed_data.data(), static_cast<uint32_t>(packed_data.size()));
  m_remaining_halfwords -= 32;
  std::memcpy(m_iq_y.data(), packed_data.data(), m_iq_y.size());

  if (m_remaining_halfwords > 0)
  {
    m_data_in_fifo.PopRange(packed_data.data(), static_cast<uint32_t>(packed_data.size()));
    std::memcpy(m_iq_uv.data(), packed_data.data(), m_iq_uv.size());
  }
  m_remaining_halfwords = 0;
}

void MDEC::HandleSetScaleCommand()
{
  // TODO: Remove extra copies..
  std::array<uint16_t, 64> packed_data;
  m_data_in_fifo.PopRange(packed_data.data(), static_cast<uint32_t>(packed_data.size()));
  m_remaining_halfwords = 0;
  std::memcpy(m_scale_table.data(), packed_data.data(), m_scale_table.size() * sizeof(int16_t));
}
