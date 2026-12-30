// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include "voxlib.h"
#include <cmath>
#include <cstring>

namespace {
// VXL stores a pair of offsets per column. Check both directions before
// publishing a layer so projection and shadow draws can share the tables.
bool Valid_Voxel_Layer(const unsigned char *body, int size, const VoxelLayerInfoStruct &info)
{
	if (!std::isfinite(info.Scale) || !std::isfinite(info.MinBounds.X) || !std::isfinite(info.MinBounds.Y) ||
		!std::isfinite(info.MinBounds.Z) || !std::isfinite(info.MaxBounds.X) ||
		!std::isfinite(info.MaxBounds.Y) || !std::isfinite(info.MaxBounds.Z)) return false;
	for (const float component : info.Transform) if (!std::isfinite(component)) return false;
	const int entries = info.XSize * info.YSize;
	const int bytes = entries * sizeof(int);
	if (!body || info.NormalType > 4 || info.StartOffset < 0 || info.EndOffset < 0 ||
		info.DataOffset < 0 || size < bytes || info.StartOffset > size - bytes ||
		info.EndOffset > size - bytes || info.DataOffset > size) return false;
	const unsigned char *data = body + info.DataOffset;
	const int pixels = info.NormalType ? 2 : 1;
	for (int i = 0; i < entries; ++i) {
		int start, end;
		memcpy(&start, body + info.StartOffset + i * sizeof(int), sizeof(start));
		memcpy(&end, body + info.EndOffset + i * sizeof(int), sizeof(end));
		if (start == -1 && end == -1) continue;
		if (start < 0 || end < start || end >= size - info.DataOffset) return false;
		int remaining = info.ZSize;
		while (start <= end) {
			if (end - start < 2) return false;
			const int skip = data[start++];
			const int length = data[start++];
			if (length * pixels > end - start || skip + length > remaining || !(skip + length)) return false;
			start += length * pixels;
			if (data[start++] != length) return false;
			remaining -= skip + length;
		}
		if (remaining != 0) return false;
	}
	return true;
}

// 8.8 positions cover the entire unsigned 256-pixel work area, while
// increments are signed. Narrow the integer bit pattern after truncation.
short Voxel_Fixed(float coordinate)
{
	return static_cast<short>(static_cast<int>(coordinate * 256.0f));
}

unsigned Pack_Voxel_Position(short x, short y)
{
	return static_cast<unsigned short>(x) | (static_cast<unsigned>(static_cast<unsigned short>(y)) << 16);
}

unsigned Pack_Voxel_Position(Vector3i16 const &v)
{
	return Pack_Voxel_Position(v.I, v.J);
}

// The non-depth projection carries from the low half of its packed 8.8
// coordinates. The depth renderer advances X and Y independently.
template<bool Depth>
unsigned Advance_Voxel(unsigned position, unsigned delta)
{
	if constexpr (!Depth) return position + delta;
	return ((position + delta) & 0xffff) | (((position & 0xffff0000) + delta) & 0xffff0000);
}

template<bool Reverse, bool Normals, bool Lighting, bool Depth = false>
void __cdecl Draw_Voxel_Packed(VoxelFuncArgumentStruct *state)
{
	static_assert(!Lighting || Normals);
	const Vector3i16 &step = state->TransformMatrix[3];
	unsigned delta[256];
	for (unsigned z = 0; z <= state->ZSize; ++z) {
		const short dx = static_cast<short>(static_cast<int>(z) * step.I);
		const short dy = static_cast<short>(static_cast<int>(z) * step.J);
		delta[z] = Pack_Voxel_Position(dx, dy);
	}

	unsigned row = Pack_Voxel_Position(state->TransformMatrix[0]);
	const unsigned step_x = Pack_Voxel_Position(state->TransformMatrix[1]);
	const unsigned step_y = Pack_Voxel_Position(state->TransformMatrix[2]);
	const unsigned step_z = Pack_Voxel_Position(step);
	const unsigned char *offsets = Reverse ? state->EndOffset : state->StartOffset;
	const unsigned char *data = state->DataOffset;
	constexpr int pixel_size = Normals ? 2 : 1;
	for (unsigned y = 0; y < state->YSize; ++y, row = Advance_Voxel<Depth>(row, step_y)) {
		unsigned column = row;
		int index = state->StartIndex;
		for (unsigned x = 0; x < state->XSize; ++x, column = Advance_Voxel<Depth>(column, step_x), index += state->StrideX) {
			state->TransformMatrix[0].I = static_cast<short>(column);
			state->TransformMatrix[0].J = static_cast<short>(column >> 16);
			int cursor;
			memcpy(&cursor, offsets + sizeof(int) * index, sizeof(cursor));
			if (cursor < 0) continue;

			unsigned position = column;
			unsigned short z = 0;
			if constexpr (Depth) z = state->TransformMatrix[0].K + x * state->TransformMatrix[1].K + y * state->TransformMatrix[2].K;
			unsigned remaining = state->ZSize;
			// Each span stores a skip, a run length, the voxel data, and another copy of the length.
			while (remaining) {
				unsigned skip = 0;
				if constexpr (!Reverse) {
					skip = data[cursor++];
					if (skip > remaining) break;
					remaining -= skip;
					position = Advance_Voxel<Depth>(position, delta[skip]);
					if constexpr (Depth) z += skip * step.K;
				}
				const unsigned length = data[cursor];
				if (length > remaining) break;
				remaining -= length;
				cursor += Reverse ? -pixel_size : 1;
				for (unsigned i = 0; i < length; ++i) {
					unsigned char color = data[cursor];
					if constexpr (Lighting) {
						const unsigned char normal = VoxelNormalTranslateTable[data[cursor + 1]];
						color = VoxelPaletteTranslateTable[normal][color];
					}
					const unsigned pixel = ((position >> 16) & 0xff00) | ((position >> 8) & 0xff);
					if constexpr (Depth) {
						const unsigned char depth = z >> 8;
						if (depth > VoxelDrawZBuffer[pixel]) {
							VoxelDrawBuffer[pixel] = color;
							VoxelDrawZBuffer[pixel] = depth;
							if ((pixel & 255) != 255) {
								VoxelDrawBuffer[pixel + 1] = color;
								VoxelDrawZBuffer[pixel + 1] = depth;
							}
						}
					} else {
						VoxelDrawBuffer[pixel] = color;
					}
					cursor += Reverse ? -pixel_size : pixel_size;
					position = Advance_Voxel<Depth>(position, step_z);
					if constexpr (Depth) z += step.K;
				}
				if constexpr (Reverse) {
					cursor += pixel_size - 2;
					skip = data[cursor--];
					if (skip > remaining) break;
					remaining -= skip;
					position = Advance_Voxel<Depth>(position, delta[skip]);
					if constexpr (Depth) z += skip * step.K;
				} else {
					++cursor;
				}
				if (!length && !skip) break;
			}
		}
		state->StartIndex += state->StrideY;
	}
}
}
