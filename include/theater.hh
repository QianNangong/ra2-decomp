// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "game_edition.h"

enum TheaterType {
	THEATER_NONE=-1,

	THEATER_TEMPERATE,
	THEATER_SNOW,
	THEATER_URBAN,
	THEATER_DESERT,
	THEATER_NEW_URBAN,
	THEATER_LUNAR,

	THEATER_COUNT,
	THEATER_FIRST=0
};

// The final three terrain sets and their tile archives are exclusive to YR.
inline bool Theater_Available(TheaterType theater)
{
	return static_cast<unsigned>(theater) <
		static_cast<unsigned>(Edition::IsRA2() ? THEATER_DESERT : THEATER_COUNT);
}
