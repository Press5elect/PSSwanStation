#include "memory_card.h"
#include "common/byte_stream.h"
#include "common/file_system.h"
#include "common/log.h"
#include "common/state_wrapper.h"
#include "common/string_util.h"
#include "host_interface.h"
#include "system.h"
#include <cstdio>
#include <file/file_path.h>
Log_SetChannel(MemoryCard);

MemoryCard::MemoryCard()
{
  m_FLAG.no_write_yet = true;

  m_save_event = TimingEvents::CreateTimingEvent(
    "Memory Card Host Flush", GetSaveDelayInTicks(), GetSaveDelayInTicks(),
    [](void* param, TickCount ticks, TickCount ticks_late) { static_cast<MemoryCard*>(param)->SaveWhenWritten(); },
    this, false);
}

MemoryCard::~MemoryCard()
{
  SaveIfChanged(false);
}

std::string MemoryCard::SanitizeGameTitleForFileName(const std::string_view& name)
{
  std::string ret(name);

  const uint32_t len = static_cast<uint32_t>(ret.length());
  for (uint32_t i = 0; i < len; i++)
  {
    if (ret[i] == '\\' || ret[i] == '/' || ret[i] == '?' || ret[i] == '*')
      ret[i] = '_';
  }

  return ret;
}

TickCount MemoryCard::GetSaveDelayInTicks()
{
  return System::g_ticks_per_second * SAVE_DELAY_IN_SECONDS;
}

void MemoryCard::Reset()
{
  ResetTransferState();
  SaveIfChanged(true);
  m_FLAG.no_write_yet = true;
}

// The last byte a card answers a write with.
static constexpr uint8_t WRITE_GOOD = 0x47;
static constexpr uint8_t WRITE_BAD_CHECKSUM = 0x4E;

static bool s_kept_when_loading = false;

void MemoryCard::SetKeptWhenLoading(bool kept)
{
  s_kept_when_loading = kept;
}

bool MemoryCard::DoState(StateWrapper& sw)
{
  // Run-ahead goes back a few frames and runs them again: what is to be written then, and when, is the state's.
  const bool rolls_back = sw.IsReading() && sw.IsMemoryState();
  if (sw.IsReading() && !rolls_back && m_changed)
  {
    // In the middle of a save the card is half the old one and half the new: the file keeps the whole one it has.
    if (IsBeingWritten())
      Log_InfoPrintf("A state is loaded while the memory card is being written: the file stays as it was");
    else
      SaveIfChanged(true);
    if (m_changed)
      m_unwritten = std::make_unique<MemoryCardImage::DataArray>(m_data);
  }

  // An old state must not bring its old card back: the game's next save would put that in the file, and every save made
  // since would be gone.
  std::unique_ptr<MemoryCardImage::DataArray> kept;
  const bool kept_changed = m_changed, kept_from_state = m_from_state;
  if (sw.IsReading() && !rolls_back)
  {
    m_put_in_again = m_out_of_slot = false;
    if (s_kept_when_loading && !m_filename.empty())
      kept = std::make_unique<MemoryCardImage::DataArray>(m_data);
  }

  sw.Do(&m_state);
  sw.Do(&m_FLAG.bits);
  sw.Do(&m_address);
  sw.Do(&m_sector_offset);
  sw.Do(&m_checksum);
  sw.Do(&m_last_byte);
  sw.Do(&m_data);
  sw.Do(&m_changed);

  // Up to version 57 the answer to a write was not kept: it was always the good one.
  if (sw.IsReading() && sw.GetVersion() < 58 &&
      (m_state == State::WriteACK1 || m_state == State::WriteACK2 || m_state == State::WriteEnd))
  {
    m_checksum = WRITE_GOOD;
  }

  if (sw.IsReading())
  {
    if (kept && *kept != m_data)
    {
      m_data = *kept;
      m_changed = kept_changed;
      m_from_state = kept_from_state;
      m_unwritten.reset();
      ResetTransferState();
      m_put_in_again = true;
    }
    else if (!rolls_back)
    {
      // A state's card is not written to the file for being loaded: it can be half a save (rewinding goes through
      // those), or an old one. It is written when the game saves; or when it is what was to be written before.
      m_from_state = true;
      m_changed = m_unwritten && *m_unwritten == m_data;
    }
    // (TimingEvents::DoState gives the event the state's time, when it was pending there.)
    m_save_event->Deactivate();
    if (m_changed)
      QueueFileSave();
  }

  if (sw.IsReading() && ((!HasSector() && (m_state == State::ReadData || m_state == State::ReadChecksum)) || m_state > State::GetID ||
                         m_sector_offset >= MemoryCardImage::FRAME_SIZE))
    return false;

  return !sw.HasError();
}

