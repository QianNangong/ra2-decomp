// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include "pixel32.h"
#include "surface.h"

// Display a circular, single-channel buffer for diagnostics. Its samples are
// either 8-bit light levels or 16-bit depths. Neither is a packed RGB color.
template<class Buffer>
void Display_Buffer(Buffer &source, Surface *dest, Rect bounds, unsigned shift)
{
	if (!dest || dest->Bytes_Per_Pixel() != sizeof(Pixel32)) return;
	Rect area = Intersect(dest->Get_Rect(), bounds);
	if (!area.Is_Valid()) return;
	auto output = static_cast<unsigned char *>(dest->Lock(area.Top_Left()));
	if (!output) return;
	unsigned row = source.Get_Buffer_Offset(area.Top_Left() - bounds.Top_Left());
	const int pitch = dest->Stride();
	for (int y = 0; y < area.Height; ++y) {
		auto pixels = reinterpret_cast<Pixel32 *>(output + y * pitch);
		unsigned pos = row;
		for (int x = 0; x < area.Width; ++x) {
			const unsigned value = (*reinterpret_cast<unsigned short const *>(pos) >> shift) & 255;
			pixels[x] = Pack_RGB32(value, value, value);
			pos = source.Wrap_Overflow(pos + sizeof(unsigned short));
		}
		row = source.Wrap_Overflow(row + source.Get_Buffer_Width() * sizeof(unsigned short));
	}
	dest->Unlock();
}
