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
	printf("disc-images: %s\n", failed ? "FAILED" : "passed");
	return failed != 0;
}