void MemoryCard::ResetTransferState()
{
  m_state = State::Idle;
  m_address = 0;
  m_sector_offset = 0;
  m_checksum = 0;
  m_last_byte = 0;
}

bool MemoryCard::Transfer(const uint8_t data_in, uint8_t* data_out)
{
  bool ack = false;
  switch (m_state)
  {

#define FIXED_REPLY_STATE(state, reply, ack_value, next_state)                                                         \
  case state:                                                                                                          \
  {                                                                                                                    \
    *data_out = reply;                                                                                                 \
    ack = ack_value;                                                                                                   \
    m_state = next_state;                                                                                              \
  }                                                                                                                    \
  break;

#define ADDRESS_STATE_MSB(state, next_state)                                                                           \
  case state:                                                                                                          \
  {                                                                                                                    \
    *data_out = 0x00;                                                                                                  \
    ack = true;                                                                                                        \
    m_address = static_cast<uint16_t>((m_address & 0x00FF) | (static_cast<uint16_t>(data_in) << 8));                   \
    m_state = next_state;                                                                                              \
  }                                                                                                                    \
  break;

#define ADDRESS_STATE_LSB(state, next_state)                                                                           \
  case state:                                                                                                          \
  {                                                                                                                    \
    *data_out = m_last_byte;                                                                                           \
    ack = true;                                                                                                        \
    m_address = static_cast<uint16_t>((m_address & 0xFF00) | data_in);                                                 \
    m_sector_offset = 0;                                                                                               \
    m_state = next_state;                                                                                              \
  }                                                                                                                    \
  break;

    // read state

    FIXED_REPLY_STATE(State::ReadCardID1, 0x5A, true, State::ReadCardID2);
    FIXED_REPLY_STATE(State::ReadCardID2, 0x5D, true, State::ReadAddressMSB);
    ADDRESS_STATE_MSB(State::ReadAddressMSB, State::ReadAddressLSB);
    ADDRESS_STATE_LSB(State::ReadAddressLSB, State::ReadACK1);
    FIXED_REPLY_STATE(State::ReadACK1, 0x5C, true, State::ReadACK2);
    FIXED_REPLY_STATE(State::ReadACK2, 0x5D, true, State::ReadConfirmAddressMSB);
    // A sector the card does not have: confirmed as FFFFh, and that is the end.
    FIXED_REPLY_STATE(State::ReadConfirmAddressMSB, HasSector() ? static_cast<uint8_t>(m_address >> 8) : 0xFF, true,
                      State::ReadConfirmAddressLSB);
    FIXED_REPLY_STATE(State::ReadConfirmAddressLSB, HasSector() ? static_cast<uint8_t>(m_address) : 0xFF, HasSector(),
                      HasSector() ? State::ReadData : State::Idle);

    case State::ReadData:
    {
      const uint8_t bits = m_data[static_cast<uint32_t>(m_address) * MemoryCardImage::FRAME_SIZE + m_sector_offset];
      if (m_sector_offset == 0)
        m_checksum = static_cast<uint8_t>(m_address >> 8) ^ static_cast<uint8_t>(m_address) ^ bits;
      else
        m_checksum ^= bits;

      *data_out = bits;
      ack = true;

      m_sector_offset++;
      if (m_sector_offset == MemoryCardImage::FRAME_SIZE)
      {
        m_state = State::ReadChecksum;
        m_sector_offset = 0;
      }
    }
    break;

      FIXED_REPLY_STATE(State::ReadChecksum, m_checksum, true, State::ReadEnd);
      FIXED_REPLY_STATE(State::ReadEnd, 0x47, false, State::Idle);

      // write state

      FIXED_REPLY_STATE(State::WriteCardID1, 0x5A, true, State::WriteCardID2);
      FIXED_REPLY_STATE(State::WriteCardID2, 0x5D, true, State::WriteAddressMSB);
      ADDRESS_STATE_MSB(State::WriteAddressMSB, State::WriteAddressLSB);
      ADDRESS_STATE_LSB(State::WriteAddressLSB, State::WriteData);

    case State::WriteData:
    {
      if (m_sector_offset == 0)
      {
        Log_InfoPrintf("Writing memory card sector %u", static_cast<uint32_t>(m_address));
        m_checksum = static_cast<uint8_t>(m_address >> 8) ^ static_cast<uint8_t>(m_address) ^ data_in;
        if (HasSector())
          m_FLAG.no_write_yet = false;
      }
      else
      {
        m_checksum ^= data_in;
      }

      const uint32_t offset = static_cast<uint32_t>(m_address) * MemoryCardImage::FRAME_SIZE + m_sector_offset;
      if (HasSector())
      {
        m_changed |= (m_data[offset] != data_in);
        m_data[offset] = data_in;
      }

      *data_out = m_last_byte;
      ack = true;

      m_sector_offset++;
      if (m_sector_offset == MemoryCardImage::FRAME_SIZE)
      {
        m_state = State::WriteChecksum;
        m_sector_offset = 0;
        if (HasSector())
        {
          m_last_write_tick = TimingEvents::GetGlobalTickCounter();
          m_changed |= m_from_state;
          if (m_changed)
            QueueFileSave();
        }
      }
    }
    break;

    case State::WriteChecksum:
    {
      // Answered after the two acknowledges: 47h ("G") when the checksum is the data's, 4Eh ("N") when it is not.
      // A sector the card does not have is answered with FFh.
      m_checksum = !HasSector() ? 0xFF : (data_in == m_checksum) ? WRITE_GOOD : WRITE_BAD_CHECKSUM;
      *data_out = m_last_byte;
      ack = true;
      m_state = State::WriteACK1;
    }
    break;

      FIXED_REPLY_STATE(State::WriteACK1, 0x5C, true, State::WriteACK2);
      FIXED_REPLY_STATE(State::WriteACK2, 0x5D, true, State::WriteEnd);
      FIXED_REPLY_STATE(State::WriteEnd, m_checksum, false, State::Idle);

    case State::GetID:
    {
      // (the last four: 0400h sectors of 0080h bytes, it seems)
      static constexpr uint8_t ID[] = {0x5A, 0x5D, 0x5C, 0x5D, 0x04, 0x00, 0x00, 0x80};
      *data_out = ID[m_sector_offset % std::size(ID)];
      m_sector_offset++;
      ack = m_sector_offset < std::size(ID);
      if (!ack)
      {
        m_state = State::Idle;
        m_sector_offset = 0;
      }
    }
    break;

      // new command
    case State::Idle:
    {
      // select device
      if (data_in == 0x81)
      {
        if (IsOutOfSlot())
        {
          *data_out = 0xFF;
          break;
        }

        *data_out = 0xFF;
        ack = true;
        m_state = State::Command;
      }
    }
    break;

    case State::Command:
    {
      switch (data_in)
      {
        case 0x52: // read data
        {
          *data_out = m_FLAG.bits;
          ack = true;
          m_state = State::ReadCardID1;
        }
        break;

        case 0x57: // write data
        {
          *data_out = m_FLAG.bits;
          ack = true;
          m_state = State::WriteCardID1;
        }
        break;

        case 0x53: // get id
        {
          *data_out = m_FLAG.bits;
          ack = true;
          m_sector_offset = 0;
          m_state = State::GetID;
        }
        break;

        default:
        {
          Log_ErrorPrintf("Invalid command 0x%02X", static_cast<uint32_t>(data_in));
          *data_out = m_FLAG.bits;
          ack = false;
          m_state = State::Idle;
        }
      }
    }
    break;

    default:
      break;
  }

  m_last_byte = data_in;
  return ack;
}

