// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include <climits>

// VQA memory callbacks take signed 32-bit byte counts even on modern MSVC.
constexpr int VQA_Image_Bytes(unsigned width, unsigned height, unsigned color_mode)
{
	const unsigned sample_size = color_mode == 1 || color_mode == 4 ? 2 : 1;
	if (!width || !height || width > INT_MAX / height / sample_size) return 0;
	return static_cast<int>(width * height * sample_size);
}
