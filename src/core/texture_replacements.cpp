#include "texture_replacements.h"
#include "common/file_system.h"
#include "common/log.h"
#include "common/platform.h"
#include "common/string_util.h"
#include "common/timer.h"
#include "core/host_interface.h"
#include "gpu_types.h"
#include "host_interface.h"
#include "settings.h"
#include "xxhash.h"
#include <cstdlib>
#ifdef SWANSTATION_STANDALONE
#include <sys/stat.h>
#endif
// PS5: one CPU, compiled for (-march=znver2): no run-time dispatch.
#if (defined(CPU_X86) || defined(CPU_X64)) && !defined(__PROSPERO__)
#include "xxh_x86dispatch.h"
#endif
#include <algorithm>
#include <cinttypes>
#include <file/file_path.h>
#include <cstdio>
#include <cstring>
#include <vector>
Log_SetChannel(TextureReplacements);

TextureReplacements g_texture_replacements;

static constexpr uint32_t VRAMRGBA5551ToRGBA8888(uint16_t color)
{
  uint8_t r = static_cast<uint8_t>(color & 31);
  uint8_t g = static_cast<uint8_t>((color >> 5) & 31);
  uint8_t b = static_cast<uint8_t>((color >> 10) & 31);
  uint8_t a = static_cast<uint8_t>((color >> 15) & 1);

  // 00012345 -> 1234545
  b = (b << 3) | (b & 0b111);
  g = (g << 3) | (g & 0b111);
  r = (r << 3) | (r & 0b111);
  a = a ? 255 : 0;

  return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(a) << 24);
}

std::string TextureReplacementHash::ToString() const
{
  return StringUtil::StdStringFromFormat("%016" PRIx64 "%016" PRIx64, high, low);
}

bool TextureReplacementHash::ParseString(const std::string_view& sv)
{
  if (sv.length() != 32)
    return false;

  std::optional<uint64_t> high_value = StringUtil::FromChars<uint64_t>(sv.substr(0, 16), 16);
  std::optional<uint64_t> low_value = StringUtil::FromChars<uint64_t>(sv.substr(16), 16);
  if (!high_value.has_value() || !low_value.has_value())
    return false;

  low = low_value.value();
  high = high_value.value();
  return true;
}

TextureReplacements::TextureReplacements() = default;

TextureReplacements::~TextureReplacements() = default;

void TextureReplacements::SetGameID(std::string game_id)
{
#ifdef SWANSTATION_STANDALONE
  // The renderer tests (ps5/tests/gpu) run a program as the BIOS, with no
  // disc to name the texture folder.
  if (game_id.empty())
  {
    if (const char* test_id = std::getenv("SWANSTATION_TEXTURE_ID"))
      game_id = test_id;
  }
#endif
  if (m_game_id == game_id)
    return;

  m_game_id = game_id;
  Reload();
}

void TextureReplacements::SetFirstDiscID(std::string id)
{
  if (m_first_disc_id == id)
    return;
  m_first_disc_id = std::move(id);
  // Started on a later disc: its folder was looked for before the first disc was known.
  if (!m_game_id.empty() && m_first_disc_id != m_game_id)
    Reload();
}

const TextureReplacementTexture* TextureReplacements::GetVRAMWriteReplacement(uint32_t width, uint32_t height, const void* pixels)
{
  const TextureReplacementHash hash = GetVRAMWriteHash(width, height, pixels);

  const auto it = m_vram_write_replacements.find(hash);
  if (it == m_vram_write_replacements.end())
    return nullptr;

  return LoadTexture(it->second);
}

void TextureReplacements::Shutdown()
{
  m_texture_cache.clear();
  m_vram_write_replacements.clear();
  m_failed_files.clear();
  m_game_id.clear();
  m_first_disc_id.clear();
}

