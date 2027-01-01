// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "always.h"
#include "game_edition.h"
#include "rule_math.h"
#include "theater.hh"
#include "display_viewport.h"
#include "../src/resources/ra2_shell.h"
#include "getcpu.h"
#include "lcw.h"
#include "lcwblock.h"
#include "mpu.h"
#include "rect.h"
#include "soscomp.h"
#include "vqalib/cmp.h"
#include "vqalib/unvq.h"
#include "wwmath.h"
#include "../src/isospan.h"
#include "../src/movement.h"
#include "../src/placement.h"
#include "../src/pixelops.h"
#include "../src/voxelspan.h"
#include "../src/vqalib/vqadim.h"
#include "../src/wpaudio/dsound_focus.h"

using Byte = unsigned char;
extern "C" {
	int __cdecl Clip_Rect(int *, int *, int *, int *, int, int);
	int __cdecl Confine_Rect(int *, int *, int, int, int, int);
	int __cdecl Decompress_Frame(void *, void *, int);
	extern float sin_tab[], asin_tab[], tan_tab[], atan_tab[];
	extern int sqrt_tab[];
	int FPU_FLAG;
	Byte VoxelNormalTranslateTable[256];
	Byte VoxelPaletteTranslateTable[MAX_PALETTE_LOOKUP_ENTRIES][256];
	Byte VoxelDrawBuffer[65536];
	Byte VoxelDrawZBuffer[65536];
}

#define CHECK(expr) do { if (!(expr)) { \
	std::fprintf(stderr, "Failed at %s(%d): %s\n", __FILE__, __LINE__, #expr); \
	std::exit(1); \
} } while (false)

static void Rule_Arithmetic_Tests()
{
	using namespace RuleMath;
	CHECK(ToInt(-32.75) == -32 && ToInt(32.75) == 32);
	CHECK(ToInt(-2147483649.75) == INT_MAX && ToInt(2147483648.0) == INT_MIN);
	CHECK(ToInt(-4294901760.25) == 65536 && ToInt(4294967297.875) == 1);
	CHECK(ToInt(0x1p63) == 0 && ToInt(-0x1p63) == 0 && ToInt(-0x1p65) == 0);
	CHECK(ToInt((std::numeric_limits<double>::quiet_NaN)()) == 0);
	CHECK(Decimal(" -4294901760") == 65536 && Decimal("-20") == -20);
	CHECK(Decimal("+4294967297") == 1 && Decimal("2147483648") == INT_MIN);
	CHECK(Add(INT_MAX, 1) == INT_MIN && Multiply(INT_MAX, -2) == 2);
	CHECK(ProjectileDamage(256, -1) == -1);
	CHECK(ProjectileDamage(257, -1) == -2);
	CHECK(ProjectileDamage(256, -16777216 + 1000000) == 1000000);
	CHECK(ProjectileDamage(256, 8388608) == -8388608);
	CHECK(PrismMultiplier(-200, 1) == 42949416 && PrismMultiplier(50, 2) == 512);
	CHECK(Movement::Step(16, -268435440.0) == 256);
	CHECK(Movement::Step(16, -0.5) == 0);
	CHECK(Add(ToInt(16.0 * -268435440.0), INT_MAX) == INT_MIN + 255);
	CHECK(Movement::Flight_Step(64, 0.5, -67108860.0) == 128);
	CHECK(Movement::Flight_Step(64, 0.6, -67108860.0) == 153);
	CHECK(Movement::Flight_Step(64, 1.0, -67108860.0) == 256);
	CHECK(Movement::Flight_Step(16, 0.6, 1.25) == 12);
}

