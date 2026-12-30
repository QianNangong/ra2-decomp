// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

// A one-byte literal can separate two three-byte absolute matches. Count the literal flags and terminator.
inline int LCW_Block_Margin(int blocksize)
{
	return (blocksize + 3) / 4 + 1;
}

bool LCW_Decode_Block(void const *source, unsigned in_size, void *dest, unsigned out_size);
