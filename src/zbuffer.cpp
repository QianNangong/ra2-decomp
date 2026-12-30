// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "_zbuffer.h"
#include "zbuffer.h"
#include "assert.h"
#include "bsurface.h"
#include "bufferdebug.h"
#include <cstdlib>
#define ZBUFFER_COLOR  0xFFFF
#define ZBUFFER_BPP    2

// SYNTHETIC: GAMEMD 0x007BC950 SYMBOL
// _$E2

// FUNCTION: GAMEMD 0x007BC970
ZBuffer::ZBuffer(Rect rect) :
	BufferWidth(rect.Width),
	BufferHeight(rect.Height)
{
	Bounds = rect;
	BufferSize = BufferWidth * BufferHeight * ZBUFFER_BPP;
	SurfacePtr = new BSurface(BufferWidth, BufferHeight, ZBUFFER_BPP);

	Fill(ZBUFFER_COLOR);

	BufferStart = (unsigned int)(SurfacePtr->Lock());
	SurfaceOffset = 0;
	BufferEnd = BufferStart + BufferWidth * BufferHeight * ZBUFFER_BPP;
	ScrollOffset = ZBUFFER_MAX;

	SurfacePtr->Unlock();
}

// FUNCTION: GAMEMD 0x007BCA50
void ZBuffer::Copy_To(Surface *surface, Rect rect)
{
	Display_Buffer(*this, surface, rect, 8);
}

// FUNCTION: GAMEMD 0x007BCAE0
void ZBuffer::Release_Surface(void)
{
	delete SurfacePtr;
}

// FUNCTION: GAMEMD 0x007BCAF0
void ZBuffer::Set(unsigned int dst, int size, unsigned short value)
{
	// A wrapped span may be just one sample, even at a DWORD boundary.
	auto samples = reinterpret_cast<unsigned short *>(dst);
	for (int i = 0; i < size; ++i) samples[i] = value;
}

// FUNCTION: GAMEMD 0x007BCB50
void ZBuffer::Pan(int x, int y, unsigned short value)
{
	int target_col;
	int target_row;
	int x_delta = x;
	int y_delta = y;

	int current_col = (SurfaceOffset / ZBUFFER_BPP) % BufferWidth;

	if (abs(x_delta) > BufferWidth || abs(y_delta) > BufferHeight) {
		Fill(value);
		ScrollOffset = ZBUFFER_MAX;

	} else {
		target_col = current_col + x_delta;

		if (x_delta != 0) {

			SurfaceOffset += x_delta * ZBUFFER_BPP;

			unsigned int new_offset = Wrap_Underflow(SurfaceOffset + BufferStart);
			new_offset = Wrap_Overflow(new_offset);
			SurfaceOffset = new_offset - BufferStart;

			if (x_delta < 0) {
				if (target_col < 0) {
					Fill(value, Rect(0, 0, current_col, BufferHeight));
					target_col += BufferWidth;
					Fill(value, Rect(target_col, 0, BufferWidth - target_col, BufferHeight));

				} else {
					Fill(value, Rect(target_col, 0, -x_delta, BufferHeight));
				}

			} else if (target_col >= BufferWidth) {
				Fill(value, Rect(current_col, 0, BufferWidth - current_col, BufferHeight));
				target_col -= BufferWidth;
				Fill(value, Rect(0, 0, target_col, BufferHeight));

			} else {
				Fill(value, Rect(current_col, 0, x_delta, BufferHeight));
			}
		}

		int current_row = (SurfaceOffset / ZBUFFER_BPP) / BufferWidth;

		if (y_delta != 0) {
			target_row = current_row + y_delta;

			ScrollOffset -= y_delta;

			int prev_offset = SurfaceOffset;

			SurfaceOffset += y_delta * BufferWidth * ZBUFFER_BPP;

			unsigned int new_offset = Wrap_Underflow(SurfaceOffset + BufferStart);
			new_offset = Wrap_Overflow(new_offset);
			SurfaceOffset = new_offset - BufferStart;

			if (y_delta < 0) {
				if (target_row < 0) {
					Set(BufferStart, prev_offset / ZBUFFER_BPP, value);
					Set(BufferStart + SurfaceOffset, ((BufferWidth * BufferHeight * ZBUFFER_BPP) - SurfaceOffset) / ZBUFFER_BPP, value);
					return;
				}
				Set(BufferStart + SurfaceOffset, (prev_offset - SurfaceOffset) / ZBUFFER_BPP, value);
				return;
			}
			if (target_row >= BufferHeight) {
				Set(BufferStart + prev_offset, ((BufferWidth * BufferHeight * ZBUFFER_BPP) - prev_offset) / ZBUFFER_BPP, value);
				Set(BufferStart, SurfaceOffset / ZBUFFER_BPP, value);
				return;
			}
			Set(BufferStart + prev_offset, (SurfaceOffset - prev_offset) / ZBUFFER_BPP, value);
		}
	}
}


// FUNCTION: GAMEMD 0x007BCF50
bool ZBuffer::Fill(unsigned short value)
{
	return(SurfacePtr->Fill_Rect(Rect(0, 0, BufferWidth, BufferHeight), value));
}

// FUNCTION: GAMEMD 0x007BCF90
bool ZBuffer::Fill(unsigned short value, Rect rect)
{
	return(SurfacePtr->Fill_Rect(rect, value));
}

// FUNCTION: GAMEMD 0x007BCFB0
void ZBuffer::Update(Rect rect)
{
	rect = Intersect(rect, Rect(0, 0, BufferWidth, BufferHeight));
	if (rect.Width <= 0 || rect.Height <= 0) return;
	unsigned int buffptr = Get_Buffer_Offset(Point2D(rect.X, rect.Y));

	for (int i = 0; i < rect.Height; ++i) {

		unsigned int size;
		if ((buffptr + rect.Width * ZBUFFER_BPP) >= BufferEnd) {
			size = (BufferEnd - buffptr) / ZBUFFER_BPP;
			Set(buffptr, size, ZBUFFER_COLOR);
			Set(BufferStart, rect.Width - size, ZBUFFER_COLOR);
		} else {
			Set(buffptr, rect.Width, ZBUFFER_COLOR);
		}

		buffptr += BufferWidth * ZBUFFER_BPP;
		buffptr = Wrap_Overflow(buffptr);
	}
}

// FUNCTION: GAMEMD 0x007BD130
unsigned int ZBuffer::Get_Buffer_Offset(Point2D pos)
{
	// This is a scrolling ring. Clipped effects can request a position
	// just outside the logical rectangle and still address a valid sample.
	if (!BufferSize) return 0;
	if (unsigned(pos.X) < unsigned(BufferWidth) && unsigned(pos.Y) < unsigned(BufferHeight)) {
		const unsigned offset = SurfaceOffset + (pos.Y * BufferWidth + pos.X) * ZBUFFER_BPP;
		return BufferStart + (offset < BufferSize ? offset : offset - BufferSize);
	}
	auto offset = (SurfaceOffset + (1LL * pos.Y * BufferWidth + pos.X) * ZBUFFER_BPP) % BufferSize;
	if (offset < 0) offset += BufferSize;
	return BufferStart + unsigned(offset);
}
