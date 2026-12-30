// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "abuffer.h"
#include "assert.h"
#include <cstdlib>
#include "bsurface.h"
#include "bufferdebug.h"
#define ABUFFER_COLOR  0x007F
#define ABUFFER_MAX    0x8000
#define ABUFFER_BPP    2

// SYNTHETIC: GAMEMD 0x00410CC0 SYMBOL
// _$E2

// FUNCTION: GAMEMD 0x00410CE0
ABuffer::ABuffer(Rect rect) :
	BufferWidth(rect.Width),
	BufferHeight(rect.Height)
{
	Bounds = rect;
	BufferSize = BufferWidth * BufferHeight * ABUFFER_BPP;
	SurfacePtr = new BSurface(BufferWidth, BufferHeight, ABUFFER_BPP);

	Fill(ABUFFER_COLOR);

	BufferStart = (unsigned int)(SurfacePtr->Lock());
	SurfaceOffset = 0;
	BufferEnd = BufferStart + BufferWidth * BufferHeight * ABUFFER_BPP;
	ScrollOffset = ABUFFER_MAX;

	SurfacePtr->Unlock();
}

// FUNCTION: GAMEMD 0x00410DC0
void ABuffer::Copy_To(Surface *surface, Rect rect)
{
	Display_Buffer(*this, surface, rect, 0);
}

// FUNCTION: GAMEMD 0x00410E50
void ABuffer::Release_Surface(void)
{
	delete SurfacePtr;
	SurfacePtr = NULL;
}

// FUNCTION: GAMEMD 0x00410E70
void ABuffer::Set(unsigned int dst, int size, unsigned short value)
{
	// A wrapped span may be just one sample, even at a DWORD boundary.
	auto samples = reinterpret_cast<unsigned short *>(dst);
	for (int i = 0; i < size; ++i) samples[i] = value;
}

// FUNCTION: GAMEMD 0x00410ED0
void ABuffer::Pan(int x, int y, unsigned short value)
{
	int target_col;
	int target_row;
	int x_delta = x;
	int y_delta = y;

	int current_col = (SurfaceOffset / ABUFFER_BPP) % BufferWidth;

	if (abs(x_delta) > BufferWidth || abs(y_delta) > BufferHeight) {
		Fill(value);
		ScrollOffset = ABUFFER_MAX;

	} else {
		target_col = current_col + x_delta;

		if (x_delta != 0) {

			SurfaceOffset += x_delta * ABUFFER_BPP;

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

		int current_row = (SurfaceOffset / ABUFFER_BPP) / BufferWidth;

		if (y_delta != 0) {
			target_row = current_row + y_delta;

			ScrollOffset -= y_delta;

			int prev_offset = SurfaceOffset;

			SurfaceOffset += y_delta * BufferWidth * ABUFFER_BPP;

			unsigned int new_offset = Wrap_Underflow(SurfaceOffset + BufferStart);
			new_offset = Wrap_Overflow(new_offset);
			SurfaceOffset = new_offset - BufferStart;

			if (y_delta < 0) {
				if (target_row < 0) {
					Set(BufferStart, prev_offset / ABUFFER_BPP, value);
					Set(BufferStart + SurfaceOffset, ((BufferWidth * BufferHeight * ABUFFER_BPP) - SurfaceOffset) / ABUFFER_BPP, value);
					return;

				} else {
					Set(BufferStart + SurfaceOffset, (prev_offset - SurfaceOffset) / ABUFFER_BPP, value);
				}

			} else if (target_row >= BufferHeight) {
				Set(BufferStart + prev_offset, ((BufferWidth * BufferHeight * ABUFFER_BPP) - prev_offset) / ABUFFER_BPP, value);
				Set(BufferStart, SurfaceOffset / ABUFFER_BPP, value);
				return;

			} else {
				Set(BufferStart + prev_offset, (SurfaceOffset - prev_offset) / ABUFFER_BPP, value);
			}
		}
	}
}

// FUNCTION: GAMEMD 0x004112D0
bool ABuffer::Fill(unsigned short value)
{
	return(SurfacePtr->Fill_Rect(Rect(0, 0, BufferWidth, BufferHeight), value));
}

// FUNCTION: GAMEMD 0x00411310
bool ABuffer::Fill(unsigned short value, Rect rect)
{
	return(SurfacePtr->Fill_Rect(rect, value));
}

// FUNCTION: GAMEMD 0x00411330
void ABuffer::Update(Rect rect)
{
	rect = Intersect(rect, Rect(0, 0, BufferWidth, BufferHeight));
	if (rect.Width <= 0 || rect.Height <= 0) return;
	unsigned int buffptr = Get_Buffer_Offset(Point2D(rect.X, rect.Y));

	for (int i = 0; i < rect.Height; ++i) {

		unsigned int size;
		if ((buffptr + rect.Width * ABUFFER_BPP) >= BufferEnd) {
			size = (BufferEnd - buffptr) / ABUFFER_BPP;
			Set(buffptr, size, ABUFFER_COLOR);
			Set(BufferStart, rect.Width - size, ABUFFER_COLOR);
		} else {
			Set(buffptr, rect.Width, ABUFFER_COLOR);
		}

		buffptr += BufferWidth * ABUFFER_BPP;
		buffptr = Wrap_Overflow(buffptr);
	}
}

// FUNCTION: GAMEMD 0x004114B0
unsigned int ABuffer::Get_Buffer_Offset(Point2D pos)
{
	// This is a scrolling ring. Clipped effects can request a position
	// just outside the logical rectangle and still address a valid sample.
	if (!BufferSize) return 0;
	if (unsigned(pos.X) < unsigned(BufferWidth) && unsigned(pos.Y) < unsigned(BufferHeight)) {
		const unsigned offset = SurfaceOffset + (pos.Y * BufferWidth + pos.X) * ABUFFER_BPP;
		return BufferStart + (offset < BufferSize ? offset : offset - BufferSize);
	}
	auto offset = (SurfaceOffset + (1LL * pos.Y * BufferWidth + pos.X) * ABUFFER_BPP) % BufferSize;
	if (offset < 0) offset += BufferSize;
	return BufferStart + unsigned(offset);
}

// FUNCTION: GAMEMD 0x004114F0
// Surface::Can_Lock
// FUNCTION: GAMEMD 0x00411500
// Surface::entry_64
// TEMPLATE: GAMEMD 0x00411510
// ?Get_Rect@Surface@@UBE?AV?$TRect@H@@XZ
// FUNCTION: GAMEMD 0x00411540
// Surface::Get_Width
// FUNCTION: GAMEMD 0x00411550
// Surface::Get_Height
// FUNCTION: GAMEMD 0x00411560
// XSurface::Lock
// FUNCTION: GAMEMD 0x00411570
// XSurface::Unlock
// FUNCTION: GAMEMD 0x00411580
// XSurface::Is_Locked
// FUNCTION: GAMEMD 0x00411590
// XSurface::Is_Direct_Draw
// SYNTHETIC: GAMEMD 0x004115A0
// ??_GXSurface@@UAEPAXI@Z
// FUNCTION: GAMEMD 0x004115C0
// Surface::Is_Direct_Draw
// SYNTHETIC: GAMEMD 0x004115D0
// ??_GSurface@@UAEPAXI@Z
// FUNCTION: GAMEMD 0x004115F0
// BSurface::Lock
// FUNCTION: GAMEMD 0x00411630
// BSurface::Bytes_Per_Pixel
// FUNCTION: GAMEMD 0x00411640
// BSurface::Stride
// SYNTHETIC: GAMEMD 0x00411650
// ??_GBSurface@@UAEPAXI@Z
