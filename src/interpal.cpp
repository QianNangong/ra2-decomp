// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "interpal.h"
#include "hsv.h"
#include "palette.h"
#include "pixelops.h"
#include "surface.h"
#include <cstring>

// FUNCTION: GAMEMD 0x00538E70
void Increase_Palette_Luminance(PaletteClass &palette, double percentage)
{
	for (int i = 0; i < 256; ++i) {
		HSVClass hsv = palette[i];
		const int value = int(hsv.Get_Value() * percentage);
		hsv.Set_Value(value < 0 ? 0 : value > 255 ? 255 : value);
		palette[i] = hsv;
	}
}

// FUNCTION: GAMEMD 0x00538F20
void Interpolate_2X_Scale(Surface *source, Surface *dest, InterpolationMode mode)
{
	if (!source || !dest || source == dest || source->Bytes_Per_Pixel() != sizeof(Pixel32)
		|| dest->Bytes_Per_Pixel() != sizeof(Pixel32)) return;
	const int width = source->Get_Width(), height = source->Get_Height();
	if (width <= 0 || height <= 0 || width > dest->Get_Width() / 2 || height > dest->Get_Height() / 2) return;

	auto src = static_cast<unsigned char const *>(source->Lock());
	if (!src) return;
	auto dst = static_cast<unsigned char *>(dest->Lock());
	if (dst) {
		const int pitch = dest->Stride();
		const int src_pitch = source->Stride();
		for (int y = 0; y < height; ++y) {
			auto row = reinterpret_cast<Pixel32 *>(dst + 2 * y * pitch);
			auto second = reinterpret_cast<Pixel32 *>(dst + (2 * y + 1) * pitch);
			Interpolate_Row(reinterpret_cast<Pixel32 const *>(src + y * src_pitch), row, width);
			if (mode == InterpolationMode::Blend && y > 0) {
				auto prev = reinterpret_cast<Pixel32 const *>(dst + (2 * y - 2) * pitch);
				auto between = reinterpret_cast<Pixel32 *>(dst + (2 * y - 1) * pitch);
				for (int x = 0; x < 2 * width; ++x) between[x] = Midpoint(prev[x], row[x]);
			}
			if (mode == InterpolationMode::Double || (mode == InterpolationMode::Blend && y == height - 1)) {
				memcpy(second, row, 2 * width * sizeof(Pixel32));
			}
		}
		dest->Unlock();
	}
	source->Unlock();
}
