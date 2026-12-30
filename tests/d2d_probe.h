// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <windows.h>

// The standalone display test still creates real Direct2D HWND targets.
// Only reduce the reported default limit or fail a single allocation.
namespace D2DProbe {
	inline unsigned default_targets = 0, software_targets = 0, bitmaps = 0;
	inline UINT default_limit = UINT_MAX;
	inline HRESULT bitmap_failure = S_OK;
}
