#pragma once
#include "common/bitfield.h"
#include "controller.h"
#include "memory_card_image.h"
#include <array>
#include <memory>
#include <string>
#include <string_view>

class TimingEvent;

class MemoryCard final
{
public:
  MemoryCard();
  ~MemoryCard();

  static std::string SanitizeGameTitleForFileName(const std::string_view& name);

  static std::unique_ptr<MemoryCard> Create();
  static std::unique_ptr<MemoryCard> Open(std::string_view filename);

  const MemoryCardImage::DataArray& GetData() const { return m_data; }
  MemoryCardImage::DataArray& GetData() { return m_data; }
  const std::string& GetFilename() const { return m_filename; }
  void SetFilename(std::string filename) { m_filename = std::move(filename); }
  /// The path the card was opened with; what is saved may go beside it (SaveIfChanged).
  const std::string& GetOpenedPath() const { return m_opened_path; }

  void Reset();
  bool DoState(StateWrapper& sw);

  /// Set while a player's saved state is loaded: a card with a file keeps what it holds, and the game is shown a card
  /// that was taken out and put in again. (Rewinding and netplay take the state's card with the rest.)
  static void SetKeptWhenLoading(bool kept);

  void ResetTransferState();
  bool Transfer(const uint8_t data_in, uint8_t* data_out);

  void Format();

private:
  // save in three seconds, that should be long enough for everything to finish writing
  static constexpr uint32_t SAVE_DELAY_IN_SECONDS = 5;

  union FLAG
  {
    uint8_t bits;

    BitField<uint8_t, bool, 3, 1> no_write_yet;
    BitField<uint8_t, bool, 2, 1> write_error;
  };

  enum class State : uint8_t
  {
    Idle,
    Command,

    ReadCardID1,
    ReadCardID2,
    ReadAddressMSB,
    ReadAddressLSB,
    ReadACK1,
    ReadACK2,
    ReadConfirmAddressMSB,
    ReadConfirmAddressLSB,
    ReadData,
    ReadChecksum,
    ReadEnd,

    WriteCardID1,
    WriteCardID2,
    WriteAddressMSB,
    WriteAddressLSB,
    WriteData,
    WriteChecksum,
    WriteACK1,
    WriteACK2,
    WriteEnd,

    GetID,
  };

  static TickCount GetSaveDelayInTicks();

  bool LoadFromFile();
  bool HasSector() const { return m_address < 0x400; }
  bool SaveIfChanged(bool display_osd_message);
  void QueueFileSave();
  bool IsBeingWritten() const;
  void SaveWhenWritten();
  bool IsOutOfSlot();

  std::unique_ptr<TimingEvent> m_save_event;

  State m_state = State::Idle;
  FLAG m_FLAG = {};
  uint16_t m_address = 0;
  uint8_t m_sector_offset = 0;
  uint8_t m_checksum = 0;
  uint8_t m_last_byte = 0;
  bool m_changed = false;        // by the game, and not in the file yet
  bool m_from_state = false;     // a loaded state's card, which the game has not saved to since: the file may differ
  bool m_file_was_absent = false; // when the card was opened, and nothing was saved to it since
  uint32_t m_last_write_tick = 0;
  bool m_put_in_again = false;   // the game is to find the slot empty for a moment, and then a new card in it
  bool m_out_of_slot = false;    // it has begun to
  uint32_t m_out_since_tick = 0;

  MemoryCardImage::DataArray m_data{};

  // What the game had just saved when a state was loaded over it, before the file had it.
  std::unique_ptr<MemoryCardImage::DataArray> m_unwritten;

  std::string m_filename;
  std::string m_opened_path;
};
