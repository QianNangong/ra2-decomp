// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

// The high byte is unused. A little-endian pixel is B, G, R, X in memory.
using Pixel32 = unsigned int;
static_assert(sizeof(Pixel32) == 4, "The framebuffer requires 32-bit pixels");

constexpr Pixel32 Pack_RGB32(unsigned r, unsigned g, unsigned b)
{
	return ((r & 255u) << 16) | ((g & 255u) << 8) | (b & 255u);
}

constexpr Pixel32 Blend_RGB32(Pixel32 source, Pixel32 dest, unsigned percent)
{
	if (percent >= 100) return source;
	if (percent == 0) return dest;

	const unsigned inverse = 100 - percent;
	const unsigned red = (((source >> 16) & 255) * percent + ((dest >> 16) & 255) * inverse) / 100;
	const unsigned green = (((source >> 8) & 255) * percent + ((dest >> 8) & 255) * inverse) / 100;
	const unsigned blue = ((source & 255) * percent + (dest & 255) * inverse) / 100;
	return Pack_RGB32(red, green, blue);
}

// Round each component of a half blend up independently. Applying the same
// operation twice gives the exact 25% and 75% factors without darkening flat
// colors or carrying low bits between red, green and blue.
constexpr Pixel32 Average_RGB32(Pixel32 a, Pixel32 b)
{
	return ((a | b) - (((a ^ b) & 0x00fefefeu) >> 1)) & 0x00ffffffu;
}

template<unsigned Transparency>
constexpr Pixel32 Translucent_RGB32(Pixel32 source, Pixel32 destination)
{
	static_assert(Transparency == 25 || Transparency == 50 || Transparency == 75);
	const Pixel32 half = Average_RGB32(source, destination);
	if constexpr (Transparency == 25) return Average_RGB32(source, half);
	if constexpr (Transparency == 75) return Average_RGB32(half, destination);
	return half;
}
