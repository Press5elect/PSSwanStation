/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Press5elect
 *
 * PSSwanStation - the graphics driver's wait for the GPU (radv_ps5_queue_wait_seq as it stands in the driver;
 * run.sh cuts it out into wait.c) against a clock of the test's own: a sleep moves it on by what was asked for
 * and what the system adds, so a run says the same on every machine. For waits of 1 to 33 ms: how long after
 * the GPU was done they end, how much of the time the processor was free, and that none ends before it. */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define p_atomic_read(p) __atomic_load_n(p, __ATOMIC_ACQUIRE)
#define p_atomic_set(p, v) __atomic_store_n(p, v, __ATOMIC_RELEASE)
#define MIN2(a, b) ((a) < (b) ? (a) : (b))
#define CLAMP(x, low, high) ((x) < (low) ? (low) : (x) > (high) ? (high) : (x))
typedef int once_flag;
#define ONCE_FLAG_INIT 0
static void call_once(once_flag *flag, void (*call)(void))
{
   if (!*flag)
      *flag = 1, call();
}
static long debug_get_num_option(const char *name, long otherwise)
{
   const char *value = getenv(name);
   return value ? atol(value) : otherwise;
}

static uint64_t clock_ns, slept_ns, late_ns, done_at;
static bool wrong;
static int64_t os_time_get_nano(void)
{
   clock_ns += 30;
   return (int64_t)clock_ns;
}
static void radv_ps5_sleep_us(unsigned microseconds)
{
   const uint64_t lasts = microseconds * UINT64_C(1000) + late_ns;
   clock_ns += lasts;
   slept_ns += lasts;
}
struct radv_ps5_queue {
   uint64_t seq;
};
static uint64_t radv_ps5_queue_poll(struct radv_ps5_queue *queue)
{
   clock_ns += 200; /* the marker's line is read from memory */
   return clock_ns >= done_at ? queue->seq : queue->seq - 1;
}

#include "wait.c"

int main(void)
{
   static const unsigned lengths_us[] = {1000, 2000, 3000, 4000, 8000, 16000, 33000};
   static const unsigned lates_us[] = {5, 60, 200};
   struct radv_ps5_queue queue = {.seq = 10};
   for (unsigned l = 0; l < 3; l++) {
      late_ns = lates_us[l] * UINT64_C(1000);
      printf("the system's sleeps last %u us longer than asked for:\n", lates_us[l]);
      for (unsigned i = 0; i < sizeof(lengths_us) / sizeof(lengths_us[0]); i++) {
         uint64_t over = 0, worst = 0, total = 0;
         slept_ns = 0;
         for (unsigned run = 0; run < 1000; run++) {
            const uint64_t begin = clock_ns;
            done_at = begin + lengths_us[i] * UINT64_C(1000) + run * 997;
            wrong |= !radv_ps5_queue_wait_seq(&queue, 10, UINT64_MAX) || clock_ns < done_at;
            over += clock_ns - done_at;
            worst = clock_ns - done_at > worst ? clock_ns - done_at : worst;
            total += clock_ns - begin;
         }
         printf("  %5u us: ends %4" PRIu64 " us late, %4" PRIu64 " at most; the processor is free for %2" PRIu64 "%%\n",
                lengths_us[i], over / 1000000, worst / 1000, slept_ns * 100 / total);
         /* A sleep is a sixteenth of the wait at most, and as late as the system is. */
         const uint64_t allowed = (lengths_us[i] + 1000) * UINT64_C(1000) / 14 + late_ns + 60000;
         if (worst > allowed) {
            printf("  FAILED: more than %" PRIu64 " us\n", allowed / 1000);
            wrong = true;
         }
      }
   }
   /* A wait with an end comes back at it, and says that the GPU was not done. */
   const uint64_t end = clock_ns + 5000000;
   done_at = UINT64_MAX;
   if (radv_ps5_queue_wait_seq(&queue, 10, end) || clock_ns < end || clock_ns > end + 300000) {
      printf("FAILED: a wait of 5 ms at most\n");
      wrong = true;
   }
   /* A GPU that never gets there is given up after ten seconds. */
   const uint64_t begin = clock_ns;
   if (radv_ps5_queue_wait_seq(&queue, 10, UINT64_MAX) || clock_ns - begin < UINT64_C(10000000000) ||
       clock_ns - begin > UINT64_C(10100000000)) {
      printf("FAILED: a GPU that hangs\n");
      wrong = true;
   }
   printf("%s\n", wrong ? "FAILED" : "all passed");
   return wrong;
}
