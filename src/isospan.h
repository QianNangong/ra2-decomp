// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include "pixel32.h"
#include <cstring>

namespace IsoTile {
constexpr int Width = 60, Height = 29, Pixels = 900;
constexpr int HeaderBytes = 16, RecordBytes = 52;

inline int Read_Int(const unsigned char *field)
{
	static_assert(sizeof(int) == 4);
	int value;
	std::memcpy(&value, field, sizeof(value));
	return value;
}

// Until the whole file is checked the record directory holds byte offsets,
// including zero for empty subtiles. Extra image and Z offsets are relative
// to their own record. Some records are not naturally aligned.
inline bool Valid_Data(const unsigned char *data, int size)
{
	if (!data || size < HeaderBytes) return false;
	const int w = Read_Int(data);
	const int h = Read_Int(data + 4);
	const int height = Read_Int(data + 12);
	if (w <= 0 || h <= 0 || w > 255 || h > 255 || Read_Int(data + 8) != Width ||
		(height != Height && height != Height + 1)) return false;
	const int directory = HeaderBytes + w * h * 4;
	if (size < directory) return false;
	for (int i = 0; i < w * h; ++i) {
		const int offset = Read_Int(data + HeaderBytes + 4 * i);
		if (!offset) continue;
		if (offset < directory || offset > size - RecordBytes - Pixels) return false;
		const auto record = data + offset;
		const int flags = Read_Int(record + 36);
		auto valid_span = [&](int field, int length) {
			const int pos = Read_Int(record + field);
			return pos >= RecordBytes && pos <= size - offset - length;
		};
		if ((flags & 2) && !valid_span(12, Pixels)) return false;
		if (flags & 1) {
			const int width = Read_Int(record + 28);
			const int rows = Read_Int(record + 32);
			const long long dx = 1LL * Read_Int(record + 20) - Read_Int(record);
			const long long dy = 1LL * Read_Int(record + 24) - Read_Int(record + 4);
			if (width <= 0 || rows <= 0 || width > 32767 || rows > 32767 ||
				dx < -32767 || dx > 32767 || dy < -32767 || dy > 32767 ||
				!valid_span(8, width * rows) || ((flags & 2) && !valid_span(16, width * rows))) return false;
		}
	}
	return true;
}

struct Span {
	int Start;
	int Count;
	int Offset;
};

// TMP stores the diamond as consecutive rows of 4, 8, ..., 60, ..., 8, 4 bytes.
// Clip both edges before advancing any source or destination pointer.
constexpr Span Clip_Row(int row, int left, int right)
{
	const int n = (row < Height / 2 ? row : Height - row - 1) + 1;
	const int start = Width / 2 - 2 * n;
	const int end = Width - start;
	const int base = row < Height / 2 ? 2 * n * (n - 1) : Pixels - 2 * n * (n + 1);
	const int x = left > start ? left : start;
	const int stop = right < end ? right : end;
	return x < stop ? Span{x - left, stop - x, base + x - start} : Span{};
}

enum class Action { Draw, Fill, DepthOnly, Fog, BlendedFog };

inline void Draw_Span(Pixel32 *dest, unsigned short *depth, unsigned short const *alpha,
	unsigned char const *pixels, unsigned char const *z, int count, unsigned base_depth,
	Pixel32 const *palette, unsigned short const *light, bool transparent)
{
	for (int i = 0; i < count; ++i) {
		if (transparent && !pixels[i]) continue;
		if (depth) {
			const auto value = static_cast<unsigned short>(base_depth + z[i]);
			if (depth[i] < value) continue;
			depth[i] = value;
		}
		dest[i] = palette[pixels[i] | light[alpha[i]]];
	}
}

inline void Mask_Span(Pixel32 *dest, unsigned short *depth, int count, int parity, Action action, Pixel32 fog)
{
	const unsigned short value = action == Action::DepthOnly ? 0xffff : 0;
	const Pixel32 half = (fog >> 1) & 0x007f7f7f;
	for (int i = 0; i < count; ++i) {
		if (action == Action::Fill || (action == Action::Fog && ((i + parity) & 1))) {
			dest[i] = half;
		} else if (action == Action::BlendedFog && depth[i] > 0) {
			dest[i] = half + ((dest[i] >> 1) & 0x007f7f7f);
		}
		depth[i] = value;
	}
}
}