std::string TextureReplacements::GetSourceDirectory() const
{
#ifdef SWANSTATION_STANDALONE
  // The PS5 title keeps texture packs with the user's other files, or on a
  // USB drive (<folder>/<serial>/; ps5/src/host.cpp names the folders, with
  // ';' between them). The first that has this game's folder is the one.
  if (!m_source_directories.empty())
  {
    const std::string& all = m_source_directories;
    std::string first;
    // (A game's later discs without a folder of their own have the first disc's.)
    for (const std::string& id : {m_game_id, m_first_disc_id})
    {
      if (id.empty())
        continue;
      size_t start = 0;
      while (start <= all.size())
      {
        size_t end = all.find(';', start);
        if (end == std::string::npos)
          end = all.size();
        if (end > start)
        {
          const std::string candidate = all.substr(start, end - start) + FS_OSPATH_SEPARATOR_STR + id;
          if (first.empty())
            first = candidate;
          struct stat st;
          if (stat(candidate.c_str(), &st) == 0 && S_ISDIR(st.st_mode))
            return candidate;
        }
        start = end + 1;
      }
    }
    if (!first.empty())
      return first;
  }
#endif
  // Use the shader cache path as base for the textures folder
  std::string cache_folder = g_host_interface_storage.GetShaderCacheBasePath();
  return g_host_interface->GetUserDirectoryRelativePath("%s" "textures" FS_OSPATH_SEPARATOR_STR "%s", cache_folder.c_str(), m_game_id.c_str());
}

TextureReplacementHash TextureReplacements::GetVRAMWriteHash(uint32_t width, uint32_t height, const void* pixels) const
{
  XXH128_hash_t hash = XXH3_128bits(pixels, width * height * sizeof(uint16_t));
  return {hash.low64, hash.high64};
}

static uint64_t TextureBlockKey(uint32_t bits, uint64_t hash)
{
  return (static_cast<uint64_t>(bits) << 56) ^ hash;
}

bool TextureReplacements::HasTextureBlock(uint32_t bits, uint64_t hash) const
{
  return m_texture_block_replacements.find(TextureBlockKey(bits, hash)) != m_texture_block_replacements.end();
}

bool TextureReplacements::LoadTextureBlock(uint32_t bits, uint64_t hash, TextureReplacementTexture* out) const
{
  const auto it = m_texture_block_replacements.find(TextureBlockKey(bits, hash));
  if (it == m_texture_block_replacements.end())
    return false;
  if (const auto kept = m_texture_cache.find(it->second); kept != m_texture_cache.end())
  {
    *out = kept->second;
    return true;
  }
  if (!Common::LoadImageFromFile(out, it->second.c_str()) || out->GetWidth() == 0 || out->GetHeight() == 0)
  {
    Log_ErrorPrintf("Failed to load '%s'", it->second.c_str());
    return false;
  }
  return true;
}

bool TextureReplacements::LoadTexpage(size_t index, TextureReplacementTexture* out) const
{
  if (index >= m_texpage_paths.size())
    return false;
  if (const auto kept = m_texture_cache.find(m_texpage_paths[index]); kept != m_texture_cache.end())
  {
    *out = kept->second;
    return true;
  }
  if (!Common::LoadImageFromFile(out, m_texpage_paths[index].c_str()) || out->GetWidth() == 0 ||
      out->GetHeight() == 0)
  {
    Log_ErrorPrintf("Failed to load '%s'", m_texpage_paths[index].c_str());
    return false;
  }
  return true;
}

uint64_t TextureReplacements::TexpageFileHash(size_t index) const
{
  if (index >= m_texpage_paths.size())
    return 0;
  const std::optional<std::vector<uint8_t>> data = FileSystem::ReadBinaryFile(m_texpage_paths[index].c_str());
  if (!data.has_value() || data->empty())
    return 0;
  return XXH3_64bits(data->data(), data->size());
}

