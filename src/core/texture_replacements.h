#pragma once
#include "common/hash_combine.h"
#include "common/image.h"
#include "types.h"
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct TextureReplacementHash
{
  uint64_t low;
  uint64_t high;

  std::string ToString() const;
  bool ParseString(const std::string_view& sv);

  bool operator==(const TextureReplacementHash& rhs) const { return low == rhs.low && high == rhs.high; }
};

namespace std {
template<>
struct hash<TextureReplacementHash>
{
  size_t operator()(const TextureReplacementHash& h) const
  {
    size_t hash_hash = std::hash<uint64_t>{}(h.low);
    hash_combine(hash_hash, h.high);
    return hash_hash;
  }
};
} // namespace std

using TextureReplacementTexture = Common::RGBA8Image;

class TextureReplacements
{
public:
  enum class ReplacmentType
  {
    VRAMWrite
  };

  TextureReplacements();
  ~TextureReplacements();

  void SetGameID(std::string game_id);

#ifdef SWANSTATION_STANDALONE
  // The folders texture packs are looked for in, with ';' between them.
  void SetSourceDirectories(std::string directories) { m_source_directories = std::move(directories); }
#endif

  void Reload();

  bool HasVRAMWriteReplacements() const { return !m_vram_write_replacements.empty(); }
  const TextureReplacementTexture* GetVRAMWriteReplacement(uint32_t width, uint32_t height, const void* pixels);

  // PSSwanStation: HD texture packs by the GPU texture cache's blocks (see
  // GPU_HW, gpu_hw_texture_blocks.cpp). A block is a texture page's unit of
  // the console's texture cache (psx-spx, "GPU Texture Caching"): 64x64
  // texels of a 4-bit texture, 32x64 of an 8-bit one, 32x32 of a 15-bit one.
  // A pack's picture of one is named block-<4|8|15>-<16 hex digits>.png (or
  // .jpg, .tga, .bmp), anywhere in the game's texture folder; the digits are
  // the block's hash (its texels, then its palette for 4 and 8 bits).
  bool HasTextureBlocks() const { return !m_texture_block_replacements.empty(); }
  bool HasTextureBlock(uint32_t bits, uint64_t hash) const;
  // Reads the pack's picture of a block (not kept here: the renderer keeps
  // it in its replacement atlas).
  bool LoadTextureBlock(uint32_t bits, uint64_t hash, TextureReplacementTexture* out) const;
  // Writes a block the game uses as <folder>/dump/block-<bits>-<hash>.png,
  // once (RGBA, its native size), for pack makers.
  bool DumpingTextureBlocks() const;
  void DumpTextureBlock(uint32_t bits, uint64_t hash, const uint32_t* rgba, uint32_t width, uint32_t height);
  // PSSwanStation: the names of texpage-*.png pictures (packs made for newer
  // DuckStation releases), for the hash finder only (GPU_HW,
  // gpu_hw_texpage_finder.cpp). How their two hashes are made is not known
  // yet, so nothing is replaced by them: the finder compares hashes it can
  // make of what the game draws with these, and says in the log which match.
  // The fields as the name gives them:
  // texpage-P<4|8>-<texture hash>-<palette hash>-<W>x<H>-<X>-<Y>-<W>x<H>-P<first>-<last>.
  struct TexpageName
  {
    uint32_t bits;
    uint64_t texture_hash, palette_hash;
    uint32_t source_width, source_height;
    uint32_t offset_x, offset_y;
    uint32_t rect_width, rect_height;
    uint32_t palette_first, palette_last;
    bool stp;    // ...-STP4/STP8-: the picture's alpha says which texels are semi-transparent
    bool upload; // texupload-: the rectangle is of an upload of source size, the texture hash of all of it
  };
  // Where an upload's named rectangle was seen in video memory, and the hash of the halfwords it lies
  // in there: kept in the pack's folder (texupload-places.txt), as a state loaded later has the
  // texture but not its upload.
  struct TexuploadSeen
  {
    uint64_t upload_hash;
    uint32_t upload_width, upload_height, upload_x, upload_y; // halfwords, rows
    uint32_t bits, offset_x, offset_y, rect_width, rect_height;
    uint64_t texels;
  };
  std::vector<TexuploadSeen> GetTexuploadsSeen() const;
  void KeepTexuploadsSeen(const std::vector<TexuploadSeen>& seen);
  bool HasTexpageNames() const { return !m_texpage_names.empty(); }
  // Whether a texupload- name is of an upload this size (halfwords x rows).
  bool IsTexuploadSize(uint32_t width, uint32_t height) const
  {
    return !m_texupload_sizes.empty() && m_texupload_sizes.count((width << 16) | height) != 0;
  }
  const std::vector<TexpageName>& GetTexpageNames() const { return m_texpage_names; }
  // The picture of GetTexpageNames()[index] (gpu_hw_texture_pages.cpp).
  bool LoadTexpage(size_t index, TextureReplacementTexture* out) const;
  // XXH3-64 of that picture's file, byte for byte (0 when it cannot be read): names whose files
  // give the same are the same picture.
  uint64_t TexpageFileHash(size_t index) const;
  // A name, parsed (false when it is not one); for the finder and its test.
  static bool ParseTexpageName(const char* title, TexpageName* out);
  // Changes whenever the replacements are looked for again (a new game, a setting).
  uint32_t GetGeneration() const { return m_generation; }
  // The finder's capture: raw video memory it looked at, in dump/texpage-finder/
  // of the game's texture folder, while "Write Out Texture Blocks" is on; each
  // file listed in index.txt there. False when not wanted or not written.
  bool WriteTexpageFinderCapture(const char* file_name, const void* data, size_t size, const char* index_line);

  // The first disc of the game's set: its pack is used for a later disc without one.
  void SetFirstDiscID(std::string id);

  void Shutdown();

private:
  using VRAMWriteReplacementMap = std::unordered_map<TextureReplacementHash, std::string>;
  using TextureCache = std::unordered_map<std::string, TextureReplacementTexture>;

  static bool ParseReplacementFilename(const std::string& filename, TextureReplacementHash* replacement_hash,
                                       ReplacmentType* replacement_type);

  std::string TexuploadPlacesPath() const;
  std::string GetSourceDirectory() const;

  TextureReplacementHash GetVRAMWriteHash(uint32_t width, uint32_t height, const void* pixels) const;

  void FindTextures(const std::string& dir);

  const TextureReplacementTexture* LoadTexture(const std::string& filename);
  void PreloadTextures();
  void PurgeUnreferencedTexturesFromCache();

  std::string m_game_id;
  std::string m_first_disc_id;
  std::unordered_set<std::string> m_failed_files; // not read again
#ifdef SWANSTATION_STANDALONE
  std::string m_source_directories;
#endif

  TextureCache m_texture_cache;

  VRAMWriteReplacementMap m_vram_write_replacements;
  std::unordered_map<uint64_t, std::string> m_texture_block_replacements; // (bits << 56) ^ hash
  std::unordered_map<uint64_t, bool> m_texture_blocks_dumped;
  std::vector<TexpageName> m_texpage_names;
  std::vector<std::string> m_texpage_paths; // the file of each name
  std::unordered_set<std::string> m_texuploads_seen; // the lines of texupload-places.txt
  std::unordered_set<uint32_t> m_texupload_sizes; // (width << 16) | height of the texupload- names' uploads
  uint32_t m_generation = 1;
};

extern TextureReplacements g_texture_replacements;