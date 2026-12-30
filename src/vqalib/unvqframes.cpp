// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "vqalib/unvq.h"
#include <cstring>

namespace {
using Byte = unsigned char;

// VQA frames keep low and high bytes in separate consecutive planes.
template<unsigned Width, unsigned Height, unsigned Step = 1, unsigned EntrySize = Width * Height>
void Decode_Indexed(Byte const *codebook, Byte const *pointers, Byte *buffer,
	unsigned columns, unsigned rows, unsigned pitch)
{
	const unsigned entries = columns * rows;
	for (unsigned row = 0; row < rows; ++row) {
		for (unsigned col = 0; col < columns; ++col) {
			const unsigned offset = row * columns + col;
			const unsigned lo = pointers[offset];
			const unsigned hi = pointers[entries + offset];
			const unsigned base = ((hi << 8) | lo) * EntrySize;
			for (unsigned y = 0; y < Height; y += Step) {
				Byte *out = buffer + (row * Height + y) / Step * pitch + col * (Width / Step);
				if (hi == 0xff) {
					memset(out, lo, Width / Step);
				} else if constexpr (Step == 1) {
					memcpy(out, codebook + base + y * Width, Width);
				} else {
					for (unsigned x = 0; x < Width; x += Step) {
						out[x / Step] = codebook[base + y * Width + x];
					}
				}
			}
		}
	}
}

// RGB555 here is a source codec format. Alternate frames leave odd scanlines intact.
template<unsigned Height, unsigned RowStep = 1>
void Decode_RGB555(Byte const *codebook, Byte const *pointers, Byte *buffer,
	unsigned columns, unsigned rows, unsigned pitch)
{
	const unsigned entries = columns * rows;
	for (unsigned row = 0; row < rows; ++row) {
		for (unsigned col = 0; col < columns; ++col) {
			const unsigned offset = row * columns + col;
			const unsigned code = pointers[offset] | (unsigned(pointers[entries + offset]) << 8);
			for (unsigned y = 0; y < Height; y += RowStep) {
				Byte *out = buffer + 2 * (row * Height + y) * pitch + col * 8;
				if (code & 0x8000) {
					const unsigned short pixel = code & 0x7fff;
					for (unsigned x = 0; x < 4; ++x) memcpy(out + 2 * x, &pixel, sizeof(pixel));
				} else {
					memcpy(out, codebook + (code * Height + y) * 8, 8);
				}
			}
		}
	}
}

// Mode 1 delta commands describe a run within one row. Code 1 leaves the
// previous frame intact. Codes 0, 2, 3 repeat one argument, while 5, 6, 7
// provide one argument per output block.
template<unsigned Height>
void Decode_RGB555_Delta(Byte const *codebook, Byte const *pointers, Byte *buffer,
	unsigned columns, unsigned rows, unsigned pitch)
{
	auto read = [&]() {
		const unsigned word = pointers[0] | (unsigned(pointers[1]) << 8);
		pointers += 2;
		return word;
	};
	for (unsigned row = 0; row < rows; ++row) {
		unsigned column = 0;
		while (column < columns) {
			const unsigned command = read();
			const unsigned kind = command >> 12;
			const unsigned count = command & 0xfff;
			if (!count || count > columns - column || kind == 4 || kind > 7) return;
			if (kind != 1) {
				unsigned arg = kind < 4 ? read() : 0;
				for (unsigned b = 0; b < count; ++b) {
					if (kind >= 5) arg = read();
					for (unsigned y = 0; y < Height; ++y) {
						Byte *out = buffer + 2 * ((row * Height + y) * pitch + (column + b) * 4);
						if (kind == 0 || kind == 5) {
							const unsigned short sample = static_cast<unsigned short>(arg);
							for (unsigned x = 0; x < 4; ++x) memcpy(out + 2 * x, &sample, 2);
						} else {
							auto src = codebook + (arg * Height + y) * 8;
							if (kind == 2 || kind == 6) {
								memcpy(out, src, 8);
							} else {
								for (unsigned x = 0; x < 8; x += 2) {
									if (!(src[x + 1] & 0x80)) memcpy(out + x, src + x, 2);
								}
							}
						}
					}
				}
			}
			column += count;
		}
	}
}
}

// FUNCTION: GAMEMD 0x007C39C0
void __cdecl UnVQ2_C1_4x4(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_RGB555_Delta<4>(codebook, pointers, buffer, columns, rows, pitch);
}

void __cdecl UnVQ2_C1_4x2(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_RGB555_Delta<2>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C6C79
void __cdecl UnVQ1_C1_4x4_ALT(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_RGB555<4, 2>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C6D40
void __cdecl UnVQ1_C0_4x2(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_Indexed<4, 2>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C6DD6
void __cdecl UnVQ1_C0_4x4(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_Indexed<4, 4>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C6E94
void __cdecl UnVQ1_C0_4x4_HALF(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_Indexed<4, 4, 2>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C6F2E
void __cdecl UnVQ1_C0_4x4_HALF_PACKED(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_Indexed<4, 4, 2, 8>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C6FC8
void __cdecl UnVQ1_C1_4x4(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_RGB555<4>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C70C4
void __cdecl UnVQ1_C1_4x2(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_RGB555<2>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C7174
void __cdecl UnVQ1_C0_4x8(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_Indexed<4, 8>(codebook, pointers, buffer, columns, rows, pitch);
}

// FUNCTION: GAMEMD 0x007C726A
void __cdecl UnVQ1_C0_8x4(unsigned char *codebook, unsigned char *pointers,
	unsigned char *buffer, unsigned long columns, unsigned long rows, unsigned long pitch)
{
	Decode_Indexed<8, 4>(codebook, pointers, buffer, columns, rows, pitch);
}
