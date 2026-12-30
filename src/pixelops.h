// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include "pixel32.h"
#include "spotflag.hh"

constexpr Pixel32 Apply_Spotlight(Pixel32 pixel, unsigned char intensity, unsigned flags)
{
	const bool darken = (flags & SPOTLIGHT_NO_COLOR) != 0;
	const unsigned scale = darken ? 256 - intensity : 256 + intensity;
	const auto adjust = [=](unsigned channel, unsigned disabled) {
		if (!darken && (flags & disabled)) return channel;
		const unsigned result = (channel * scale) >> 8;
		return result > 255 ? 255u : result;
	};
	return Pack_RGB32(adjust((pixel >> 16) & 255, SPOTLIGHT_NO_RED),
		adjust((pixel >> 8) & 255, SPOTLIGHT_NO_GREEN), adjust(pixel & 255, SPOTLIGHT_NO_BLUE));
}

constexpr Pixel32 Midpoint(Pixel32 a, Pixel32 b)
{
	return (a & b) + (((a ^ b) >> 1) & 0x007f7f7f);
}

inline void Interpolate_Row(Pixel32 const *src, Pixel32 *dest, int width)
{
	for (int x = 0; x < width; ++x) {
		dest[2 * x] = src[x];
		dest[2 * x + 1] = x + 1 < width ? Midpoint(src[x], src[x + 1]) : src[x];
	}
}