static void Movement_Tests()
{
	using Movement::Boarding;
	CHECK(Movement::Docking_Reply(RADIO_DOCKING, false) == Boarding::Wait);
	CHECK(Movement::Docking_Reply(RADIO_ROGER, false) == Boarding::Proceed);
	CHECK(Movement::Docking_Reply(RADIO_NEGATIVE, false) == Boarding::Refuse);
	CHECK(Movement::Docking_Reply(RADIO_STATIC, false) == Boarding::Refuse);
	CHECK(Movement::Docking_Reply(RADIO_DOCKING, true) == Boarding::Proceed);
	CHECK(Movement::Docking_Reply(RADIO_NEGATIVE, true) == Boarding::Proceed);
	CHECK(Movement::Bridge_Boarding(false, false) == Boarding::Proceed);
	CHECK(Movement::Bridge_Boarding(false, true) == Boarding::Proceed);
	CHECK(Movement::Bridge_Boarding(true, false) == Boarding::Wait);
	CHECK(Movement::Bridge_Boarding(true, true) == Boarding::Refuse);
	CHECK(Movement::Deploy_Ready_Frame(100, 16, 8) == 108);
	CHECK(Movement::Deploy_Ready_Frame(100, 3, 8) == 103);
	CHECK(Movement::Deploy_Ready_Frame(100, -1, 8) == 100);
	CHECK(Movement::Deploy_Ready_Frame(INT_MAX - 3, 16, 8) == INT_MAX);
	CHECK(Movement::Powered(false, false));
	CHECK(!Movement::Powered(true, false) && !Movement::Powered(false, true) && !Movement::Powered(true, true));
	CHECK(Movement::Step(19, 1.5) == 28);
	CHECK(Movement::Step(19, 0) == 0 && Movement::Step(19, -1) == 0);
	CHECK(Movement::Step(0.25, 1) == 1);
	CHECK(Movement::Step(1e60, 3) <= INT_MAX / 50);
	for (int height : {0, 384, 768}) {
		CHECK(Movement::At_Deck(height + 19, height));
		CHECK(Movement::At_Deck(height - 19, height));
		CHECK(!Movement::At_Deck(height + 20, height));
		CHECK(!Movement::At_Deck(height - 20, height));
	}
	CHECK(!Movement::At_Deck(INT_MIN, INT_MAX));
	CHECK(Movement::Approach_Height(0, 384) == 0);
	CHECK(Movement::Approach_Height(383, 384) == 383);
	CHECK(Movement::Approach_Height(384, 384) == 0);
	CHECK(Movement::Approach_Height(512, 384) == 128);

	// The last step consumes a reachable waypoint even if the old fixed
	// tolerance was smaller. Verify every approach distance up to one cell.
	for (int tolerance : {16, 17, 20}) {
		for (int speed = 1; speed <= 512; ++speed) {
			for (int remaining = 1; remaining <= 256; ++remaining) {
				if (Movement::Reached(remaining, speed, tolerance)) {
					CHECK(remaining < tolerance || remaining <= speed);
				} else {
					CHECK(remaining >= tolerance && remaining - speed > 0);
				}
			}
		}
	}

	double speed = 0;
	for (int frame = 0; frame < 10; ++frame) {
		speed = Movement::Jet_Speed(speed, 25, 20, 3);
		CHECK(speed == (frame < 6 ? (frame + 1) * 3 : 20));
	}
	CHECK(Movement::Jet_Speed(speed, 19, 20, 3) == 19);
	CHECK(Movement::Jet_Speed(speed, 0, 20, 3) == 15.5);
	CHECK(Movement::Jet_Speed(speed, 20, 0, 3) == 0);
	CHECK(Movement::Jet_Speed(0, 17, 30, 0) == 17);

	// Terrain reserves some of the ground's three infantry spots. Vehicles
	// use other bits and the deck has independent occupancy on a bridge.
	for (unsigned terrain = 0; terrain < 8; ++terrain) {
		const unsigned mask = Movement::Terrain_Spots(terrain);
		CHECK(mask == terrain * 4);
		CHECK(!Movement::Infantry_Remain(mask | 0xe3, mask));
		for (unsigned spot : {4u, 8u, 16u}) {
			CHECK(Movement::Infantry_Remain(mask | spot, mask) == ((spot & mask) == 0));
			CHECK(Movement::Infantry_Remain(spot, 0));
		}
	}
}

