/*
	PSSwanStation - disc images that are broken, or that hold more than one
	disc or a patch, opened by the emulator's own readers (run.sh).

	SPDX-FileCopyrightText: 2026 Press5elect
	SPDX-License-Identifier: GPL-3.0-or-later
*/
#include "common/cd_image.h"
#include "common/error.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using V = std::vector<uint8_t>;
static void wr(const char*p,const V&v){FILE*f=fopen(p,"wb");fwrite(v.data(),1,v.size(),f);fclose(f);}
static void p32(V&v,size_t o,uint32_t x){if(v.size()<o+4)v.resize(o+4);memcpy(&v[o],&x,4);}
static uint8_t bcd(int v){return (v/10)<<4|(v%10);}
static V sbi(int m,int s,int f){V v={'S','B','I',0,bcd(m),bcd(s),bcd(f),1};v.resize(18);v[8]=0x41;v[9]=1;return v;}
static V pbp(int discs){
  V v(0x28,0);memcpy(&v[0],"\0PBP",4);p32(v,4,0x10000);p32(v,8,0x28);
  size_t s=0x28;v.resize(s+0x200);memcpy(&v[s],"\0PSF",4);p32(v,s+4,0x101);p32(v,s+8,0x40);p32(v,s+12,0x60);p32(v,s+16,2);
  auto e=[&](int i,uint16_t k,uint16_t t,uint32_t sz,uint32_t o){size_t a=s+20+i*16;memcpy(&v[a],&k,2);memcpy(&v[a+2],&t,2);p32(v,a+4,sz);p32(v,a+8,sz);p32(v,a+12,o);};
  e(0,0,0x0404,4,0);e(1,9,0x0204,3,4);memcpy(&v[s+0x40],"BOOTABLE\0CATEGORY",18);p32(v,s+0x60,1);memcpy(&v[s+0x64],"ME",3);
  size_t psar=0x1000;p32(v,0x24,psar);v.resize(psar+0x400);memcpy(&v[psar],"PSTITLEIMG000000",16);
  const size_t dl=0x4000+32256*32+37632*4;
  for(int d=0;d<discs;d++){size_t b=0x10000+d*dl;p32(v,psar+0x200+d*4,b);size_t a=psar+b;v.resize(a+dl);memcpy(&v[a],"PSISOIMG0000",12);
    auto toc=[&](int i,uint8_t pt,uint8_t ps,uint8_t m,uint8_t se,uint8_t f){uint8_t t[10]={0x41,0,pt,0,ps,0,0,m,se,f};memcpy(&v[a+0x800+i*10],t,10);};
    toc(0,0xA0,0,1,0,0);toc(1,0xA1,0,1,0,0);toc(2,0xA2,0,0,0,0x64&0);
    // sectors on file: 64 -> 00:00:64
    v[a+0x800+20+9]=0x64;toc(3,1,2,0,2,0);v[a+0x800+30+4]=2; // pregap 00:02:00? data 00:02:00
    v[a+0x800+30+4]=0; // pregap start 0
    p32(v,a+0xBFC,0x4000+32256*32);
    for(int k=0;k<4;k++){size_t q=a+0x4000+k*32;p32(v,q,k*37632);uint16_t z=37632;memcpy(&v[q+4],&z,2);memset(&v[a+0x4000+32256*32+k*37632],0x10*(d+1)+k,37632);}
  }
  return v;}

static int failed;
static void check(bool ok, const char *what)
{
	printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
	failed += !ok;
}

static std::unique_ptr<CDImage> open(const char *path)
{
	Common::Error error;
	return CDImage::Open(path, CDImage::OpenFlags::None, &error);
}

// Whether the sub-channel of the disc's 00:02:<frame> is as the console's own (its checksum right).
static bool plain(CDImage& image, int frame, uint8_t *first = nullptr)
{
	CDImage::SubChannelQ q;
	V sector(2352);
	image.Seek(150 + frame);
	image.ReadRawSector(sector.data(), &q);
	if (first != nullptr)
		*first = sector[0];
	return q.IsCRCValid();
}