std::unique_ptr<MemoryCard> MemoryCard::Create()
{
  std::unique_ptr<MemoryCard> mc = std::make_unique<MemoryCard>();
  mc->Format();
  return mc;
}

std::unique_ptr<MemoryCard> MemoryCard::Open(std::string_view filename)
{
  std::unique_ptr<MemoryCard> mc = std::make_unique<MemoryCard>();
  mc->m_filename = filename;
  mc->m_opened_path = filename;
  if (!mc->LoadFromFile() && !mc->LoadFromFile())
  {
    // PSSwanStation: a file that is there but is no memory card of 128 KB, or that cannot be read, is put
    // beside its place, not written over with the empty card made here. If that fails, this card has no file.
    const std::string path = mc->m_filename;
    mc->m_file_was_absent = !path_is_valid(path.c_str());
    if (path_get_size(path.c_str()) > 0)
    {
      std::string aside = path + ".unreadable";
      for (uint32_t i = 2; i < 100 && path_is_valid(aside.c_str()); i++)
        aside = path + ".unreadable-" + std::to_string(i);
      const bool kept = !path_is_valid(aside.c_str()) && std::rename(path.c_str(), aside.c_str()) == 0;
      if (!kept)
        mc->m_filename.clear();
      Log_ErrorPrintf("Memory card '%s' cannot be used (it must be 131072 bytes): %s", path.c_str(),
                      kept ? aside.c_str() : "left as it is, and nothing is saved");
      if (kept)
      {
        g_host_interface->AddFormattedOSDMessage(
          20.0f, "This game's memory card file could not be used. It was kept as '%s', and an empty card is in its place.",
          aside.c_str());
      }
      else
      {
        g_host_interface->AddFormattedOSDMessage(
          20.0f, "The memory card file '%s' could not be used. What the game saves now is NOT kept.", path.c_str());
      }
    }
    Log_InfoPrintf("Memory card at '%s' could not be read, formatting.", mc->m_filename.c_str());
    mc->Format();
  }

  return mc;
}

