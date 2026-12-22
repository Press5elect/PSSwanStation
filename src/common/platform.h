#pragma once

#if defined(__GNUC__) || defined(__clang__)

#if defined(__x86_64__)
#define CPU_X64 1
#elif defined(__i386__)
#define CPU_X86 1
#else
#error Unknown architecture.
#endif

#else

#error Unknown compiler.

#endif