// A CHD without compression: a header, a table of where the hunks are, what
// is said of the tracks, and the hunks (8 sectors of 2352 + 96 bytes each).
static void be(V& v, size_t at, uint64_t value, int bytes)
{
	if (v.size() < at + bytes)
		v.resize(at + bytes);
	for (int i = 0; i < bytes; i++)
		v[at + i] = static_cast<uint8_t>(value >> (8 * (bytes - 1 - i)));
}
static V chd(int sectors, uint8_t id, uint8_t parent, const std::vector<bool>& kept, bool sub, bool interleaved)
{
	const uint32_t unit = 2352 + 96, hunk = unit * 8, hunks = (sectors + 7) / 8;
	V v(124, 0);
	memcpy(&v[0], "MComprHD", 8);
	be(v, 8, 124, 4);
	be(v, 12, 5, 4);
	be(v, 32, uint64_t(hunks) * hunk, 8);
	be(v, 40, 124, 8);
	be(v, 56, hunk, 4);
	be(v, 60, unit, 4);
	v[64] = v[84] = id;
	v[104] = parent;
	v.resize(124 + hunks * 4);
	be(v, 48, v.size(), 8);
	char text[256];
	const int length = snprintf(text, sizeof(text), "TRACK:1 TYPE:MODE2_RAW SUBTYPE:%s FRAMES:%d PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0",
			sub ? "RW" : "NONE", sectors) + 1;
	const size_t meta = v.size();
	v.resize(meta + 16 + length);
	memcpy(&v[meta], "CHT2", 4);
	be(v, meta + 4, length, 4);
	v[meta + 4] = 1;
	memcpy(&v[meta + 16], text, length);
	for (uint32_t h = 0; h < hunks; h++)
	{
		if (!kept[h % kept.size()])
			continue;
		v.resize((v.size() + hunk - 1) / hunk * hunk);
		be(v, 124 + h * 4, v.size() / hunk, 4);
		const size_t at = v.size();
		v.resize(at + hunk);
		for (int s = 0; s < 8; s++)
		{
			uint8_t *sector = &v[at + s * unit];
			memset(sector, id, 2352);
			if (!sub)
				continue;
			const int lba = 150 + h * 8 + s, wrong = h * 8 + s == 20;
			CDImage::SubChannelQ q = {};
			q.data = { 0x41, 1, 1, bcd((lba - 150) / 4500), bcd((lba - 150) / 75 % 60), bcd((lba - 150) % 75), 0,
				bcd(lba / 4500), bcd(lba / 75 % 60), bcd(lba % 75) };
			q.crc = CDImage::SubChannelQ::ComputeCRC(q.data);
			q.data[9] ^= wrong; // as a protected disc has it
			if (interleaved)
				for (int bit = 0; bit < 96; bit++)
					sector[2352 + bit] = 0x80 | (((q.data[bit / 8] >> (7 - bit % 8)) & 1) << 6);
			else
				memcpy(sector + 2352 + 12, q.data.data(), 12);
		}
	}
	return v;
}

static V text(const char *s) { return V(s, s + strlen(s)); }

