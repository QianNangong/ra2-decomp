// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "trect.h"

class Surface;

struct SurfaceRegion {

	Point2D Point;

	Rect Bounds;
};

class StaticBufferClass
{
	public:
		StaticBufferClass(int size);
		~StaticBufferClass(void);

		struct Entry {

			short X;
			short Y;

			unsigned short Width;
			unsigned short Height;

			unsigned char * Data;
		};

		StaticBufferClass::Entry * Add(Surface & surface, SurfaceRegion const & region);
		StaticBufferClass::Entry * Add(Surface & surface, Rect const & cliprect, short x, short y);

		unsigned char * Reserve(int size)
		{
			if (!Buffer || size < 0 || unsigned(size) > Size - unsigned(Cursor - Buffer)) return nullptr;
			auto *old = Cursor;
			Cursor += size;
			return old;
		}

		void Reset(void) { Cursor = Buffer; }

	private:

		unsigned int Size;

		unsigned char * Buffer;

		unsigned char * Cursor;
};
