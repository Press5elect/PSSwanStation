/* PSSwanStation - renderer tests against pictures of a console's video memory.
 *
 * MODE 0..3 draw what four programs of JaCzekanski's ps1-tests draw
 * (github.com/JaCzekanski/ps1-tests, MIT): gpu/vram-to-vram-overlap,
 * gpu/texture-flip, gpu/uv-interpolation and gpu/clut-cache, whose authors published the
 * console's own video memory after each. console.sh compares ours with it.
 *
 * MODE 16 and up is a random run of fills, uploads, copies and rectangles all
 * over video memory (the bits of MODE below pick which), the same for
 * the software and the hardware renderer, whose results must agree.
 *
 * SPDX-FileCopyrightText: 2026 Press5elect
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
typedef unsigned int u32;

__attribute__((section(".params"))) const volatile u32 param_seed = 1;
__attribute__((section(".params"))) const volatile u32 param_mode = 0;

#define IO32(a) (*(volatile u32 *)(0xBF800000u + (a)))
#define GP0(v) (IO32(0x1810) = (v))
#define GP1(v) (IO32(0x1814) = (v))

#define STRESS_MASK 1u /* the mask bit set and checked */
#define STRESS_DRAW 2u /* rectangles, some textured from anywhere */
#define STRESS_WRAP 4u /* transfers over the edges of video memory */
#define STRESS_NEAR 8u /* copies onto or beside themselves */
#define STRESS_PALETTE 32u /* with DRAW: 4- and 8-bit textures, their palettes written over */
#define STRESS_POLYGON 128u /* with DRAW: textured triangles and quads for the rectangles */
#define STRESS_EDGE 64u /* with DRAW: texture pages that go on at the left edge, which is written over */

static u32 rng_state;

static u32 rng(void)
{
	rng_state = rng_state * 1103515245u + 12345u;
	return rng_state >> 8;
}

static void wait_gpu(void)
{
	u32 i;
	for (i = 0; i < 1000000u && !(IO32(0x1814) & 0x04000000u); i++)
	{
	}
}

static u32 xy(int x, int y)
{
	return ((u32)y << 16) | ((u32)x & 0xFFFFu);
}

static void fill(int x, int y, int w, int h, u32 bgr)
{
	GP0(0x02000000u | bgr);
	GP0(xy(x, y));
	GP0(xy(w, h));
	wait_gpu();
}

static void copy(int sx, int sy, int dx, int dy, int w, int h)
{
	GP0(0x80000000u);
	GP0(xy(sx, sy));
	GP0(xy(dx, dy));
	GP0(xy(w, h));
	wait_gpu();
}

static void put(int x, int y, u32 v)
{
	GP0(0xA0000000u);
	GP0(xy(x, y));
	GP0(xy(1, 1));
	GP0(v);
	wait_gpu();
}

static void overlap(void)
{
	static const int sizes[7] = {2, 8, 15, 16, 16, 16, 16};
	int t, i, x, y;
	for (t = 0; t < 7; t++)
	{
		for (i = 1; i <= 21; i++)
		{
			for (y = 0; y < sizes[t]; y++)
				for (x = 0; x < sizes[t]; x++)
					put(i * 42 + 4 + x, t * 42 + 4 + y, (u32)(y * 64 + x * 2));
		}
	}
	for (t = 0; t < 7; t++)
	{
		const int ox = (t == 4 || t == 6), oy = (t == 5 || t == 6);
		i = 1;
		for (y = -1; y <= 1; y++)
		{
			for (x = -3; x <= 3; x++, i++)
			{
				const int sx = ox + i * 42 + 4, sy = oy + t * 42 + 4;
				copy(sx, sy, sx + x, sy + y, sizes[t], sizes[t]);
			}
		}
	}
}

static void flip_rect(u32 flip, int x, int y, int w, int h)
{
	GP0(0xE1000000u | 0x400u | (2u << 7) | (640u / 64u) | (flip << 12));
	GP0(0x64808080u);
	GP0(xy(x, y));
	GP0(0);
	GP0(xy(w, h));
	wait_gpu();
}

