#pragma once
#include "cd_image.h"
#include "types.h"
#include <array>
#include <unordered_map>

class CDSubChannelReplacement
{
public:
  CDSubChannelReplacement();
  ~CDSubChannelReplacement();

  uint32_t GetReplacementSectorCount() const { return static_cast<uint32_t>(m_replacement_subq.size()); }

  bool LoadSBI(const char* path);
  // The same from an .sbi file's bytes (`what` names them in the log).
  bool LoadSBIData(const uint8_t* data, size_t size, const char* what);
  bool LoadSBIFromImagePath(const char* image_path);

  /// Returns the replacement subchannel data for the specified sector.
  bool GetReplacementSubChannelQ(uint32_t lba, CDImage::SubChannelQ* subq) const;

private:
  using ReplacementMap = std::unordered_map<uint32_t, CDImage::SubChannelQ>;

  ReplacementMap m_replacement_subq;
};