bool TextureReplacements::WriteTexpageFinderCapture(const char* file_name, const void* data, size_t size,
                                                    const char* index_line)
{
  if (!DumpingTextureBlocks())
    return false;
  const std::string dir = GetSourceDirectory() + FS_OSPATH_SEPARATOR_STR "dump" FS_OSPATH_SEPARATOR_STR "texpage-finder";
  if (!path_is_directory(dir.c_str()) && !path_mkdir(dir.c_str()))
    return false;
  if (!FileSystem::WriteBinaryFile((dir + FS_OSPATH_SEPARATOR_STR + file_name).c_str(), data, size))
    return false;
  if (FILE* index = std::fopen((dir + FS_OSPATH_SEPARATOR_STR "index.txt").c_str(), "a"))
  {
    std::fprintf(index, "%s %s\n", file_name, index_line);
    std::fclose(index);
  }
  return true;
}

bool TextureReplacements::DumpingTextureBlocks() const
{
  return g_settings.texture_replacements.dump_texture_blocks && !m_game_id.empty();
}

// A PNG of RGBA pixels, its image data in stored (uncompressed) deflate
// blocks: the pictures are small, and every build has this (the libretro
// build's miniz has no deflate).
static std::vector<uint8_t> EncodeStoredPNG(const uint32_t* rgba, uint32_t width, uint32_t height)
{
  static uint32_t crc_table[256];
  if (crc_table[1] == 0)
  {
    for (uint32_t n = 0; n < 256; n++)
    {
      uint32_t c = n;
      for (int k = 0; k < 8; k++)
        c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      crc_table[n] = c;
    }
  }
  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  const auto put32 = [](std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(static_cast<uint8_t>(x >> 24));
    v.push_back(static_cast<uint8_t>(x >> 16));
    v.push_back(static_cast<uint8_t>(x >> 8));
    v.push_back(static_cast<uint8_t>(x));
  };
  const auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
    put32(png, static_cast<uint32_t>(data.size()));
    const size_t start = png.size();
    png.insert(png.end(), type, type + 4);
    png.insert(png.end(), data.begin(), data.end());
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = start; i < png.size(); i++)
      crc = crc_table[(crc ^ png[i]) & 0xFF] ^ (crc >> 8);
    put32(png, crc ^ 0xFFFFFFFFu);
  };

  std::vector<uint8_t> header;
  put32(header, width);
  put32(header, height);
  header.insert(header.end(), {8, 6, 0, 0, 0}); // 8 bits, RGBA, deflate, filter 0, no interlace
  chunk("IHDR", header);

  // The rows, each after its filter byte (none).
  std::vector<uint8_t> raw;
  raw.reserve((width * 4 + 1) * height);
  for (uint32_t y = 0; y < height; y++)
  {
    raw.push_back(0);
    const uint8_t* row = reinterpret_cast<const uint8_t*>(rgba + y * width);
    raw.insert(raw.end(), row, row + width * 4);
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t c : raw)
  {
    a = (a + c) % 65521u;
    b = (b + a) % 65521u;
  }
  for (size_t pos = 0; pos < raw.size() || pos == 0;)
  {
    const size_t len = std::min<size_t>(raw.size() - pos, 65535);
    const bool last = (pos + len) == raw.size();
    z.push_back(last ? 1 : 0);
    z.push_back(static_cast<uint8_t>(len));
    z.push_back(static_cast<uint8_t>(len >> 8));
    z.push_back(static_cast<uint8_t>(~len));
    z.push_back(static_cast<uint8_t>(~len >> 8));
    z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + len);
    pos += len;
    if (last)
      break;
  }
  put32(z, (b << 16) | a);
  chunk("IDAT", z);
  chunk("IEND", {});
  return png;
}

void TextureReplacements::DumpTextureBlock(uint32_t bits, uint64_t hash, const uint32_t* rgba, uint32_t width,
                                           uint32_t height)
{
  if (!m_texture_blocks_dumped.emplace(TextureBlockKey(bits, hash), true).second)
    return;
  const std::string dir = GetSourceDirectory() + FS_OSPATH_SEPARATOR_STR "dump";
  if (!path_is_directory(dir.c_str()) && !path_mkdir(dir.c_str()))
    return;
  const std::string path = StringUtil::StdStringFromFormat("%s" FS_OSPATH_SEPARATOR_STR "block-%u-%016" PRIx64 ".png",
                                                           dir.c_str(), bits, hash);
  if (path_is_valid(path.c_str()))
    return;
  const std::vector<uint8_t> png = EncodeStoredPNG(rgba, width, height);
  if (FileSystem::WriteBinaryFile(path.c_str(), png.data(), png.size()))
    Log_InfoPrintf("Wrote out texture block %s", path.c_str());
}