static void flip_quad(u32 flip, int x, int y, int s)
{
	GP0(0x2C808080u);
	GP0(xy(x, y));
	GP0(0);
	GP0(xy(x + s, y));
	GP0((((2u << 7) | (640u / 64u) | (flip << 12)) << 16) | (u32)s);
	GP0(xy(x, y + s));
	GP0((u32)s << 8);
	GP0(xy(x + s, y + s));
	GP0(((u32)s << 8) | (u32)s);
	wait_gpu();
}

static void texture_flip(void)
{
	u32 i;
	fill(0, 0, 1023, 511, 0xFFFFFFu);
	fill(1008, 0, 16, 511, 0xFFFFFFu);
	GP0(0xA0000000u);
	GP0(xy(640, 0));
	GP0(xy(256, 256));
	for (i = 0; i < 0x10000u; i += 2)
		GP0(i | ((i + 1u) << 16));
	wait_gpu();
	flip_rect(0, 0, 0, 256, 256);
	flip_rect(1, 260, 0, 256, 256);
	flip_rect(2, 0, 260, 256, 256);
	flip_rect(3, 260, 260, 256, 256);
	flip_rect(0, 640, 260, 64, 64);
	flip_rect(3, 714, 260, 64, 64);
	flip_quad(0, 640, 334, 64);
	flip_quad(3, 714, 334, 64);
}

static void uv_interpolation(void)
{
	int i, k;
	put(512, 0, 0x001Fu);
	put(513, 0, 0x03E0u);
	GP0(0xE1000400u);
	for (i = 0; i < 256; i++)
	{
		GP0(0x2C808080u);
		GP0(xy(0, i));
		GP0(0);
		GP0(xy(i, i));
		GP0((((2u << 7) | 8u) << 16) | 1u);
		GP0(xy(0, i + 1));
		GP0(0);
		GP0(xy(i, i + 1));
		GP0(1);
		wait_gpu();
	}
	for (k = 0; k < 2; k++)
	{
		const int x = k * 256;
		GP0(0xE1000400u | ((u32)k << 9));
		for (i = 0; i < 256; i++)
		{
			GP0(0x380000FFu);
			GP0(xy(x, 256 + i));
			GP0(0x0000FF00u);
			GP0(xy(x + i, 256 + i));
			GP0(0x000000FFu);
			GP0(xy(x, 257 + i));
			GP0(0x0000FF00u);
			GP0(xy(x + i, 257 + i));
			wait_gpu();
		}
	}
}

static void upload_random(int x, int y, int w, int h)
{
	int i;
	GP0(0xA0000000u);
	GP0(xy(x, y));
	GP0(xy(w, h));
	for (i = 0; i < (w * h + 1) / 2; i++)
	{
		const u32 a = rng(), b = rng();
		GP0((a & 0xFFFFu) | (b << 16));
	}
	wait_gpu();
}

/* 256 halfwords in a row: the numbers from 0 (a palette), or a texture of 8-bit texels made of them. */
static void ramp(int x, int y, int texture)
{
	u32 i;
	GP0(0xA0000000u);
	GP0(xy(x, y));
	GP0(xy(texture ? 128 : 256, 1));
	for (i = 0; i < 256u; i += texture ? 4u : 2u)
		GP0(texture ? (i | ((i + 1u) << 8) | ((i + 2u) << 16) | ((i + 3u) << 24)) : (i | ((i + 1u) << 16)));
	wait_gpu();
}

/* A row of texture 0,1 at 0,y through the palette at clut_x,clut_y; bits 0: 4, 1: 8, 2 and 3: 16. */
static void row(int bits, int y, int clut_x, int clut_y)
{
	GP0(0xE1000400u | ((u32)bits << 7));
	GP0(0x64808080u);
	GP0(xy(0, y));
	GP0(((u32)clut_y << 22) | ((u32)(clut_x / 16) << 16) | (1u << 8));
	GP0(xy(256, 1));
	wait_gpu();
}

