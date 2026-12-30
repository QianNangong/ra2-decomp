// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "stbuffer.h"
#include "rle.h"
#include "surface.h"
#include <climits>
#include <new>

// SYNTHETIC: GAMEMD 0x006C8990 SYMBOL
// _$E2

// FUNCTION: GAMEMD 0x006C89B0
StaticBufferClass::StaticBufferClass(int size)
{
	Size = size > 0 ? size : 0;
	Buffer = Size ? new unsigned char[Size] : nullptr;
	Cursor = Buffer;
}

// FUNCTION: GAMEMD 0x006C89D0
StaticBufferClass::~StaticBufferClass(void)
{
	if (Buffer != NULL) {
		delete [] Buffer;
	}
}

// FUNCTION: GAMEMD 0x006C89E0
StaticBufferClass::Entry * StaticBufferClass::Add(Surface &surface, SurfaceRegion const &region)
{
	if (region.Point.X < SHRT_MIN || region.Point.X > SHRT_MAX || region.Point.Y < SHRT_MIN || region.Point.Y > SHRT_MAX)
		return nullptr;
	return Add(surface, region.Bounds, short(region.Point.X), short(region.Point.Y));
}

// FUNCTION: GAMEMD 0x006C8B10
StaticBufferClass::Entry * StaticBufferClass::Add(Surface &surface, Rect const &rect, short x, short y)
{
	if (surface.Bytes_Per_Pixel() != 1 || rect.Width <= 0 || rect.Width > (USHRT_MAX - 2) / 2 ||
		rect.Height <= 0 || rect.Height > USHRT_MAX || rect.X < 0 || rect.Y < 0 ||
		rect.X > surface.Get_Width() - rect.Width || rect.Y > surface.Get_Height() - rect.Height) return nullptr;
	auto *row = static_cast<const unsigned char *>(surface.Lock(rect.TopLeft));
	if (!row) return nullptr;

	// A sparse row may occupy more bytes than the uncompressed source.
	// Preflight each row and roll back the entire entry if the cache is full.
	auto *saved = Cursor;
	const int padding = int((alignof(Entry) - (size_t(Cursor) % alignof(Entry))) % alignof(Entry));
	auto *storage = Reserve(padding + sizeof(Entry));
	Entry *header = nullptr;
	if (storage) {
		header = new (storage + padding) Entry{x, y, static_cast<unsigned short>(rect.Width),
			static_cast<unsigned short>(rect.Height), Cursor};
		RLEEngine rle;
		for (int line = 0; line < rect.Height; ++line) {
			const int size = rle.Line_Compress(row, nullptr, rect.Width);
			auto *dest = Reserve(size);
			if (!dest || rle.Line_Compress(row, dest, rect.Width) != size) {
				header = nullptr;
				Cursor = saved;
				break;
			}
			if (line + 1 < rect.Height) row += surface.Stride();
		}
	}
	surface.Unlock();
	return header;
}
