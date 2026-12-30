// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

namespace {
int Outcode(long long x, long long y, int width, int height)
{
	return ((x < 0) << 3) | ((x > width) << 2) | ((y < 0) << 1) | (y > height);
}

bool Confine_Axis(int &pos, int size, int limit)
{
	if (pos <= 0) {
		pos = 0;
	} else if (static_cast<long long>(pos) + size > limit) {
		pos = limit - size;
	} else {
		return false;
	}
	return true;
}
}

// FUNCTION: GAMEMD 0x007C5DB0
extern "C" int __cdecl Clip_Rect(int *x, int *y, int *w, int *h, int width, int height)
{
	const int start = Outcode(*x, *y, width, height);
	const int end = Outcode(static_cast<long long>(*x) + *w, static_cast<long long>(*y) + *h, width, height);
	if (start & end) return -1;
	if (!(start | end)) return 0;

	if (start & 8) {
		*w += *x;
		*x = 0;
	}
	if (start & 2) {
		*h += *y;
		*y = 0;
	}
	if (end & 4) {
		*w = width - *x;
		if (*w <= 0) return -1;
	}
	if (end & 1) {
		*h = height - *y;
		if (*h <= 0) return -1;
	}
	return 1;
}

// FUNCTION: GAMEMD 0x007C5E7E
extern "C" int __cdecl Confine_Rect(int *x, int *y, int w, int h, int width, int height)
{
	// An origin exactly on a lower edge counts as confined in this API.
	const bool shifted_x = Confine_Axis(*x, w, width);
	const bool shifted_y = Confine_Axis(*y, h, height);
	return shifted_x || shifted_y;
}
