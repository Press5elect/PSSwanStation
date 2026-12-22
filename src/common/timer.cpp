#include "timer.h"
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

namespace Common {


Timer::Value Timer::GetValue(void)
{
  struct timespec tv;
  clock_gettime(CLOCK_MONOTONIC, &tv);
  return ((Value)tv.tv_nsec + (Value)tv.tv_sec * 1000000000);
}

Timer::Value Timer::ConvertSecondsToValue(double s)
{
  return static_cast<Value>(s * 1000000000.0);
}


} // namespace Common