static constexpr size_t MAX_TEXUPLOADS_SEEN = 4096;
static constexpr char TEXUPLOAD_SEEN_FORMAT[] = "P%u %016" PRIX64 " %ux%u at %u,%u: %u,%u %ux%u %016" PRIX64;

std::string TextureReplacements::TexuploadPlacesPath() const
{
  return GetSourceDirectory() + FS_OSPATH_SEPARATOR_STR "texupload-places.txt";
}

std::vector<TextureReplacements::TexuploadSeen> TextureReplacements::GetTexuploadsSeen() const
{
  std::vector<TexuploadSeen> seen;
  for (const std::string& line : m_texuploads_seen)
  {
    TexuploadSeen t{};
    if (std::sscanf(line.c_str(), "P%u %16" SCNx64 " %ux%u at %u,%u: %u,%u %ux%u %16" SCNx64, &t.bits, &t.upload_hash,
                    &t.upload_width, &t.upload_height, &t.upload_x, &t.upload_y, &t.offset_x, &t.offset_y,
                    &t.rect_width, &t.rect_height, &t.texels) == 11)
      seen.push_back(t);
  }
  return seen;
}

void TextureReplacements::KeepTexuploadsSeen(const std::vector<TexuploadSeen>& seen)
{
  std::string lines;
  for (const TexuploadSeen& t : seen)
  {
    if (m_texuploads_seen.size() >= MAX_TEXUPLOADS_SEEN)
      break;
    const std::string line = StringUtil::StdStringFromFormat(
      TEXUPLOAD_SEEN_FORMAT, t.bits, t.upload_hash, t.upload_width, t.upload_height, t.upload_x, t.upload_y, t.offset_x,
      t.offset_y, t.rect_width, t.rect_height, t.texels);
    if (m_texuploads_seen.insert(line).second)
      lines += line + "\n";
  }
  if (lines.empty())
    return;
  // (A pack on a drive that cannot be written: known for this run only.)
  if (FILE* file = std::fopen(TexuploadPlacesPath().c_str(), "ab"))
  {
    std::fwrite(lines.data(), 1, lines.size(), file);
    std::fclose(file);
  }
}

void TextureReplacements::Reload()
{
  m_vram_write_replacements.clear();
  m_texture_block_replacements.clear();
  m_texture_blocks_dumped.clear();
  m_texpage_names.clear();
  m_texpage_paths.clear();
  m_texupload_sizes.clear();
  m_texuploads_seen.clear();
  m_generation++;

  if (g_settings.texture_replacements.AnyReplacementsEnabled())
    FindTextures(GetSourceDirectory());
  else if (!m_game_id.empty())
    Log_InfoPrintf("Texture replacement off (texture blocks and VRAM write replacements); '%s' not read",
                   GetSourceDirectory().c_str());
  const size_t uploads = static_cast<size_t>(
    std::count_if(m_texpage_names.begin(), m_texpage_names.end(), [](const TexpageName& n) { return n.upload; }));
  if (m_texpage_names.size() > uploads)
    Log_InfoPrintf("Texpage hash finder: %zu texpage- names in the pack", m_texpage_names.size() - uploads);
  if (uploads > 0)
  {
    if (const auto data = FileSystem::ReadBinaryFile(TexuploadPlacesPath().c_str()))
    {
      const std::string text(data->begin(), data->end());
      for (size_t at = 0; at < text.size() && m_texuploads_seen.size() < MAX_TEXUPLOADS_SEEN;)
      {
        const size_t end = std::min(text.find('\n', at), text.size());
        if (end > at)
          m_texuploads_seen.insert(text.substr(at, end - at));
        at = end + 1;
      }
    }
    Log_InfoPrintf("%zu texupload- names in the pack, %zu places of theirs known from before", uploads,
                   m_texuploads_seen.size());
  }

  if (g_settings.texture_replacements.preload_textures)
    PreloadTextures();

  PurgeUnreferencedTexturesFromCache();
}

