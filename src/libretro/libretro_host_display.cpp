#include "libretro_host_display.h"
#include "common/align.h"
#include "core/host_interface.h"
#include <array>
#include <cstring>
#include <libretro.h>
#include <tuple>
static retro_pixel_format GetRetroPixelFormat(HostDisplayPixelFormat format)
{
  switch (format)
  {
    case HostDisplayPixelFormat::BGRA8:
      return RETRO_PIXEL_FORMAT_XRGB8888;

    case HostDisplayPixelFormat::RGB565:
      return RETRO_PIXEL_FORMAT_RGB565;

    case HostDisplayPixelFormat::RGBA5551:
      return RETRO_PIXEL_FORMAT_0RGB1555;

    default:
      break;
  }
  return RETRO_PIXEL_FORMAT_UNKNOWN;
}

LibretroHostDisplay::LibretroHostDisplay()
{
#ifdef SWANSTATION_STANDALONE
  // The title takes any: with this one, movies keep their 24-bit colours.
  retro_pixel_format pf = RETRO_PIXEL_FORMAT_XRGB8888;
#else
  retro_pixel_format pf = RETRO_PIXEL_FORMAT_RGB565;
#endif
  if (g_retro_environment_callback(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &pf))
    m_current_pixel_format = pf;
}

LibretroHostDisplay::~LibretroHostDisplay() = default;

bool LibretroHostDisplay::CheckPixelFormat(retro_pixel_format new_format)
{
  if (new_format == RETRO_PIXEL_FORMAT_UNKNOWN || m_current_pixel_format == new_format)
    return true;

  if (!g_retro_environment_callback(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &new_format))
    return false;

  if (!g_host_interface_storage.UpdateSystemAVInfo(false))
    return false;

  m_current_pixel_format = new_format;
  return true;
}

HostDisplay::RenderAPI LibretroHostDisplay::GetRenderAPI() const
{
  return RenderAPI::None;
}

void* LibretroHostDisplay::GetRenderDevice() const
{
  return nullptr;
}

void* LibretroHostDisplay::GetRenderContext() const
{
  return nullptr;
}

bool LibretroHostDisplay::CreateRenderDevice(const WindowInfo& wi, std::string_view adapter_name, bool debug_device,
                                             bool threaded_presentation)
{
  m_window_info = wi;
  return true;
}

bool LibretroHostDisplay::InitializeRenderDevice(std::string_view shader_cache_directory, bool debug_device,
                                                 bool threaded_presentation)
{
  return true;
}

void LibretroHostDisplay::DestroyRenderDevice()
{
  ClearSoftwareCursor();
}

bool LibretroHostDisplay::CreateResources()
{
  return true;
}

void LibretroHostDisplay::DestroyResources() {}

bool LibretroHostDisplay::ChangeRenderWindow(const WindowInfo& wi)
{
  m_window_info = wi;
  return true;
}

void LibretroHostDisplay::ResizeRenderWindow(int32_t new_window_width, int32_t new_window_height)
{
  m_window_info.surface_width = new_window_width;
  m_window_info.surface_height = new_window_height;
}

std::unique_ptr<HostDisplayTexture> LibretroHostDisplay::CreateTexture(uint32_t width, uint32_t height, uint32_t layers, uint32_t levels,
                                                                       uint32_t samples, HostDisplayPixelFormat format,
                                                                       const void* data, uint32_t data_stride,
                                                                       bool dynamic)
{
  return nullptr;
}

bool LibretroHostDisplay::SupportsDisplayPixelFormat(HostDisplayPixelFormat format) const
{
  // For when we can change the pixel format.
  // return (GetRetroPixelFormat(format) != RETRO_PIXEL_FORMAT_UNKNOWN);
  return (GetRetroPixelFormat(format) == m_current_pixel_format);
}

