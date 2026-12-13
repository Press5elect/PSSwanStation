/* PSSwanStation - the Sinden aim test's program, run in place of the BIOS.
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Shows a 320x240 picture (a GunCon needs one to measure where it points)
 * and reads the controller in port 1 with command 0x42 at the baud rate games
 * use, forever. RAM[0x100] holds the last reply (a GunCon: 0x63 0x5A, its
 * buttons, low byte first, active low, then X and Y, each low byte first),
 * RAM[0] counts the reads. */
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;

#define IO8(a) (*(volatile u8*)(0xBF800000u + (a)))
#define IO16(a) (*(volatile u16*)(0xBF800000u + (a)))
#define RAM8(a) (*(volatile u8*)(0xA0000000u + (a)))
#define RAM32(a) (*(volatile u32*)(0xA0000000u + (a)))

#define JOY_DATA 0x1040
#define JOY_STAT 0x1044
#define JOY_MODE 0x1048
#define JOY_CTRL 0x104A
#define JOY_BAUD 0x104E

#define CTRL_TXEN 0x0001u
#define CTRL_SELECT 0x0002u
#define CTRL_ACK 0x0010u
#define CTRL_PORT2 0x2000u

#define STAT_RX_READY 0x0002u
#define STAT_ACK_LOW 0x0080u

#define RESPONSE_BYTES 9
#define CARD_BYTES 16
#define GAME_BAUD 0x0088

static void delay(u32 n)
{
  u32 i;
  for (i = 0; i < n; i++)
  {
    __asm__ volatile("nop");
  }
}

/* Sends one byte and returns the reply; *acked is nonzero when the device acknowledged it. */
static u8 exchange(u8 out, u32* acked)
{
  u32 i;
  u8 in;

  IO8(JOY_DATA) = out;
  for (i = 0; i < 200000u && !(IO16(JOY_STAT) & STAT_RX_READY); i++)
  {
  }
  in = IO8(JOY_DATA);

  *acked = 0;
  for (i = 0; i < 2000u; i++)
  {
    if (IO16(JOY_STAT) & STAT_ACK_LOW)
    {
      *acked = 1;
      break;
    }
  }
  return in;
}

#define IO32(a) (*(volatile u32*)(0xBF800000u + (a)))
#define GP0(v) (IO32(0x1810) = (v))
#define GP1(v) (IO32(0x1814) = (v))

/* -DSLOT2: the second controller port (JOY_CTRL bit 13 picks the slot). */
#ifdef SLOT2
#define CTRL_SLOT 0x2000u
#else
#define CTRL_SLOT 0u
#endif

static void poll_port0(void)
{
  const u16 ctrl = (u16)(CTRL_TXEN | CTRL_SELECT | CTRL_SLOT);
  u32 i, acked;
  u8 reply;

  IO16(JOY_CTRL) = (u16)(ctrl | CTRL_ACK);
  delay(200);

  exchange(0x01, &acked);
  for (i = 0; i < RESPONSE_BYTES && acked; i++)
  {
    reply = exchange(i == 0 ? 0x42 : 0x00, &acked);
    RAM8(0x100 + i) = reply;
    IO16(JOY_CTRL) = (u16)(ctrl | CTRL_ACK);
  }

  IO16(JOY_CTRL) = 0;
  delay(100);
}

void test_main(void)
{
  u32 i;

  GP1(0x00000000u);
  GP1(0x08000001u); /* 320x240, NTSC, 15-bit */
  GP1(0x05000000u);
  GP1(0x06C60260u);
  GP1(0x07040010u);
  GP0(0xE1000400u); /* draw to the displayed area */
  GP0(0xE3000000u);
  GP0(0xE4000000u | (239u << 10) | 319u);
  GP0(0xE5000000u);
  GP0(0x02404040u); /* fill it grey */
  GP0(0x00000000u);
  GP0((240u << 16) | 320u);
  GP1(0x03000000u);

  IO16(JOY_MODE) = 0x000D;
  IO16(JOY_BAUD) = GAME_BAUD;
  RAM32(0) = 0;
  for (i = 0; i < RESPONSE_BYTES; i++)
    RAM8(0x100 + i) = 0xEE;

  for (;;)
  {
    poll_port0();
    RAM32(0) = RAM32(0) + 1;
    delay(20000);
  }
}