static void Placement_Tests()
{
	char line[] = "  Russia , HTNK,205,100,201,32,Guard,None,,3,0,12,,1";
	Placement::Record record(line);
	CHECK(record.Has_Position(true));
	CHECK(!std::strcmp(record[0], "Russia") && !std::strcmp(record[1], "HTNK"));
	CHECK(record.Number(3) == 100 && record.Number(4) == 201);
	CHECK(!record[8] && record.Number(9) == 3);
	CHECK(record.Number(11, -1) == 12 && !record[12] && record.Number(13) == 1);
	CHECK(!record[14] && !record[-1] && !record[31]);

	char legacy[] = "GDI,APC,128,1800";
	Placement::Record old(legacy);
	CHECK(old.Has_Position(false) && !old.Has_Position(true));
	CHECK(old.Number(11, -1) == -1);
	char malformed[] = "GDI,APC,0,-2,42,25x,999999999999999999999";
	Placement::Record bad(malformed);
	CHECK(!bad.Has_Position(true));
	CHECK(bad.Number(5, -1) == -1 && bad.Number(6, -1) == -1);
	CHECK(Placement::Health(256, 1000) == 1000 && Placement::Health(1, 50) == 1);
	CHECK(Placement::Health(128, 1000) == 500);
	CHECK(Placement::Deployed_Health(1, 1000, 100) == 1);
	CHECK(Placement::Deployed_Health(1, 2, 101) == 51);
	CHECK(Placement::Deployed_Health(0, 1000, 100) == 0);
	CHECK(Placement::Deployed_Health(INT_MAX - 1, INT_MAX, INT_MAX) == INT_MAX - 1);
	for (int hp = 1; hp <= 1000; ++hp) {
		const int deployed = Placement::Deployed_Health(hp, 1000, 1500);
		CHECK(Placement::Deployed_Health(deployed, 1500, 1000) == hp);
	}
}

static void System_Tests()
{
	unsigned high;
	CHECK(Get_CPU_Rate(high) != 0 || high != 0);
	const auto low = Get_CPU_Clock(high);
	CHECK(low != 0 || high != 0);
	CHECK(Get_RDTSC_CPU_Speed() > 0);
	char vendor[16] = {};
	bool mmx;
	int type;
	Get_CPU_Type(type, mmx, vendor, sizeof(vendor));
	CHECK(std::strlen(vendor) == 12);
	char shortVendor[5] = {};
	Get_CPU_Type(type, mmx, shortVendor, sizeof(shortVendor));
	CHECK(shortVendor[4] == 0 && !std::memcmp(shortVendor, vendor, 4));

	CHECK(WWMath::Float_To_Long(2.5f) == 2 && WWMath::Float_To_Long(-3.5f) == -4);
	CHECK(sin_tab[1] == 0x1.921fb2p-11f && asin_tab[0] == -0x1.921fb4p+0f);
	CHECK(tan_tab[1] == 0x1.921fc8p-10f && atan_tab[2048] == 0x1.8d010ap+0f && sqrt_tab[1] == 511);

	int x = -2, y = 3, w = 9, h = 10;
	CHECK(Clip_Rect(&x, &y, &w, &h, 10, 10) == 1 && x == 0 && y == 3 && w == 7 && h == 7);
	CHECK(Clip_Rect(&x, &y, &w, &h, 10, 10) == 0);
	x = 11;
	CHECK(Clip_Rect(&x, &y, &w, &h, 10, 10) == -1);
	CHECK(Confine_Rect(&x, &y, w, h, 10, 10) == 1 && x == 3);
}

static void LCW_Tests()
{
	// Literal, overlapping short copy, absolute copy, fill and extended copy.
	Byte stream[] = {0x83, 'a','b','c', 0,3, 0xc0,0,0, 0xfe,3,0,'x', 0xff,3,0,1,0, 0x80};
	char out[32] = {};
	CHECK(LCW_Decode_Block(stream, sizeof(stream), out, 15));
	CHECK(!std::memcmp(out, "abcabcabcxxxbca", 15));
	CHECK(!LCW_Decode_Block(stream, sizeof(stream) - 2, out, 15));
	CHECK(!LCW_Decode_Block(stream, sizeof(stream), out, 14));
	CHECK(!LCW_Decode_Block(stream + 4, 2, out, 3));
	Byte relative[] = {0, 0x82, 'X','Y', 0xc2,2,0, 0xff,3,0,2,0, 0x80};
	CHECK(VQA_LCW_Uncompress(reinterpret_cast<char *>(relative), out, sizeof(out)) == 10);
	CHECK(!std::memcmp(out, "XYXYXYXYXY", 10));

	unsigned random = 1087;
	for (int size : {0, 1, 2, 3, 63, 64, 65, 66, 4096, 8192, 65537}) {
		std::vector<Byte> data(size), encoded(size + LCW_Block_Margin(size)), decoded(size + 1, 0x71);
		for (int pattern = 0; pattern < 3; ++pattern) {
			for (int i = 0; i < size; ++i) {
				random = random * 1664525u + 1013904223u;
				data[i] = pattern == 0 ? 42 : pattern == 1 ? i % 43 : random >> 24;
			}
			const int n = LCW_Comp(data.data(), encoded.data(), size);
			CHECK(n > 0 && unsigned(n) <= encoded.size());
			CHECK(LCW_Decode_Block(encoded.data(), n, decoded.data(), size));
			CHECK(decoded.back() == 0x71 && (!size || !std::memcmp(data.data(), decoded.data(), size)));
		}
	}
}

