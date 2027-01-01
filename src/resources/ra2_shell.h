// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

// RA2 has two sets of shell art. The 640x400 mode uses the small artwork,
// shortening the top panel so the bottom button still has its own row.
namespace RA2Shell {
	struct Frame {
		int x, y, width, height;
		bool Small() const { return width == 640; }
		int Shortfall() const { return height < 480 ? 480 - height : 0; }
	};

	inline Frame Layout(int width, int height)
	{
		const bool use_small = width < 800 || height < 600;
		const int w = use_small ? 640 : 800;
		const int h = use_small ? (height < 480 ? height : 480) : 600;
		return {(width - w) / 2, (height - h) / 2, w, h};
	}
}