void TextureReplacements::PurgeUnreferencedTexturesFromCache()
{
  TextureCache old_map = std::move(m_texture_cache);
  m_texture_cache.clear();
  const auto keep = [&](const std::string& path) {
    auto it = old_map.find(path);
    if (it != old_map.end())
    {
      m_texture_cache[path] = std::move(it->second);
      old_map.erase(it);
    }
  };
  for (const auto& it : m_vram_write_replacements)
    keep(it.second);
  // (The renderer keeps the pictures of blocks and texpages itself; here they are only when preloaded.)
  if (g_settings.texture_replacements.preload_textures)
  {
    for (const auto& it : m_texture_block_replacements)
      keep(it.second);
    for (const std::string& path : m_texpage_paths)
      keep(path);
  }
}

bool TextureReplacements::ParseReplacementFilename(const std::string& filename,
                                                   TextureReplacementHash* replacement_hash,
                                                   ReplacmentType* replacement_type)
{
  const char* extension = std::strrchr(filename.c_str(), '.');
  const char* title = std::strrchr(filename.c_str(), '/');

  if (!title || !extension)
    return false;

  title++;

  const char* hashpart;

  if (StringUtil::Strncasecmp(title, "vram-write-", 11) == 0)
  {
    hashpart = title + 11;
    *replacement_type = ReplacmentType::VRAMWrite;
  }
  else
  {
    return false;
  }

  if (!replacement_hash->ParseString(std::string_view(hashpart, static_cast<size_t>(extension - hashpart))))
    return false;

  extension++;

  bool valid_extension = false;
  for (const char* test_extension : {"png", "jpg", "tga", "bmp"})
  {
    if (StringUtil::Strcasecmp(extension, test_extension) == 0)
    {
      valid_extension = true;
      break;
    }
  }

  return valid_extension;
}

bool TextureReplacements::ParseTexpageName(const char* title, TexpageName* out)
{
  TexpageName n{};
  n.upload = StringUtil::Strncasecmp(title, "texupload-", 10) == 0;
  if (!n.upload && StringUtil::Strncasecmp(title, "texpage-", 8) != 0)
    return false;
  const char* fields = title + (n.upload ? 10 : 8);
  n.stp = StringUtil::Strncasecmp(fields, "STP", 3) == 0;
  if (n.stp)
    fields += 2;
  char texture[17] = {}, palette[17] = {};
  int end = 0;
  if (std::sscanf(fields, "%*1[Pp]%u-%16[0-9a-fA-F]-%16[0-9a-fA-F]-%ux%u-%u-%u-%ux%u-P%u-%u.%n", &n.bits, texture, palette,
                  &n.source_width, &n.source_height, &n.offset_x, &n.offset_y, &n.rect_width, &n.rect_height,
                  &n.palette_first, &n.palette_last, &end) != 11 ||
      end == 0)
    return false;
  if ((n.bits != 4 && n.bits != 8) || std::strlen(texture) != 16 || std::strlen(palette) != 16 ||
      n.source_width == 0 || n.source_height == 0 || n.rect_width == 0 || n.rect_height == 0 ||
      // A page is 256 texels each way; an upload's rectangle lies within the upload.
      n.rect_width > 256 || n.rect_height > 256 ||
      (n.upload ? (n.source_width > VRAM_WIDTH || n.source_height > VRAM_HEIGHT ||
                   n.offset_x >= n.source_width * (16 / n.bits) || n.offset_y >= n.source_height ||
                   n.offset_x + n.rect_width > n.source_width * (16 / n.bits) ||
                   n.offset_y + n.rect_height > n.source_height) :
                  (n.offset_x > 255 || n.offset_y > 255)) ||
      n.palette_first > n.palette_last || n.palette_last >= (n.bits == 4 ? 16u : 256u))
    return false;
  n.texture_hash = std::strtoull(texture, nullptr, 16);
  n.palette_hash = std::strtoull(palette, nullptr, 16);
  *out = n;
  return true;
}