int main()
{
	setvbuf(stdout, nullptr, _IONBF, 0);	// (what was reached, when one of them never ends)
	Common::Error error;
	{
		V v(4096, 0);
		memcpy(&v[0], "\0PBP", 4);
		p32(v, 8, 0x28);
		wr("bad.pbp", v);
		check(!open("bad.pbp"), "a PBP with no game in it is refused");
	}
	{
		wr("two.pbp", pbp(2));
		auto image = open("two.pbp");
		check(image && image->GetSubImageCount() == 2, "a PBP of two discs opens");
		image->SetReplacementSubChannelQ(sbi(0, 2, 10));
		check(!plain(*image, 10), "its first disc's replacement sub-channel is used");
		check(image->SwitchSubImage(1, &error) && !image->HasNonStandardSubchannel(), "the second disc has none of it");
		image->SetReplacementSubChannelQ(sbi(0, 2, 20));
		uint8_t first = 0;
		check(plain(*image, 10, &first) && first == 0x20 && !plain(*image, 20), "the second disc's own is used");
		plain(*image, 20, &first);
		check(first == 0x21, "blocks are read right one after another");
		for (int i = 0; i < 20; i++)
			image->SwitchSubImage(i & 1, &error);	// (a leak is the sanitizer's to find)
		V v = pbp(2);
		v[0x1000 + 0x10000 + 0x4000 + 32256 * 32 + 37632 * 4] = 'X';
		wr("half.pbp", v);
		image = open("half.pbp");
		check(!image->SwitchSubImage(1, &error) && image->GetCurrentSubImage() == 0 && plain(*image, 10, &first) && first == 0x10,
				"a second disc that is broken: said, and the first one stays");
	}
	{
		V v = { 'E', 'C', 'M', 0 };
		uint32_t n = 400000000;
		v.push_back(((n & 31) << 2) | 0x80 | 1);
		for (n >>= 5; n > 127; n >>= 7)
			v.push_back(0x80 | (n & 127));
		v.push_back(n);
		v.resize(5000);
		wr("bad.ecm", v);
		const auto began = std::chrono::steady_clock::now();
		const bool refused = !open("bad.ecm");
		check(refused && std::chrono::steady_clock::now() - began < std::chrono::seconds(2), "an ECM longer than its file is refused at once");
		v = { 'E', 'C', 'M', 0, 0x81, 0x80, 0x80, 0x80, 0x80, 0x80, 1 };
		v.resize(5000);
		wr("shift.ecm", v);
		check(!open("shift.ecm"), "an ECM with an endless count is refused");
	}
	{
		V v(0x200, 0);
		memcpy(&v[0], "MEDIA DESCRIPTOR", 16);
		p32(v, 0x50, 0xFFFFFFF0);
		wr("m.mds", v);
		wr("m.mdf", V(2352));
		check(!open("m.mds"), "an MDS with its session past the end is refused");
	}
	wr("g.bin", V(2352 * 600));
	for (int undo = 0; undo < 2; undo++)
	{
		V v(60, 0);
		memcpy(&v[0], "PPF30", 5);
		v[5] = 2;
		v[58] = undo;
		for (int k = 0; k < 3; k++)
		{
			const size_t o = v.size();
			v.resize(o + 9);
			const uint64_t at = 2352ull * (20 + k) + 100;
			memcpy(&v[o], &at, 8);
			v[o + 8] = 4;
			v.insert(v.end(), 4, 0xAA);
			if (undo)
				v.insert(v.end(), 4, 0xBB);
		}
		wr("g.ppf", v);
		auto parent = open("g.bin");
		const uint32_t length = parent->GetLBACount();
		auto patched = CDImage::OverlayPPFPatch("g.ppf", CDImage::OpenFlags::None, std::move(parent));
		bool right = patched && patched->GetLBACount() == length;
		for (int k = 0; right && k < 3; k++)
		{
			V sector(2352);
			patched->Seek(150 + 20 + k);
			patched->ReadRawSector(sector.data(), nullptr);
			right = sector[99] == 0 && sector[100] == 0xAA && sector[103] == 0xAA && sector[104] == 0;
		}
		check(right, undo ? "a PPF3 patch with undo data is applied, the disc as long as before" : "a PPF3 patch is applied, the disc as long as before");
	}
	{
		FILE *f = fopen("l.m3u", "w");
		fputs("l.m3u\n", f);
		fclose(f);
		check(!open("l.m3u"), "a playlist that names itself is refused");
		wr("e.bin", V());
		f = fopen("e.cue", "w");
		fputs("FILE \"e.bin\" BINARY\n  TRACK 01 MODE2/2352\n    PREGAP 00:00:00\n    INDEX 01 00:00:00\n"
				"  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n", f);
		fclose(f);
		open("e.cue");
		check(true, "a CUE whose first track is empty does no harm");
	}
	{
		// The same disc as files with 2352, 2048 and 2336 bytes for a sector.
		const auto fill = [](V& v, size_t at, int sector) {
			for (int i = 0; i < 2048; i++)
				v[at + i] = static_cast<uint8_t>(sector * 3 + i);
			if (sector == 16)
				memcpy(&v[at], "\1CD001\1", 7);
		};
		V iso(2048 * 40), mode2(2336 * 40);
		for (int i = 0; i < 40; i++)
		{
			fill(iso, 2048 * i, i);
			fill(mode2, 2336 * i + 8, i);
			mode2[2336 * i + 2] = mode2[2336 * i + 6] = 0x08;
		}
		wr("d.iso", iso);
		wr("d2.iso", mode2);
		wr("d.cue", text("\xEF\xBB\xBF; made by hand\n// so\nCD_ROM_XA\nFILE \"d.iso\" BINARY\n  TRACK 01 MODE2/2048\n    INDEX 01 00:00:00\n"));
		wr("d1.cue", text("FILE \"d.iso\" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n"));
		for (const char *name : { "d.iso", "d2.iso", "d.cue", "d1.cue" })
		{
			auto image = open(name);
			bool right = image && image->GetLBACount() == 190;
			const bool mode1 = !strcmp(name, "d1.cue");
			for (int i : { 0, 16, 39 })
			{
				V sector(2352), want(2048);
				fill(want, 0, i);
				right = right && image->Seek(150 + i) && image->ReadRawSector(sector.data(), nullptr) && sector[0] == 0 &&
						sector[1] == 0xFF && sector[11] == 0 && sector[12] == 0 && sector[13] == 2 && sector[14] == bcd(i) &&
						sector[15] == (mode1 ? 1 : 2) && (mode1 || sector[18] == 0x08) &&
						!memcmp(&sector[mode1 ? 16 : 24], want.data(), 2048);
			}
			V silence(2352, 1);
			right = right && image->Seek(0) && image->ReadRawSector(silence.data(), nullptr) && silence == V(2352);
			printf("  %s  %s: whole sectors are made of its shorter ones\n", right ? "ok  " : "FAIL", name);
			failed += !right;
		}
	}
	{
		// A sound track in a .wav, with a chunk before the sound and one after it.
		V wav = text("RIFF....WAVEfmt ");
		for (uint32_t x : { 16u, 0x00020001u, 44100u, 176400u, 0x00100004u })
			p32(wav, wav.size(), x);
		for (char c : { 'L', 'I', 'S', 'T' })
			wav.push_back(c);
		p32(wav, wav.size(), 3);
		wav.resize(wav.size() + 4);
		for (char c : { 'd', 'a', 't', 'a' })
			wav.push_back(c);
		p32(wav, wav.size(), 2352 * 10);
		for (int i = 0; i < 2352 * 10; i++)
			wav.push_back(static_cast<uint8_t>(i / 2352 + 1));
		wav.resize(wav.size() + 5000, 0xEE);
		wr("s.wav", wav);
		wr("s.cue", text("FILE \"g.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\nFILE \"s.wav\" WAVE\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n"));
		auto image = open("s.cue");
		V sector(2352);
		check(image && image->GetLBACount() == 150 + 600 + 10 && image->Seek(150 + 600 + 9) &&
				image->ReadRawSector(sector.data(), nullptr) && sector == V(2352, 10), "a CUE with a .wav plays its sound, and only that");
		wav[24] = 0;
		wr("s.wav", wav);
		check(!open("s.cue"), "a .wav a disc cannot hold is refused");
	}
	{
		wr("a.chd", chd(64, 7, 0, { true }, false, false));
		wr("b.chd", chd(64, 9, 7, { true, false }, false, false));
		auto image = open("b.chd");
		V sector(2352);
		bool right = image != nullptr;
		for (int i : { 0, 9, 17, 63 })
			right = right && image->Seek(150 + i) && image->ReadRawSector(sector.data(), nullptr) && sector == V(2352, (i / 8) & 1 ? 7 : 9);
		check(right, "a CHD of differences finds the one it was made from");
		remove("a.chd");
		image.reset();
		check(!open("b.chd"), "and is refused without it");
		check(open("b.chd") == nullptr && !open("b.chd"), "each time");
		for (bool interleaved : { false, true })
		{
			wr("c.chd", chd(64, 5, 0, { true }, true, interleaved));
			image = open("c.chd");
			check(image && image->HasNonStandardSubchannel() && !image->AllowsPreload() && plain(*image, 3) && plain(*image, 40) && !plain(*image, 20),
					interleaved ? "a CHD's sub-channel is used, stored bit by bit" : "a CHD's sub-channel is used, stored by channel");
		}
	}
	{
		// PPF: a record past the end is left out, the rest is applied.
		V v(60, 0);
		memcpy(&v[0], "PPF30", 5);
		v[5] = 2;
		for (uint64_t at : { 2352ull * 5, 2352ull * 100000, 2352ull * 599 })
		{
			const size_t o = v.size();
			v.resize(o + 9);
			memcpy(&v[o], &at, 8);
			v[o + 8] = 4;
			v.insert(v.end(), 4, 0xAA);
		}
		wr("o.ppf", v);
		auto patched = CDImage::OverlayPPFPatch("o.ppf", CDImage::OpenFlags::None, open("g.bin"));
		V first(2352), last(2352);
		check(patched && patched->Seek(155) && patched->ReadRawSector(first.data(), nullptr) && patched->Seek(150 + 599) &&
				patched->ReadRawSector(last.data(), nullptr) && first[0] == 0xAA && last[0] == 0xAA,
				"a PPF with a record past the disc's end applies the others, to the last sector");
	}
	printf("disc-images: %s\n", failed ? "FAILED" : "passed");
	return failed != 0;
}
