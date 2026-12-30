// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "pixel32.h"

// VQA delta frames reference previous samples. Keep the codec's integer
// samples untouched and expand only the area copied to the game surface.
namespace MoviePixels {
	constexpr unsigned Expand5(unsigned c) { return (c << 3) | (c >> 2); }
	constexpr unsigned Expand6(unsigned c) { return (c << 2) | (c >> 4); }

	inline void UpdatePalette(Pixel32 *palette, unsigned char const *rgb, int count)
	{
		for (int i = 0; i < 256 && count >= 3; ++i, count -= 3, rgb += 3) {
			palette[i] = Pack_RGB32(Expand6(rgb[0]), Expand6(rgb[1]), Expand6(rgb[2]));
		}
	}

	inline void ExpandRow(Pixel32 *dest, unsigned char const *source, int width, Pixel32 const *palette)
	{
		if (palette) {
			for (int x = 0; x < width; ++x) dest[x] = palette[source[x]];
		} else {
			for (int x = 0; x < width; ++x, source += 2) {
				unsigned rgb = source[0] | (source[1] << 8);
				if (rgb & 0x8000) continue;
				dest[x] = Pack_RGB32(Expand5(rgb >> 10), Expand5((rgb >> 5) & 31), Expand5(rgb & 31));
			}
		}
	}
}