void TextureReplacements::FindTextures(const std::string& dir)
{
  FileSystem::FindResultsArray files;
  FileSystem::FindFiles(dir.c_str(), "*", FILESYSTEM_FIND_FILES | FILESYSTEM_FIND_RECURSIVE, &files);
  size_t texpage_names_unused = 0, names_not_read = 0;
  std::string first_not_read;

  for (FILESYSTEM_FIND_DATA& fd : files)
  {
    // What was written out of the game (dump here, dumps in other packs) is no replacement.
    const bool is_dumped =
      fd.FileName.find(FS_OSPATH_SEPARATOR_STR "dump" FS_OSPATH_SEPARATOR_STR, dir.size()) != std::string::npos ||
      fd.FileName.find(FS_OSPATH_SEPARATOR_STR "dumps" FS_OSPATH_SEPARATOR_STR, dir.size()) != std::string::npos;
    // block-<bits>-<16 hex digits>.<image>: a texture cache block (GetTextureBlock).
    {
      const char* title = std::strrchr(fd.FileName.c_str(), '/');
      title = title ? title + 1 : fd.FileName.c_str();
      // texpage-... or texupload-...: its name kept (HasTexpageNames).
      TexpageName texpage;
      if (ParseTexpageName(title, &texpage) &&
          !is_dumped)
      {
        // Counted either way, so the log can say the setting is what keeps the finder off.
        if (g_settings.texture_replacements.enable_texture_blocks)
        {
          m_texpage_names.push_back(texpage);
          m_texpage_paths.push_back(fd.FileName);
          if (texpage.upload)
            m_texupload_sizes.insert((texpage.source_width << 16) | texpage.source_height);
        }
        else
          texpage_names_unused++;
        continue;
      }
      if (!is_dumped && (StringUtil::Strncasecmp(title, "texpage-", 8) == 0 ||
                         StringUtil::Strncasecmp(title, "texupload-", 10) == 0))
      {
        if (names_not_read++ == 0)
          first_not_read = title;
        continue;
      }
      unsigned bits = 0;
      char hex[17] = {};
      if (g_settings.texture_replacements.enable_texture_blocks &&
          StringUtil::Strncasecmp(title, "block-", 6) == 0 && std::sscanf(title + 6, "%u-%16[0-9a-fA-F]", &bits, hex) == 2 &&
          (bits == 4 || bits == 8 || bits == 15) && std::strlen(hex) == 16 &&
          !is_dumped)
      {
        const uint64_t block_hash = std::strtoull(hex, nullptr, 16);
        m_texture_block_replacements.emplace(TextureBlockKey(bits, block_hash), fd.FileName);
        continue;
      }
    }

    TextureReplacementHash hash;
    ReplacmentType type;
    if (is_dumped || !ParseReplacementFilename(fd.FileName, &hash, &type))
      continue;

    switch (type)
    {
      case ReplacmentType::VRAMWrite:
      {
        if (!g_settings.texture_replacements.enable_vram_write_replacements)
          continue;
        auto it = m_vram_write_replacements.find(hash);
        if (it != m_vram_write_replacements.end())
        {
          Log_WarningPrintf("Duplicate VRAM write replacement: '%s' and '%s'", it->second.c_str(), fd.FileName.c_str());
          continue;
        }

        m_vram_write_replacements.emplace(hash, std::move(fd.FileName));
      }
      break;
    }
  }

  Log_InfoPrintf("Found %zu replacement VRAM writes and %zu texture blocks for '%s' in '%s'%s (texture blocks %s, VRAM "
                 "write replacements %s)",
                 m_vram_write_replacements.size(), m_texture_block_replacements.size(), m_game_id.c_str(), dir.c_str(),
                 path_is_directory(dir.c_str()) ? "" : ", a folder that is not there",
                 g_settings.texture_replacements.enable_texture_blocks ? "on" : "off",
                 g_settings.texture_replacements.enable_vram_write_replacements ? "on" : "off");
  if (names_not_read > 0)
    Log_WarningPrintf("%zu pictures in the pack have names of a kind that is not read, the first '%s'", names_not_read,
                      first_not_read.c_str());
  if (texpage_names_unused > 0)
    Log_WarningPrintf("Texpage hash finder: %zu texpage- and texupload- names in the pack, not shown while texture blocks "
                      "(\"HD Texture Packs\") are off",
                      texpage_names_unused);
}