void MemoryCard::Format()
{
  MemoryCardImage::Format(&m_data);
  m_changed = true;
}

bool MemoryCard::LoadFromFile()
{
  return MemoryCardImage::LoadFromFile(&m_data, m_filename.c_str());
}

bool MemoryCard::SaveIfChanged(bool display_osd_message)
{
  m_save_event->Deactivate();

  if (!m_changed)
    return true;

  if (m_filename.empty())
  {
    m_changed = false;
    return false;
  }

  // A file that was not there when the game began is there now: the drive it is on was plugged in since. It is the
  // player's card, and this one began empty: the two are kept apart.
  if (m_file_was_absent && path_is_valid(m_filename.c_str()))
  {
    std::string beside = m_filename + ".new";
    for (uint32_t i = 2; i < 100 && path_is_valid(beside.c_str()); i++)
      beside = m_filename + ".new-" + std::to_string(i);
    Log_ErrorPrintf("Memory card '%s' was not there when the game began: not written over", m_filename.c_str());
    g_host_interface->AddFormattedOSDMessage(
      20.0f, "This game's memory card appeared after the game had started. It is left as it is; what is saved now goes to '%s'.",
      beside.c_str());
    m_filename = std::move(beside);
  }

  // Still to be saved when this fails: tried again at the next write, and when the card is taken out.
  if (!MemoryCardImage::SaveToFile(m_data, m_filename.c_str()))
  {
    Log_ErrorPrintf("Memory card '%s' could not be saved", m_filename.c_str());
    return false;
  }

  m_changed = false;
  m_from_state = false;
  m_unwritten.reset();
  m_file_was_absent = false;

  return true;
}

bool MemoryCard::IsOutOfSlot()
{
  if (!m_put_in_again)
    return false;

  // A second from when the game first asks: it has then seen the slot empty, and forgets what it knew of the card.
  const uint32_t now = TimingEvents::GetGlobalTickCounter();
  if (!m_out_of_slot)
  {
    m_out_of_slot = true;
    m_out_since_tick = now;
  }
  if (static_cast<int32_t>(now - m_out_since_tick) < System::g_ticks_per_second)
    return true;

  m_put_in_again = m_out_of_slot = false;
  m_FLAG.no_write_yet = true;
  return false;
}

bool MemoryCard::IsBeingWritten() const
{
  // A save writes a sector every frame or two; half a second without one is its end.
  // (Run-ahead's going back leaves the last write a little ahead of the time.)
  const uint32_t half_second = static_cast<uint32_t>(System::g_ticks_per_second / 2);
  return (TimingEvents::GetGlobalTickCounter() - m_last_write_tick + half_second) < half_second * 2;
}

void MemoryCard::SaveWhenWritten()
{
  // A long save is still going on: the file is written when it is done, not with half of it.
  if (m_changed && IsBeingWritten())
    m_save_event->Schedule(System::g_ticks_per_second / 2);
  else
    SaveIfChanged(true);
}

void MemoryCard::QueueFileSave()
{
  // skip if the event is already pending, or we don't have a backing file
  if (m_save_event->IsActive() || m_filename.empty())
    return;

  // save in one second, that should be long enough for everything to finish writing
  m_save_event->Schedule(GetSaveDelayInTicks());
}
