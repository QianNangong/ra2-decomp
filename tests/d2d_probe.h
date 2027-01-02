// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <windows.h>
#include <d2d1.h>

namespace Display {
	struct Viewport;
	struct UploadPlan;
	void TestDraw(ID2D1RenderTarget *canvas, ID2D1Bitmap *image, const Viewport &box, const UploadPlan *updates);
	// Borrowed until the next call to the display backend.
	void TestResources(ID2D1RenderTarget *&target, ID2D1Bitmap *&image);
}

// The standalone display test still creates real Direct2D HWND targets.
// Exercise target limits, bitmap creation failures and the full-upload fallback.
namespace D2DProbe {
	inline unsigned default_targets = 0, software_targets = 0, bitmaps = 0;
	inline UINT default_limit = UINT_MAX;
	inline HRESULT bitmap_failure = S_OK;
	inline unsigned origin_shifts = 0, strip_copies = 0, packed_uploads = 0;
	inline bool disable_scroll = false;
	inline unsigned partial_draws = 0;
	inline bool deny_retention = false;
}