bool LibretroHostDisplay::BeginSetDisplayPixels(HostDisplayPixelFormat format, uint32_t width, uint32_t height, void** out_buffer,
                                                uint32_t* out_pitch)
{
  const retro_pixel_format retro_pf = GetRetroPixelFormat(format);
  if (!CheckPixelFormat(retro_pf))
    return false;

  const uint32_t full_width = (static_cast<uint32_t>(m_display_active_left) + static_cast<uint32_t>(m_display_width - m_display_active_left - m_display_active_width) + width);
  const uint32_t full_height = (static_cast<uint32_t>(m_display_active_top) + static_cast<uint32_t>(m_display_height - m_display_active_top - m_display_active_height) + height);
  m_software_fb.data = nullptr;
  m_software_fb.width = full_width;
  m_software_fb.height = full_height;
  m_software_fb.pitch = 0;
  m_software_fb.format = RETRO_PIXEL_FORMAT_UNKNOWN;
  m_software_fb.access_flags = RETRO_MEMORY_ACCESS_WRITE;
  m_software_fb.memory_flags = 0;
  const uint32_t pixel_size = GetDisplayPixelFormatSize(format);

  if (g_retro_environment_callback(RETRO_ENVIRONMENT_GET_CURRENT_SOFTWARE_FRAMEBUFFER, &m_software_fb) &&
      m_software_fb.format == retro_pf)
  {
    const uint32_t active_left = static_cast<uint32_t>(m_display_active_left);
    const uint32_t active_right = static_cast<uint32_t>(m_display_width - m_display_active_left - m_display_active_width);
    const uint32_t active_top = static_cast<uint32_t>(m_display_active_top);
    const uint32_t active_bottom = static_cast<uint32_t>(m_display_height - m_display_active_top - m_display_active_height);
    const uint32_t pitch = static_cast<uint32_t>(m_software_fb.pitch);
    uint8_t* pixel_start = reinterpret_cast<uint8_t*>(m_software_fb.data);

    if (active_top > 0)
    {
      std::memset(pixel_start, 0, pixel_size * active_top * pitch);
      pixel_start += pixel_size * active_top * pitch;
    }

    if (active_left > 0 || active_right > 0)
    {
      const uint32_t left_pixel_size = pixel_size * active_left;
      const uint32_t right_pixel_size = pixel_size * active_right;
      uint8_t* pixel_end = pixel_start + ((active_left + width) * pixel_size);
      for (uint32_t i = 0; i < height; i++)
      {
        std::memset(pixel_start, 0, left_pixel_size);
        std::memset(pixel_end, 0, right_pixel_size);
        pixel_start += pitch;
        pixel_end += pitch;
      }
    }

    if (active_bottom > 0)
      std::memset(pixel_start, 0, pixel_size * active_bottom * pitch);

    m_frame_buffer_pitch = m_software_fb.pitch;
    SetDisplayTexture(m_software_fb.data, format, m_software_fb.width, m_software_fb.height, 0, 0, m_software_fb.width,
                      m_software_fb.height);
    *out_buffer = reinterpret_cast<uint8_t*>(m_software_fb.data) + (active_left * pixel_size) + (active_top * pitch);
    *out_pitch = static_cast<uint32_t>(m_software_fb.pitch);
    return true;
  }

  const uint32_t pitch = Common::AlignUpPow2(full_width * GetDisplayPixelFormatSize(format), 4);
  const uint32_t required_size = full_height * pitch;
  if (m_frame_buffer.size() != (required_size / 4))
  {
    m_frame_buffer.clear();
    m_frame_buffer.resize(required_size / 4);
  }

  m_frame_buffer_pitch = pitch;
  SetDisplayTexture(m_frame_buffer.data(), format, full_width, full_height, 0, 0, full_width, full_height);
  *out_buffer = reinterpret_cast<uint8_t*>(m_frame_buffer.data()) + (static_cast<uint32_t>(m_display_active_top) * pitch) + (static_cast<uint32_t>(m_display_active_left) * pixel_size);
  *out_pitch = pitch;
  return true;
}

void LibretroHostDisplay::EndSetDisplayPixels()
{
  // noop
}

bool LibretroHostDisplay::Render()
{
  if (HasDisplayTexture())
  {
    // When the frontend has cleared RETRO_AV_ENABLE_VIDEO for this frame
    // (single-instance runahead skip frame, fast-forward, etc.), suppress
    // the refresh callback. The HW renderers' GPU state has already been
    // produced and remains intact for the next live frame; the SW
    // renderer's framebuffer pointer (m_software_fb.data) is owned by
    // the frontend and we still need to clear our handle below so the
    // next frame's SetDisplayTexture replaces it cleanly.
    if (!g_retro_skip_video_this_frame)
      g_retro_video_refresh_callback(m_display_texture_handle, m_display_texture_view_width,
                                     m_display_texture_view_height, m_frame_buffer_pitch);

    if (m_display_texture_handle == m_software_fb.data)
      ClearDisplayTexture();
  }
  else if (!g_retro_skip_video_this_frame)
  {
    // The display is off: a black picture, of the size it has when on.
    const uint32_t pixel_size = (m_current_pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) ? 4 : 2;
    const uint32_t pitch = Common::AlignUpPow2(static_cast<uint32_t>(m_display_width) * pixel_size, 4);
    if (IsDisplayBlank() && m_display_width > 0 && m_display_height > 0)
    {
      m_frame_buffer.assign((pitch * static_cast<uint32_t>(m_display_height)) / 4, 0);
      g_retro_video_refresh_callback(m_frame_buffer.data(), static_cast<unsigned>(m_display_width),
                                     static_cast<unsigned>(m_display_height), pitch);
    }
    else
    {
      g_retro_video_refresh_callback(nullptr, 0, 0, 0);
    }
  }

  return true;
}
