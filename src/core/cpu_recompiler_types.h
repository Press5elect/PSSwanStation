#pragma once
#include "common/platform.h"
#include "cpu_types.h"


// We need to include windows.h before xbyak does..

#define XBYAK_NO_OP_NAMES 1
#include "xbyak.h"


namespace CPU {

namespace Recompiler {

class CodeGenerator;
class RegisterCache;

enum RegSize : uint8_t
{
  RegSize_8,
  RegSize_16,
  RegSize_32,
  RegSize_64,
};

enum class Condition : uint8_t
{
  Always,
  NotEqual,
  Equal,
  Overflow,
  Greater,
  GreaterEqual,
  LessEqual,
  Less,
  Negative,
  PositiveOrZero,
  Above,      // unsigned variant of Greater
  AboveEqual, // unsigned variant of GreaterEqual
  Below,      // unsigned variant of Less
  BelowEqual, // unsigned variant of LessEqual

  NotZero,
  Zero
};


using HostReg = unsigned;
using CodeEmitter = Xbyak::CodeGenerator;
using LabelType = Xbyak::Label;
constexpr uint32_t HostReg_Count = 16;
constexpr HostReg HostReg_Invalid = static_cast<HostReg>(HostReg_Count);
constexpr RegSize HostPointerSize = RegSize_64;

// A reasonable "maximum" number of bytes per instruction.
constexpr uint32_t MAX_NEAR_HOST_BYTES_PER_INSTRUCTION = 128;
constexpr uint32_t MAX_FAR_HOST_BYTES_PER_INSTRUCTION = 256;
/// What a block needs besides its instructions (entry, exits, links): short blocks are mostly this.
constexpr uint32_t MAX_HOST_BYTES_PER_BLOCK = 4096;

// Alignment of code stoarge.
constexpr uint32_t CODE_STORAGE_ALIGNMENT = 4096;

// ABI selection
#if defined(__linux__) || defined(__FreeBSD__)
#define ABI_SYSV 1
#else
#error Unknown ABI.
#endif


struct LoadStoreBackpatchInfo
{
  void* host_pc;            // pointer to instruction which will fault
  void* host_slowmem_pc;    // pointer to slowmem callback code
  uint32_t host_code_size;       // size of the fastmem load as well as the add for cycles
  HostReg address_host_reg; // register containing the guest address to load/store
  HostReg value_host_reg;   // register containing the source/destination
  PhysicalMemoryAddress guest_pc;
  uint32_t fault_count;
};

} // namespace Recompiler

} // namespace CPU