const TextureReplacementTexture* TextureReplacements::LoadTexture(const std::string& filename)
{
  auto it = m_texture_cache.find(filename);
  if (it != m_texture_cache.end())
    return &it->second;

  if (m_failed_files.count(filename))
    return nullptr;

  Common::RGBA8Image image;
  if (!Common::LoadImageFromFile(&image, filename.c_str()))
  {
    Log_ErrorPrintf("Failed to load '%s' (PNG, JPEG, TGA and BMP pictures are read)", filename.c_str());
    m_failed_files.insert(filename);
    return nullptr;
  }

  Log_InfoPrintf("Loaded '%s': %ux%u", filename.c_str(), image.GetWidth(), image.GetHeight());
  it = m_texture_cache.emplace(filename, std::move(image)).first;
  return &it->second;
}

void TextureReplacements::PreloadTextures()
{
  const Common::Timer::Value update_interval = Common::Timer::ConvertSecondsToValue(1.0);
  Common::Timer::Value last_update_time = Common::Timer::GetValue();
  uint32_t num_textures_loaded = 0;
  const uint32_t total_textures = static_cast<uint32_t>(m_vram_write_replacements.size() +
                                                        m_texture_block_replacements.size() + m_texpage_paths.size());

#define UPDATE_PROGRESS()                                                                                              \
  if ((Common::Timer::GetValue() - last_update_time) >= update_interval)                                              \
  {                                                                                                                    \
    g_host_interface->DisplayLoadingScreen("Preloading replacement textures...", 0, static_cast<int>(total_textures),  \
                                           static_cast<int>(num_textures_loaded));                                     \
    last_update_time = Common::Timer::GetValue();                                                                     \
  }

  for (const auto& it : m_vram_write_replacements)
  {
    UPDATE_PROGRESS();

    LoadTexture(it.second);
    num_textures_loaded++;
  }

  // Pictures of blocks and texpages, as many as fit: a whole pack unpacked can be larger than the memory.
  constexpr size_t MAX_PRELOADED_BYTES = 256u * 1024u * 1024u;
  size_t bytes = 0;
  for (const auto& it : m_texture_cache)
    bytes += static_cast<size_t>(it.second.GetByteStride()) * it.second.GetHeight();
  std::vector<const std::string*> pictures;
  for (const auto& it : m_texture_block_replacements)
    pictures.push_back(&it.second);
  for (const std::string& path : m_texpage_paths)
    pictures.push_back(&path);
  size_t pictures_loaded = 0;
  for (const std::string* path : pictures)
  {
    if (bytes >= MAX_PRELOADED_BYTES)
      break;
    UPDATE_PROGRESS();

    const bool kept = m_texture_cache.count(*path) != 0;
    if (const TextureReplacementTexture* picture = LoadTexture(*path); picture && !kept)
      bytes += static_cast<size_t>(picture->GetByteStride()) * picture->GetHeight();
    num_textures_loaded++;
    pictures_loaded++;
  }
  if (!pictures.empty())
    Log_InfoPrintf("Preloaded %zu of %zu pictures of texture blocks and texpages (%zu MB)", pictures_loaded,
                   pictures.size(), bytes >> 20);

#undef UPDATE_PROGRESS
}