static void Audio_Focus_Tests()
{
	struct Primary {
		DWORD status = 0;
		HRESULT query = DS_OK, restore = DS_OK, play = DS_OK;
		bool remainsLost = false;
		int restores = 0, starts = 0;
		HRESULT GetStatus(DWORD *value)
		{
			if (SUCCEEDED(query)) *value = status;
			return query;
		}
		HRESULT Play(DWORD reserved, DWORD priority, DWORD flags)
		{
			CHECK(!reserved && !priority && flags == DSBPLAY_LOOPING);
			++starts;
			return play;
		}
		HRESULT Restore()
		{
			++restores;
			status = remainsLost ? DSBSTATUS_BUFFERLOST : 0;
			query = DS_OK;
			play = DS_OK;
			return restore;
		}
	};
	Primary active{DSBSTATUS_PLAYING};
	CHECK(AudioFocus::ResumePrimary(active) == DS_OK && !active.restores && !active.starts);
	Primary stopped;
	CHECK(AudioFocus::ResumePrimary(stopped) == DS_OK && !stopped.restores && stopped.starts == 1);
	Primary lost{DSBSTATUS_BUFFERLOST | DSBSTATUS_PLAYING};
	CHECK(AudioFocus::ResumePrimary(lost) == DS_OK && lost.restores == 1 && lost.starts == 1);
	Primary unavailable{0, E_FAIL};
	CHECK(AudioFocus::ResumePrimary(unavailable) == E_FAIL && !unavailable.restores && !unavailable.starts);
	Primary rejected{0, DSERR_BUFFERLOST, DSERR_OTHERAPPHASPRIO};
	CHECK(AudioFocus::ResumePrimary(rejected) == DSERR_OTHERAPPHASPRIO && rejected.restores == 1 && !rejected.starts);
	Primary interrupted{0, DS_OK, DS_OK, DSERR_BUFFERLOST};
	CHECK(AudioFocus::ResumePrimary(interrupted) == DS_OK && interrupted.restores == 1 && interrupted.starts == 2);
	Primary stuck{DSBSTATUS_BUFFERLOST, DS_OK, DS_OK, DS_OK, true};
	CHECK(AudioFocus::ResumePrimary(stuck) == DSERR_BUFFERLOST && stuck.restores == 1 && !stuck.starts);
	Primary failed{0, DS_OK, DS_OK, E_FAIL};
	CHECK(AudioFocus::ResumePrimary(failed) == E_FAIL && !failed.restores && failed.starts == 1);
}

