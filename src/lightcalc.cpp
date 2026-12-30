// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "rect.h"
#include "lightcalc.h"
#include "terrain_light.h"
#include "globals.h"
#include "goptions.h"
#include "sun.h"

// SYNTHETIC: GAMEMD 0x005558C0 SYMBOL
// _$E2

// FUNCTION: GAMEMD 0x005558E0
void Adjust_Tile_RGB(int & intensity, int & light, int & red, int & green, int & blue)
{
	intensity = TerrainLight::Normalize(red, green, blue);
	light = TerrainLight::Limit(int((1LL * light * intensity) >> 16));
}

// FUNCTION: GAMEMD 0x00555AC0
void Clamp_Tile_RGB(int & red, int & green, int & blue)
{
	red = min(red, NORMAL_LIGHT);
	green = min(green, NORMAL_LIGHT);
	blue = min(blue, NORMAL_LIGHT);

	red = max(red, 0);
	green = max(green, 0);
	blue = max(blue, 0);

	switch (Options.DetailLevel) {
		case 0:
			red &= ~((1 << 7) - 1);
			green &= ~((1 << 7) - 1);
			blue &= ~((1 << 7) - 1);
			break;
		case 1:
			red &= ~((1 << 6) - 1);
			green &= ~((1 << 6) - 1);
			blue &= ~((1 << 6) - 1);
			break;
		case 2:
			red &= ~((1 << 5) - 1);
			green &= ~((1 << 5) - 1);
			blue &= ~((1 << 5) - 1);
			break;
	}
}
