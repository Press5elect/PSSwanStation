#include "page_fault_handler.h"
#include "lockfree.h"
#include "log.h"
#include "platform.h"
#include <cerrno>
#include <cstring>
Log_SetChannel(Common::PageFaultHandler);

#if defined(__linux__)
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#define USE_SIGSEGV 1
#elif defined(__FreeBSD__)
#include <signal.h>
#include <unistd.h>
#define USE_SIGSEGV 1
#if defined(__PROSPERO__)
// PS5: the machine context is the console's (the payload SDK fork places
// uc_mcontext where the console does), and an access to an unmapped page may
// arrive as SIGBUS as well as SIGSEGV.
#include <cerrno>
#include <ucontext.h>
#include <ps5platform/context.h>
#define USE_SIGBUS 1
#endif
#endif

namespace Common::PageFaultHandler {

/* (callback, owner) pairs; walked lock-free from the fault handler. */
static AtomicPairTable<8> m_handlers;
static thread_local bool s_in_handler;

#if defined(USE_SIGSEGV)
static bool DispatchFault(void* exception_pc, void* exception_address, bool is_write)
{
  return m_handlers.ForEach([&](void* callback, void*) {
    return reinterpret_cast<Callback>(callback)(exception_pc, exception_address, is_write) ==
           HandlerResult::ContinueExecution;
  });
}
#endif

static bool HasHandlers()
{
  return m_handlers.ForEach([](void*, void*) { return true; });
}


#if defined(USE_SIGSEGV)

static struct sigaction s_old_sigsegv_action;
#if defined(USE_SIGBUS)
static struct sigaction s_old_sigbus_action;
#endif

static void SIGSEGVHandler(int sig, siginfo_t* info, void* ctx)
{
#if !defined(__PROSPERO__)
  if ((info->si_code != SEGV_MAPERR && info->si_code != SEGV_ACCERR) || s_in_handler)
    return;
#endif

#if defined(__linux__)
  void* const exception_address = reinterpret_cast<void*>(info->si_addr);

  void* const exception_pc = reinterpret_cast<void*>(static_cast<ucontext_t*>(ctx)->uc_mcontext.gregs[REG_RIP]);
  const bool is_write = (static_cast<ucontext_t*>(ctx)->uc_mcontext.gregs[REG_ERR] & 2) != 0;

#elif defined(__FreeBSD__)

  void* const exception_address = reinterpret_cast<void*>(static_cast<ucontext_t*>(ctx)->uc_mcontext.mc_addr);
  void* const exception_pc = reinterpret_cast<void*>(static_cast<ucontext_t*>(ctx)->uc_mcontext.mc_rip);
  const bool is_write = (static_cast<ucontext_t*>(ctx)->uc_mcontext.mc_err & 2) != 0;

#endif

  if (DispatchFault(exception_pc, exception_address, is_write))
  {
    s_in_handler = false;
    return;
  }

  // call old signal handler
#if !defined(USE_SIGBUS)
  const struct sigaction& sa = s_old_sigsegv_action;
#else
  const struct sigaction& sa = (sig == SIGBUS) ? s_old_sigbus_action : s_old_sigsegv_action;
#endif
  if ((sa.sa_flags & SA_SIGINFO) && sa.sa_sigaction)
    sa.sa_sigaction(sig, info, ctx);
  else if (sa.sa_handler == SIG_DFL)
    signal(sig, SIG_DFL);
  else if (sa.sa_handler == SIG_IGN)
    return;
  else
    sa.sa_handler(sig);
}

uint32_t GetHandlerCodeSize()
{
  return 0;
}

#else

uint32_t GetHandlerCodeSize()
{
  return 0;
}

#endif

bool InstallHandler(const void* owner, void* start_pc, uint32_t code_size, Callback callback)
{
  if (m_handlers.ForEach([owner](void*, void* b) { return b == owner; }))
    return false;

  const bool was_empty = !HasHandlers();

  if (was_empty)
  {
#if defined(USE_SIGSEGV)
    struct sigaction sa = {};
    sa.sa_sigaction = SIGSEGVHandler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGSEGV, &sa, &s_old_sigsegv_action) < 0)
    {
      Log_ErrorPrintf("sigaction(SIGSEGV) failed: %d", errno);
      return false;
    }
#if defined(USE_SIGBUS)
    if (sigaction(SIGBUS, &sa, &s_old_sigbus_action) < 0)
    {
      Log_ErrorPrintf("sigaction(SIGBUS) failed: %d", errno);
      return false;
    }
#endif

#else
    return false;
#endif
  }

  if (!m_handlers.Insert(reinterpret_cast<void*>(callback), const_cast<void*>(owner)))
  {
    Log_ErrorPrint("Too many page fault handlers");
    return false;
  }
  return true;
}

bool RemoveHandler(const void* owner)
{
  if (!m_handlers.Remove([owner](void*, void* b) { return b == owner; }))
    return false;

  if (!HasHandlers())
  {
#if defined(USE_SIGSEGV)
    // restore old signal handler
#if defined(USE_SIGBUS)
    if (sigaction(SIGBUS, &s_old_sigbus_action, nullptr) < 0)
    {
      Log_ErrorPrintf("sigaction(SIGBUS) failed: %d", errno);
      return false;
    }
    s_old_sigbus_action = {};
#endif

    if (sigaction(SIGSEGV, &s_old_sigsegv_action, nullptr) < 0)
    {
      Log_ErrorPrintf("sigaction(SIGSEGV) failed: %d", errno);
      return false;
    }

    s_old_sigsegv_action = {};
#else
    return false;
#endif
  }

  return true;
}

} // namespace Common::PageFaultHandler