static void Audio_Tests()
{
	Audio_Focus_Tests();
	Byte frame[] = {0,0xe4, 0x40,0x2d, 0x82,0,252,8, 0xb0,0xc1};
	Byte expected[] = {126,125,125,126,131,125,0,252,8,248,248,248};
	Byte samples[sizeof(expected) + 1] = {};
	CHECK(Decompress_Frame(frame, samples, sizeof(expected)) == sizeof(frame));
	CHECK(!std::memcmp(samples, expected, sizeof(expected)) && samples[sizeof(expected)] == 0);
	std::memset(samples, 0, sizeof(samples));
	CHECK(AudioUnzap(frame, samples, sizeof(expected)) == sizeof(frame));
	CHECK(!std::memcmp(samples, expected, sizeof(expected)));

	Byte packets[] = {0x71,0x5f,0x1b,0xff,0x37,0x89,0x10,0x72};
	const short mono[] = {1,12,-18,28,-15,1,-75,-240,115,472,334,292,330,433,590,1020};
	const short stereo[] = {1,-11,12,11,-2,-30,2,-123,25,-162,49,-174,52,-119,59,31};
	const Byte narrow[] = {128,127,128,128,127,127,128,127,128,127,128,127,128,127,128,128};
	const short planar[] = {1,11,12,25,-18,21,28,20,-15,21,1,24,-75,30,-240,46};
	short output[16] = {};
	_SOS_COMPRESS_INFO s{};
	s.lpSource = reinterpret_cast<char *>(packets);
	s.lpDest = reinterpret_cast<char *>(output);
	s.wChannels = 1;
	s.wBitSize = 16;
	sosCODECInitStream(&s);
	CHECK(sosCODECDecompressData(&s, sizeof(output)) == sizeof(output));
	CHECK(!std::memcmp(output, mono, sizeof(mono)) && s.dwPredicted == 1020 && s.wIndex == 1408);

	s.wChannels = 2;
	General_sosCODECInitStream(&s);
	CHECK(General_sosCODECDecompressData(&s, sizeof(output)) == sizeof(output));
	CHECK(!std::memcmp(output, stereo, sizeof(stereo)) && s.wIndex == 11 && s.wIndex2 == 33);
	s.wBitSize = 8;
	General_sosCODECInitStream(&s);
	CHECK(General_sosCODECDecompressData(&s, sizeof(narrow)) == sizeof(narrow));
	CHECK(!std::memcmp(output, narrow, sizeof(narrow)));

	_VQA_SOS_COMPRESS_INFO state{};
	VQA_sosCODECInitStream(&state);
	std::memcpy(output, packets, sizeof(packets));
	VQA_sosCODECDecompressData(output, output, 16, 2, sizeof(output), &state);
	CHECK(!std::memcmp(output, planar, sizeof(planar)) && state.dwPredicted == -240 && state.dwPredicted2 == 46);
}

