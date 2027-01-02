// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include <algorithm>
#include <vector>
#include <utility>
#include "always.h"
#include "misc.h"
#include "d2d_display.h"

bool WindowedMode = false;
bool SurfacesRestored = false;
int VideoModeWidth = 0;
int VideoModeHeight = 0;
int VideoModeBitsPerPixel = 32;
unsigned char CurrentPalette[768];

bool Set_Video_Mode(HWND window, int width, int height, int bits)
{
	if (bits != 32 || !Display::SetMode(window, width, height)) return false;
	VideoModeWidth = width;
	VideoModeHeight = height;
	return true;
}

void Reset_Video_Mode()
{
	Display::Shutdown();
	VideoModeWidth = VideoModeHeight = 0;
}

void Wait_Blit()
{
	Display::FlushPending();
}

// Asset palettes are source data for sprite remapping and video decoding.
void Set_Palette(const PaletteClass &palette, int, void (*)())
{
	Set_Palette(&palette[0]);
}

void Set_Palette(const void *palette)
{
	if (palette && palette != CurrentPalette) memmove(CurrentPalette, palette, sizeof(CurrentPalette));
}

int *EnumDisplayModes(DWORD minw, DWORD minh, DWORD maxw, DWORD maxh, DWORD bits)
{
	if (bits != 32) return nullptr;
	std::vector<std::pair<int, int>> modes;
	auto add = [&](DWORD width, DWORD height) {
		if (width >= minw && width <= maxw && height >= minh && height <= maxh &&
			width <= Display::MaxDimension && height <= Display::MaxDimension) {
			modes.emplace_back(width, height);
		}
	};

	// Logical resolutions do not depend on the monitor's supported refresh rates.
	add(640, 480);
	add(800, 600);
	add(1024, 768);
	add(VideoModeWidth, VideoModeHeight);
	add(GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
	DEVMODEA mode = {};
	mode.dmSize = sizeof(mode);
	for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &mode); ++i) {
		if (mode.dmBitsPerPel == 32) add(mode.dmPelsWidth, mode.dmPelsHeight);
	}
	if (modes.empty()) return nullptr;
	std::sort(modes.begin(), modes.end());
	modes.erase(std::unique(modes.begin(), modes.end()), modes.end());
	int *result = new int[2 * modes.size() + 1];
	if (!result) return nullptr;
	int *out = result;
	for (const auto &size : modes) {
		*out++ = size.first;
		*out++ = size.second;
	}
	*out = 0;
	return result;
}
