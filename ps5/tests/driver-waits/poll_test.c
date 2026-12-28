/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Press5elect
 * After Cemu-PS5's ps5/tests/driver/queue_poll_test.c (Press5elect).
 *
 * PSSwanStation - how far the driver says the GPU is, while another thread submits: radv_ps5_queue_poll as it stands in the
 * driver (run.sh cuts it out into poll.c). "The GPU is done" said too early gives memory away that the
 * GPU still reads, and once said it holds for every later submission. */
#include <inttypes.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define p_atomic_read(p) __atomic_load_n(p, __ATOMIC_ACQUIRE)
#define p_atomic_set(p, v) __atomic_store_n(p, v, __ATOMIC_RELEASE)
static uint64_t p_atomic_cmpxchg_(uint64_t *p, uint64_t old, uint64_t new)
{
   __atomic_compare_exchange_n(p, &old, new, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
   return old;
}
#define p_atomic_cmpxchg p_atomic_cmpxchg_

struct radv_ps5_queue {
   volatile uint32_t *marker;
   uint64_t submitted_seq, completed_seq;
};

/* The driver evicts the marker's line before it reads it: the place where the polling thread is held up here. */
static void (*held_up)(void);
static void radv_ps5_cpu_flush(const void *address, size_t bytes)
{
   (void)address, (void)bytes;
   if (held_up)
      held_up();
}

#include "poll.c"

static volatile uint32_t marker;
static struct radv_ps5_queue queue = {.marker = &marker};
static int failed;

static void check(bool ok, const char *what, uint64_t got)
{
   printf("%s: %s (%" PRIu64 ")\n", what, ok ? "ok" : "FAILED", got);
   failed |= !ok;
}

static void at(uint64_t submitted, uint64_t completed)
{
   queue.submitted_seq = submitted;
   queue.completed_seq = completed;
   marker = (uint32_t)completed;
}

static void another_submission_runs(void)
{
   p_atomic_set(&queue.submitted_seq, queue.submitted_seq + 1);
   marker = (uint32_t)queue.submitted_seq;
}

static uint64_t real_submitted;
static bool stop;
static void *submitter(void *unused)
{
   (void)unused;
   while (!p_atomic_read(&stop)) {
      p_atomic_set(&queue.submitted_seq, real_submitted + 1);
      real_submitted++;
      marker = (uint32_t)real_submitted;
   }
   return NULL;
}

int main(void)
{
   at(100, 97);
   uint64_t got = radv_ps5_queue_poll(&queue);
   check(got == 97, "the marker's submission", got);

   at(UINT64_C(0x100000002), UINT64_C(0xfffffffe));
   got = radv_ps5_queue_poll(&queue);
   check(got == UINT64_C(0xfffffffe), "the low 32 bits went round, the GPU not yet", got);

   at(100, 100);
   held_up = another_submission_runs;
   got = radv_ps5_queue_poll(&queue);
   check(got == 100 || got == 101, "a submission made and run while the poll was held up", got);
   held_up = NULL;
   p_atomic_set(&queue.submitted_seq, queue.submitted_seq + 5);
   got = radv_ps5_queue_poll(&queue);
   check(got == 101, "five more submissions the GPU has not run", got);

   at(1000, 1000);
   real_submitted = 1000;
   pthread_t thread;
   pthread_create(&thread, NULL, submitter, NULL);
   uint64_t early = 0;
   for (int i = 0; i < 20000000 && !early; i++) {
      got = radv_ps5_queue_poll(&queue);
      if (got > p_atomic_read(&queue.submitted_seq))
         early = got;
   }
   p_atomic_set(&stop, true);
   pthread_join(thread, NULL);
   check(!early, "never past what was submitted, 20 million polls beside a submitting thread", early);
   printf("%s\n", failed ? "FAILED" : "all passed");
   return failed;
}
