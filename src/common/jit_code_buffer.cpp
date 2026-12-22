#include "jit_code_buffer.h"
#include "align.h"
#include "platform.h"
#include <algorithm>
#include <cstring>
#include <errno.h>
#include <sys/mman.h>

#if defined(__PROSPERO__)
// PS5: executable memory comes from the payload SDK fork's platform layer
// (direct memory, mapped read-write, then given execute: asking for execute
// at map time is refused, and the title's own data cannot be made executable).
#include <ps5platform/exec.h>
#endif



JitCodeBuffer::JitCodeBuffer() = default;

JitCodeBuffer::~JitCodeBuffer()
{
  Destroy();
}

bool JitCodeBuffer::Allocate(uint32_t size /* = 64 * 1024 * 1024 */, uint32_t far_code_size /* = 0 */)
{
  Destroy();

  m_total_size = size + far_code_size;

#if defined(__PROSPERO__)
  // Within 2 GiB of the title's code, so the recompiler's calls into the
  // emulator reach it with 32-bit displacements.
  m_code_ptr = static_cast<uint8_t*>(
    ps5_exec_allocate(m_total_size, reinterpret_cast<uintptr_t>(&ps5_exec_allocate)));
  if (!m_code_ptr)
    return false;
#elif defined(__linux__) || defined(__FreeBSD__)
  int flags = MAP_PRIVATE | MAP_ANONYMOUS;

  m_code_ptr = static_cast<uint8_t*>(mmap(nullptr, m_total_size, PROT_READ | PROT_WRITE | PROT_EXEC, flags, -1, 0));
  if (!m_code_ptr)
    return false;
#else
  return false;
#endif

  m_free_code_ptr = m_code_ptr;
  m_code_size = size;
  m_code_used = 0;

  m_far_code_ptr = static_cast<uint8_t*>(m_code_ptr) + size;
  m_free_far_code_ptr = m_far_code_ptr;
  m_far_code_size = far_code_size;
  m_far_code_used = 0;

  m_old_protection = 0;
  m_owns_buffer = true;
  return true;
}

bool JitCodeBuffer::Initialize(void* buffer, uint32_t size, uint32_t far_code_size /* = 0 */, uint32_t guard_size /* = 0 */)
{
  Destroy();

  if ((far_code_size > 0 && guard_size >= far_code_size) || (far_code_size + (guard_size * 2)) > size)
    return false;

#if defined(__PROSPERO__)
  // A buffer in the title's own image cannot be given execute: the caller
  // falls back to Allocate().
  return false;
#elif defined(__linux__) || defined(__FreeBSD__)
  if (mprotect(buffer, size, PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
    return false;

  if (guard_size > 0)
  {
    uint8_t* guard_at_end = (static_cast<uint8_t*>(buffer) + size) - guard_size;
    if (mprotect(buffer, guard_size, PROT_NONE) != 0 || mprotect(guard_at_end, guard_size, PROT_NONE) != 0)
      return false;
  }

  // reasonable default?
  m_code_ptr = static_cast<uint8_t*>(buffer);
  m_old_protection = PROT_READ | PROT_WRITE;
#else
  m_code_ptr = nullptr;
#endif

  if (!m_code_ptr)
    return false;

  m_total_size = size;
  m_free_code_ptr = m_code_ptr + guard_size;
  m_code_size = size - far_code_size - (guard_size * 2);
  m_code_used = 0;

  m_far_code_ptr = static_cast<uint8_t*>(m_code_ptr) + m_code_size;
  m_free_far_code_ptr = m_far_code_ptr;
  m_far_code_size = far_code_size - guard_size;
  m_far_code_used = 0;

  m_guard_size = guard_size;
  m_owns_buffer = false;
  return true;
}

void JitCodeBuffer::Destroy()
{
  if (m_owns_buffer)
  {
#if defined(__PROSPERO__)
    ps5_exec_release(m_code_ptr);
#elif defined(__linux__) || defined(__FreeBSD__)
    munmap(m_code_ptr, m_total_size);
#endif
  }
  else if (m_code_ptr)
  {
#if defined(__PROSPERO__)
    // never reached: Initialize() refuses on this platform
#else
    mprotect(m_code_ptr, m_total_size, m_old_protection);
#endif
  }

  m_code_ptr = nullptr;
  m_free_code_ptr = nullptr;
  m_code_size = 0;
  m_code_reserve_size = 0;
  m_code_used = 0;
  m_far_code_ptr = nullptr;
  m_free_far_code_ptr = nullptr;
  m_far_code_size = 0;
  m_far_code_used = 0;
  m_total_size = 0;
  m_guard_size = 0;
  m_old_protection = 0;
  m_owns_buffer = false;
}

void JitCodeBuffer::ReserveCode(uint32_t size)
{
  m_code_reserve_size += size;
  m_free_code_ptr += size;
  m_code_size -= size;
}

void JitCodeBuffer::CommitCode(uint32_t length)
{
  if (length == 0)
    return;


  m_free_code_ptr += length;
  m_code_used += length;
}

void JitCodeBuffer::CommitFarCode(uint32_t length)
{
  if (length == 0)
    return;


  m_free_far_code_ptr += length;
  m_far_code_used += length;
}

void JitCodeBuffer::Reset()
{
  /* Nothing allocated when running the interpreter. */
  if (!m_code_ptr)
    return;

  WriteProtect(false);

  m_free_code_ptr = m_code_ptr + m_guard_size + m_code_reserve_size;
  m_code_used = 0;
  std::memset(m_free_code_ptr, 0, m_code_size);
  FlushInstructionCache(m_free_code_ptr, m_code_size);

  if (m_far_code_size > 0)
  {
    m_free_far_code_ptr = m_far_code_ptr;
    m_far_code_used = 0;
    std::memset(m_free_far_code_ptr, 0, m_far_code_size);
    FlushInstructionCache(m_free_far_code_ptr, m_far_code_size);
  }

  WriteProtect(true);
}

void JitCodeBuffer::Align(uint32_t alignment, uint8_t padding_value)
{
  const uint32_t num_padding_bytes =
    std::min(static_cast<uint32_t>(Common::AlignUpPow2(reinterpret_cast<uintptr_t>(m_free_code_ptr), alignment) -
                              reinterpret_cast<uintptr_t>(m_free_code_ptr)),
             GetFreeCodeSpace());
  std::memset(m_free_code_ptr, padding_value, num_padding_bytes);
  m_free_code_ptr += num_padding_bytes;
  m_code_used += num_padding_bytes;
}

void JitCodeBuffer::FlushInstructionCache(void* address, uint32_t size)
{
#if defined(__GNUC__) || defined(__clang__)
  __builtin___clear_cache(reinterpret_cast<char*>(address), reinterpret_cast<char*>(address) + size);
#else
#error Unknown platform.
#endif
}