static void Frame_Tests()
{
	CHECK(VQA_Image_Bytes(640, 480, 1) == 614400 && VQA_Image_Bytes(320, 200, 0) == 64000);
	CHECK(VQA_Image_Bytes(65535, 65535, 4) == 0 && VQA_Image_Bytes(0, 200, 1) == 0);
	Byte indexed[] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
	Byte pointers[] = {0, 43, 0, 255};
	Byte indices[40] = {};
	UnVQ1_C0_4x4(indexed, pointers, indices, 2, 1, 10);
	for (int i = 0; i < 4; ++i) {
		CHECK(!std::memcmp(indices + i * 10, indexed + i * 4, 4));
		CHECK(indices[4 + i * 10] == 43 && indices[7 + i * 10] == 43 && !indices[8 + i * 10]);
	}
	unsigned short block[] = {0x1234,0x8000,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
	unsigned short rgb[40] = {};
	Byte words[] = {0, 0xab, 0, 0xcd};
	auto cb = reinterpret_cast<Byte *>(block);
	auto frame = reinterpret_cast<Byte *>(rgb);
	UnVQ1_C1_4x2(cb, words, frame, 2, 1, 10);
	CHECK(rgb[0] == 0x1234 && rgb[4] == 0x4dab && rgb[10] == 5 && !rgb[20]);
	Byte delta[] = {1,0x10, 1,0x30,0,0};
	UnVQ2_C1_4x2(cb, delta, frame, 2, 1, 10);
	CHECK(rgb[0] == 0x1234 && rgb[4] == 0x1234 && rgb[5] == 0x4dab && rgb[17] == 8);
	Byte fill[] = {2,0,0x34,0x04};
	UnVQ2_C1_4x4(cb, fill, frame, 2, 1, 10);
	CHECK(rgb[0] == 0x0434 && rgb[37] == 0x0434 && !rgb[38]);
	Byte bad[] = {3,0};
	UnVQ2_C1_4x4(cb, bad, frame, 2, 1, 10);
	CHECK(rgb[37] == 0x0434 && !rgb[38]);
}

static void Pixel_Tests()
{
	const Pixel32 src[] = {0xff00ff, 0x00ff00, 0x0000ff};
	Pixel32 row[6] = {};
	Interpolate_Row(src, row, 3);
	CHECK(row[1] == 0x7f7f7f && row[3] == 0x007f7f && row[5] == src[2]);
	CHECK(Apply_Spotlight(0x4020ff, 128, 0) == 0x6030ff);
	CHECK(Apply_Spotlight(0x4020ff, 128, SPOTLIGHT_NO_GREEN) == 0x6020ff);
	CHECK(Apply_Spotlight(0x4020ff, 128, SPOTLIGHT_NO_COLOR) == 0x20107f);

	int offset = 0;
	for (int y = 0; y < IsoTile::Height; ++y) {
		const int count = 60 - 4 * std::abs(14 - y);
		for (int left = 0; left < 60; ++left) {
			for (int right = left + 1; right <= 60; ++right) {
				auto span = IsoTile::Clip_Row(y, left, right);
				int visible = 0;
				for (int x = 0; x < count; ++x) {
					const int column = (60 - count) / 2 + x;
					if (column < left || column >= right) continue;
					CHECK(left + span.Start + visible == column && span.Offset + visible == offset + x);
					++visible;
				}
				CHECK(span.Count == visible);
			}
		}
		offset += count;
	}
	CHECK(offset == IsoTile::Pixels);

	Pixel32 palette[512] = {};
	palette[1] = 0x80ffff;
	palette[258] = 0xab0001;
	unsigned short light[] = {0, 256}, alpha[] = {0,0,1,0}, depth[] = {100,90,95,100};
	Byte indices[] = {1,1,2,0}, z[] = {1,5,5,0};
	row[3] = 0xcd1234;
	IsoTile::Draw_Span(row, depth, alpha, indices, z, 4, 90, palette, light, true);
	CHECK(row[0] == palette[1] && depth[0] == 91 && row[1] == 0x7f7f7f && row[2] == palette[258]);
	CHECK(row[3] == 0xcd1234 && depth[3] == 100);
	IsoTile::Mask_Span(row, depth, 4, 0, IsoTile::Action::BlendedFog, 0x202042);
	CHECK(row[0] == 0x508fa0 && depth[0] == 0);
	IsoTile::Mask_Span(row, depth, 4, 0, IsoTile::Action::Fog, 0x224466);
	CHECK(row[0] == 0x508fa0 && row[1] == 0x112233);
	IsoTile::Mask_Span(row, depth, 4, 0, IsoTile::Action::DepthOnly, 0);
	CHECK(row[1] == 0x112233 && depth[1] == 0xffff);
}

static void Asset_Tests()
{
	constexpr int record = 20;
	constexpr int image = IsoTile::RecordBytes;
	constexpr int z = image + IsoTile::Pixels;
	constexpr int extra = z + IsoTile::Pixels;
	Byte tile[record + extra + 8] = {};
	auto put = [&](int offset, int value) { std::memcpy(tile + offset, &value, sizeof(value)); };
	put(0, 1);
	put(4, 1);
	put(8, 60);
	put(12, 30);
	put(16, record);
	put(record + 8, extra);
	put(record + 12, z);
	put(record + 16, extra + 4);
	put(record + 20, -1);
	put(record + 24, -1);
	put(record + 28, 2);
	put(record + 32, 2);
	put(record + 36, 3);
	CHECK(IsoTile::Valid_Data(tile, sizeof(tile)));
	for (int i = 0; i < sizeof(tile); ++i) CHECK(!IsoTile::Valid_Data(tile, i));
	for (const int field : {0, 4, 8, 12, 16, record + 8, record + 12, record + 16, record + 28, record + 32}) {
		const int original = IsoTile::Read_Int(tile + field);
		for (const int bad : {-1, INT_MAX, INT_MIN}) {
			put(field, bad);
			CHECK(!IsoTile::Valid_Data(tile, sizeof(tile)));
		}
		put(field, original);
	}
	put(16, 0);
	CHECK(IsoTile::Valid_Data(tile, record));
	VoxelLayerInfoStruct info{};
	info.MinBounds = Vector3(0, 0, 0);
	info.MaxBounds = Vector3(1, 1, 3);
	info.XSize = info.YSize = 1;
	info.ZSize = 3;
	info.NormalType = 4;
	info.EndOffset = 4;
	info.DataOffset = 8;
	Byte body[] = {0,0,0,0, 6,0,0,0, 1,2, 42,7,73,8, 2};
	CHECK(Valid_Voxel_Layer(body, sizeof(body), info));
	for (int i = 0; i < sizeof(body); ++i) CHECK(!Valid_Voxel_Layer(body, i, info));
	for (const int field : {0, 4, 8, 9, 14}) {
		const Byte original = body[field];
		body[field] = 255;
		CHECK(!Valid_Voxel_Layer(body, sizeof(body), info));
		body[field] = original;
	}
	info.DataOffset = INT_MAX;
	CHECK(!Valid_Voxel_Layer(body, sizeof(body), info));
	info.DataOffset = 8;
	info.NormalType = 5;
	CHECK(!Valid_Voxel_Layer(body, sizeof(body), info));
	info.NormalType = 4;
	std::memset(body, 255, 8);
	CHECK(Valid_Voxel_Layer(body, 8, info));
	info.Transform[11] = NAN;
	CHECK(!Valid_Voxel_Layer(body, 8, info));
	info.Transform[11] = 0;
	info.MinBounds.Y = INFINITY;
	CHECK(!Valid_Voxel_Layer(body, 8, info));
	info.MinBounds.Y = 0;
	info.Scale = NAN;
	CHECK(!Valid_Voxel_Layer(body, 8, info));
	CHECK(Voxel_Fixed(128.0f) == SHRT_MIN);
	CHECK(Voxel_Fixed(255.5f) == -128);
	CHECK(Voxel_Fixed(-1.5f) == -384);
}

template<bool Reverse, bool Normals, bool Lighting>
static void Voxel_Test()
{
	Byte plain[] = {1, 2, 42, 73, 2};
	Byte shaded[] = {1, 2, 42, 7, 73, 8, 2};
	int start = 0, end = Normals ? sizeof(shaded) - 1 : sizeof(plain) - 1;
	VoxelFuncArgumentStruct s{};
	s.StartOffset = reinterpret_cast<Byte *>(&start);
	s.EndOffset = reinterpret_cast<Byte *>(&end);
	s.DataOffset = Normals ? shaded : plain;
	s.XSize = s.YSize = 1;
	s.ZSize = 3;
	s.StrideX = s.StrideY = 1;
	for (auto &vector : s.TransformMatrix) vector = Vector3i16(0, 0, 0);
	s.TransformMatrix[0].J = 256;
	s.TransformMatrix[3].I = 256;
	VoxelNormalTranslateTable[7] = 2;
	VoxelNormalTranslateTable[8] = 3;
	VoxelPaletteTranslateTable[2][42] = 192;
	VoxelPaletteTranslateTable[3][73] = 211;
	std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
	Draw_Voxel_Packed<Reverse, Normals, Lighting>(&s);
	CHECK(s.StartIndex == 1 && VoxelDrawBuffer[257] == (Lighting ? 192 : 42));
	CHECK(VoxelDrawBuffer[Reverse ? 256 : 258] == (Lighting ? 211 : 73));
	CHECK(VoxelDrawBuffer[Reverse ? 258 : 256] == 0);

	// Depth projection draws a double-width mark. Its rightmost pixel
	// must never cross into the following row or past the bitmap.
	s.StartIndex = 0;
	s.TransformMatrix[0] = Vector3i16(-256, -256, 1024);
	s.TransformMatrix[3].I = 0;
	s.TransformMatrix[3].K = 256;
	std::memset(VoxelDrawBuffer, 0, sizeof(VoxelDrawBuffer));
	std::memset(VoxelDrawZBuffer, 0, sizeof(VoxelDrawZBuffer));
	Draw_Voxel_Packed<Reverse, Normals, Lighting, true>(&s);
	CHECK(VoxelDrawBuffer[65535] == (Reverse ? (Lighting ? 192 : 42) : (Lighting ? 211 : 73)));
	CHECK(VoxelDrawZBuffer[65535] == (Reverse ? 5 : 6));
	s.StartIndex = 0;
	s.TransformMatrix[0] = Vector3i16(0, 0, 1024);
	VoxelDrawZBuffer[0] = 255;
	Draw_Voxel_Packed<Reverse, Normals, Lighting, true>(&s);
	CHECK(VoxelDrawBuffer[0] == 0 && VoxelDrawBuffer[1] == 0 && VoxelDrawZBuffer[0] == 255);
}

static void Edition_Tests()
{
	using Edition::Game;
	const char *plain[] = {"ra2.exe", "-win", "-RA2suffix", "--YR", "RA2"};
	const char *base[] = {"gamemd.exe", "-wIN", "-ra2", "-YR"};
	const char *expansion[] = {"game.exe", "-yR", "-RA2"};
	CHECK(Edition::Detect(L"C:\\path\\RA2.ExE", 5, plain) == Game::RedAlert2);
	CHECK(Edition::Detect(L"Games/game.exe", 5, plain) == Game::RedAlert2);
	CHECK(Edition::Detect(L"game.exe/gamemd.exe", 5, plain) == Game::YurisRevenge);
	CHECK(Edition::Detect(L"test-ra2.exe", 5, plain) == Game::YurisRevenge);
	CHECK(Edition::Detect(nullptr, 5, plain) == Game::YurisRevenge);
	CHECK(Edition::Detect(L"gamemd-modern.exe", 4, base) == Game::RedAlert2);
	CHECK(Edition::Detect(L"GAME.EXE", 3, expansion) == Game::YurisRevenge);
	int width = 0, height = 0;
	Edition::Initialize(L"gamemd.exe", 4, base);
	CHECK(Theater_Available(THEATER_TEMPERATE) && Theater_Available(THEATER_URBAN));
	CHECK(!Theater_Available(THEATER_NONE) && !Theater_Available(THEATER_DESERT));
	CHECK(!Theater_Available(THEATER_NEW_URBAN) && !Theater_Available(THEATER_LUNAR));
	CHECK(!strcmp(Edition::ConfigFile(), "RA2.INI") && !strcmp(Edition::KeyboardFile(), "KEYBOARD.INI"));
	CHECK(Display::ValidCanvas(640, 400) && !Display::ValidMode(640, 400));
	Display::ReadMode(width, height, "", "");
	CHECK(width == 640 && height == 480);
	CHECK(Display::ParseMode("1920x1080", width, height));
	Display::ReadMode(width, height, "800", "600");
	CHECK(width == 1920 && height == 1080);
	auto frame = RA2Shell::Layout(width, height);
	CHECK(!frame.Small() && frame.x == 560 && frame.y == 240);
	frame = RA2Shell::Layout(640, 400);
	CHECK(frame.Small() && frame.Shortfall() == 80 && frame.y == 0);
	Edition::Initialize(L"game.exe", 3, expansion);
	CHECK(Theater_Available(THEATER_DESERT) && Theater_Available(THEATER_LUNAR));
	CHECK(!Theater_Available(THEATER_NONE) && !Theater_Available(THEATER_COUNT));
	CHECK(!strcmp(Edition::ConfigFile(), "RA2MD.INI") && !strcmp(Edition::KeyboardFile(), "KEYBOARDMD.INI"));
	CHECK(!Display::ValidCanvas(640, 400));
	width = height = 0;
	Display::ReadMode(width, height, "", "");
	CHECK(width == 800 && height == 600);
	std::puts("Edition, command-line precedence and menu layout tests passed");
}

int main()
{
	Edition_Tests();
	System_Tests();
	Rule_Arithmetic_Tests();
	Movement_Tests();
	Placement_Tests();
	LCW_Tests();
	Audio_Tests();
	Frame_Tests();
	Pixel_Tests();
	Asset_Tests();
	Voxel_Test<false, false, false>();
	Voxel_Test<true, false, false>();
	Voxel_Test<false, true, false>();
	Voxel_Test<true, true, false>();
	Voxel_Test<false, true, true>();
	Voxel_Test<true, true, true>();
	std::puts("CPU, rule arithmetic, movement, tables, clipping, LCW, audio, VQA, 32-bit pixels, tiles and voxel tests passed");
}