static void clut_cache(void)
{
	/* First draw's bits, second's, and what comes between: 1 clear the cache, 2 another palette, 4 other bits set. */
	static const unsigned char t[8][3] = {{1, 1, 0}, {1, 1, 1}, {1, 1, 2}, {0, 1, 0}, {1, 0, 0}, {2, 0, 0}, {3, 1, 0}, {0, 0, 4}};
	int i;
	ramp(0, 1, 1);
	for (i = 0; i < 8; i++)
	{
		const int y = 84 + i * 16;
		ramp(0, y, 0);
		row(t[i][0], y + 2, 0, y);
		fill(0, y, 256, 1, 0xFFFFFFu);
		if (t[i][2] == 1)
			GP0(0x01000000u);
		if (t[i][2] == 4)
			GP0(0xE1000480u);
		row(t[i][1], y + 4, t[i][2] == 2 ? 16 : 0, y);
	}
	/* A palette over the right edge goes on at the left. */
	ramp(960, 244, 0);
	row(1, 246, 960, 244);
}

static void stress(u32 what)
{
	const int wrap = (what & STRESS_WRAP) != 0;
	const int count = (param_seed >> 16) ? (int)(param_seed >> 16) : 600; /* fewer, to find a fault */
	int n;
	/* A noise tile, copied over the whole of video memory. */
	upload_random(0, 0, 64, 64);
	for (n = 64; n < 1024; n *= 2)
		copy(0, 0, n, 0, n, 64);
	for (n = 64; n < 512; n *= 2)
		copy(0, 0, 0, n, 1024, n);
	for (n = 0; n < count; n++)
	{
		const u32 op = rng() % 8u;
		int w = 1 + (int)(rng() % 200u), h = 1 + (int)(rng() % 60u);
		int x = (int)(rng() % (wrap ? 1024u : (u32)(1024 - w)));
		int y = (int)(rng() % (wrap ? 512u : (u32)(512 - h)));
		if ((what & STRESS_EDGE) && op <= 5 && (rng() & 1u))
		{
			w = 1 + (int)(rng() % 60u);
			x = (int)(rng() % 180u);
		}
		if (what & STRESS_MASK)
			GP0(0xE6000000u | (rng() & 3u));
		if (op == 0)
		{
			x &= ~15;
			if ((what & STRESS_PALETTE) && (rng() & 1u))
			{
				x = (int)(rng() & 15u) * 16;
				y = 479 + (int)(rng() & 3u);
				h = 1;
			}
			fill(x, y, w, h, rng() & 0xFFFFFFu);
		}
		else if (op <= 2)
		{
			w = 1 + w / 8;
			h = 1 + h / 4;
			if ((what & STRESS_PALETTE) && (rng() & 1u))
			{
				x = (int)(rng() & 127u);
				y = 479 + (int)(rng() & 3u);
				h = 1;
			}
			upload_random(x, y, w, h);
		}
		else if (op <= 5 || !(what & STRESS_DRAW))
		{
			int sx = (int)(rng() % (wrap ? 1024u : (u32)(1024 - w)));
			int sy = (int)(rng() % (wrap ? 512u : (u32)(512 - h)));
			if (what & STRESS_NEAR)
			{
				sx = x + (int)(rng() % 41u) - 20;
				sy = y + (int)(rng() % 9u) - 4;
				if (wrap)
				{
					sx &= 1023;
					sy &= 511;
				}
				else
				{
					sx = sx < 0 ? 0 : sx > 1024 - w ? 1024 - w : sx;
					sy = sy < 0 ? 0 : sy > 512 - h ? 512 - h : sy;
				}
			}
			else if (!(sx + w <= x || x + w <= sx || sy + h <= y || y + h <= sy) || wrap)
			{
				/* This run is for copies clear of themselves. */
				sy = (y + 256) & 511;
				if (!wrap && sy + h > 512)
					sy = 512 - h;
				if (!wrap && !(sy + h <= y || y + h <= sy))
					continue;
			}
			copy(sx, sy, x, y, w, h);
		}
		else
		{
			/* At the edge the page is kept for some draws: a new one is looked at anew. */
			const int page = (what & STRESS_EDGE) ? 13 + ((n >> 5) % 3) + ((n >> 7) & 1) * 16 : (int)(rng() & 31u);
			const int px = (page & 15) * 64, py = (page >> 4) * 256;
			if (what & STRESS_EDGE)
			{
				if (x < px + 256 - 1024 || x + w > px)
					continue;
				if (py < y + h && y < py + 256)
					y = py ? y & 127 : 256 + (y & 127);
			}
			/* Not from where it draws: that shows the console's texture cache. */
			else if ((px < x + w && x < px + 256) || px + 256 > 1024 || x + w > 1024 || (py < y + h && y < py + 256) || y + h > 512)
				continue;
			if ((what & STRESS_PALETTE) && (rng() & 7u) == 0)
				GP0(0x01000000u);
			GP0(0xE1000400u | (u32)page | (((what & STRESS_PALETTE) ? rng() % 3u : 2u) << 7) | ((rng() & 3u) << 12));
			if (what & STRESS_POLYGON)
			{
				const int corners = 3 + (int)(rng() & 1u);
				int i;
				GP0(corners == 4 ? 0x2D000000u : 0x25000000u); /* raw texture */
				for (i = 0; i < corners; i++)
				{
					/* A quad's corners each near one of the box's own, so that its halves do not overlap. */
					const u32 cx = (corners == 4) ? (u32)(x + ((i & 1) ? w - 1 - (int)(rng() % (u32)(1 + w / 3)) : (int)(rng() % (u32)(1 + w / 3))))
					                              : (u32)x + rng() % (u32)w;
					const u32 cy = (corners == 4) ? (u32)(y + ((i & 2) ? h - 1 - (int)(rng() % (u32)(1 + h / 3)) : (int)(rng() % (u32)(1 + h / 3))))
					                              : (u32)y + rng() % (u32)h;
					GP0(xy((int)cx, (int)cy));
					GP0((rng() & 0xFFFFu) | (i == 1 ? ((u32)page | (2u << 7)) << 16 : 0u));
				}
				wait_gpu();
				continue;
			}
			if (rng() & 1u)
			{
				GP0(0x65000000u); /* raw texture */
				GP0(xy(x, y));
				/* One of a few palettes, two of them over the right edge, kept for some draws. */
				GP0((rng() & 0xFFFFu) |
				    ((what & STRESS_PALETTE) ? ((((rng() & 7u) ? 0u : 56u) + ((n >> 3) & 1u)) | ((480u + ((n >> 4) & 1u)) << 6)) << 16 : 0u));
			}
			else
			{
				GP0(0x60000000u | (rng() & 0xF8F8F8u));
				GP0(xy(x, y));
			}
			GP0(xy(w, h));
			wait_gpu();
		}
	}
}

void test_main(void)
{
	rng_state = (param_seed & 0xFFFFu) * 7919u;
	GP1(0x00000000u);
	GP1(0x08000001u);
	GP1(0x05000000u);
	GP1(0x06C60260u);
	GP1(0x07040010u);
	GP1(0x03000000u);
	GP0(0xE1000400u);
	GP0(0xE2000000u);
	GP0(0xE3000000u);
	GP0(0xE4000000u | (511u << 10) | 1023u);
	GP0(0xE5000000u);
	GP0(0xE6000000u);
	fill(0, 0, 1023, 511, 0);
	fill(0, 511, 1023, 1, 0);

	if (param_mode == 0)
		overlap();
	else if (param_mode == 1)
		texture_flip();
	else if (param_mode == 2)
		uv_interpolation();
	else if (param_mode == 3)
		clut_cache();
	else
	{
		stress(param_mode & 239u);
		/* Drawn to the end: console.py looks for these two. */
		GP0(0xE6000000u);
		put(1023, 511, 0x2ABCu);
		put(1022, 511, 0x1543u);
	}

	for (;;)
	{
	}
}
