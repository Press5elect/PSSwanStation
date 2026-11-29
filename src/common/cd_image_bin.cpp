#include "cd_image.h"
#include "cd_subchannel_replacement.h"
#include "error.h"
#include "file_system.h"
#include "log.h"
#include <cerrno>
#include <cstring>
Log_SetChannel(CDImageBin);

class CDImageBin : public CDImage
{
public:
  CDImageBin(OpenFlags open_flags);
  ~CDImageBin() override;

  bool Open(const char* filename, Common::Error* error);

  bool ReadSubChannelQ(SubChannelQ* subq, const Index& index, LBA lba_in_index) override;
  bool HasNonStandardSubchannel() const override;
  bool SetReplacementSubChannelQ(const std::vector<uint8_t>& sbi) override
  {
    return m_sbi.LoadSBIData(sbi.data(), sbi.size(), "an .sbi made from a LibCrypt magic word");
  }

protected:
  bool ReadSectorFromIndex(void* buffer, const Index& index, LBA lba_in_index) override;

private:
  RFILE* m_fp = nullptr;
  uint64_t m_file_position = 0;
  const uint8_t* m_map = nullptr;
  int64_t m_map_size = 0;

  CDSubChannelReplacement m_sbi;
};

CDImageBin::CDImageBin(OpenFlags open_flags) : CDImage(open_flags) {}

CDImageBin::~CDImageBin()
{
  if (m_fp)
    rfclose(m_fp);
}

bool CDImageBin::Open(const char* filename, Common::Error* error)
{
  m_filename = filename;
  m_fp = FileSystem::OpenMappableRFile(filename);
  if (!m_fp)
  {
    Log_ErrorPrintf("Failed to open binfile '%s': errno %d", filename, errno);
    return false;
  }

  const uint32_t track_sector_size = RAW_SECTOR_SIZE;

  // determine the length from the file
  rfseek(m_fp, 0, SEEK_END);
  const uint32_t file_size = static_cast<uint32_t>(rftell(m_fp));
  rfseek(m_fp, 0, SEEK_SET);

  // Sector reads become a memcpy out of the whole-file mapping when
  // the platform granted one; nullptr keeps the seek+read path.
  m_map = FileSystem::GetMappedView(m_fp, &m_map_size);
  if (m_map && m_map_size < static_cast<int64_t>(file_size))
  {
    m_map = nullptr;
    m_map_size = 0;
  }

  m_lba_count = file_size / track_sector_size;

  SubChannelQ::Control control = {};
  TrackMode mode = TrackMode::Mode2Raw;
  control.data = mode != TrackMode::Audio;

  // Two seconds default pregap.
  const uint32_t pregap_frames = 2 * FRAMES_PER_SECOND;
  Index pregap_index = {};
  pregap_index.file_sector_size = track_sector_size;
  pregap_index.start_lba_on_disc = 0;
  pregap_index.start_lba_in_track = static_cast<LBA>(-static_cast<int32_t>(pregap_frames));
  pregap_index.length = pregap_frames;
  pregap_index.track_number = 1;
  pregap_index.index_number = 0;
  pregap_index.mode = mode;
  pregap_index.control.bits = control.bits;
  pregap_index.is_pregap = true;
  m_indices.push_back(pregap_index);

  // Data index.
  Index data_index = {};
  data_index.file_index = 0;
  data_index.file_offset = 0;
  data_index.file_sector_size = track_sector_size;
  data_index.start_lba_on_disc = pregap_index.length;
  data_index.track_number = 1;
  data_index.index_number = 1;
  data_index.start_lba_in_track = 0;
  data_index.length = m_lba_count;
  data_index.mode = mode;
  data_index.control.bits = control.bits;
  m_indices.push_back(data_index);

  // Assume a single track.
  m_tracks.push_back(
    Track{static_cast<uint32_t>(1), data_index.start_lba_on_disc, static_cast<uint32_t>(0), m_lba_count, mode, control});

  AddLeadOutIndex();

  m_sbi.LoadSBIFromImagePath(filename);

  return Seek(1, Position{0, 0, 0});
}

bool CDImageBin::ReadSubChannelQ(SubChannelQ* subq, const Index& index, LBA lba_in_index)
{
  if (m_sbi.GetReplacementSubChannelQ(index.start_lba_on_disc + lba_in_index, subq))
    return true;

  return CDImage::ReadSubChannelQ(subq, index, lba_in_index);
}

bool CDImageBin::HasNonStandardSubchannel() const
{
  return (m_sbi.GetReplacementSectorCount() > 0);
}

bool CDImageBin::ReadSectorFromIndex(void* buffer, const Index& index, LBA lba_in_index)
{
  const uint64_t file_position = index.file_offset + (static_cast<uint64_t>(lba_in_index) * index.file_sector_size);

  if (m_map)
  {
    if (file_position > static_cast<uint64_t>(m_map_size) ||
        index.file_sector_size > (static_cast<uint64_t>(m_map_size) - file_position))
      return false;

    std::memcpy(buffer, m_map + file_position, index.file_sector_size);
    return true;
  }

  if (m_file_position != file_position)
  {
    if (rfseek(m_fp, static_cast<long>(file_position), SEEK_SET) != 0)
      return false;

    m_file_position = file_position;
  }

  if (rfread(buffer, index.file_sector_size, 1, m_fp) != 1)
  {
    rfseek(m_fp, static_cast<long>(m_file_position), SEEK_SET);
    return false;
  }

  m_file_position += index.file_sector_size;
  return true;
}

std::unique_ptr<CDImage> CDImage::OpenBinImage(const char* filename, OpenFlags open_flags, Common::Error* error)
{
  std::unique_ptr<CDImageBin> image = std::make_unique<CDImageBin>(open_flags);
  if (!image->Open(filename, error))
    return {};

  return image;
}
