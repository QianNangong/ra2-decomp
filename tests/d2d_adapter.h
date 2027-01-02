// SPDX-License-Identifier: GPL-3.0-or-later
// For the test executable only. Never change Windows graphics preferences.
#pragma once

#include <d2d1.h>
#include "pixel32.h"

namespace TestAdapter {
	inline int index = -1;
	inline bool verify = false;
	inline unsigned checked = 0;
	inline bool failed = false;
	ID2D1RenderTarget *Target();
	void Reset();
	HRESULT Create(ID2D1Factory *factory, D2D1_SIZE_U size, D2D1_PIXEL_FORMAT format);
	HRESULT Submit(const Pixel32 *pixels, int stride);
}
