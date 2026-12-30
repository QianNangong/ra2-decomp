/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include "win.h"
#include "palette.h"

extern bool WindowedMode;
extern bool SurfacesRestored;
extern unsigned char CurrentPalette[768];
extern int VideoModeWidth;
extern int VideoModeHeight;
extern int VideoModeBitsPerPixel;

bool Set_Video_Mode(HWND window, int width, int height, int bits);
void Reset_Video_Mode();
void Wait_Blit();
int *EnumDisplayModes(DWORD minw, DWORD minh, DWORD maxw, DWORD maxh, DWORD bits);
void Set_Palette(const PaletteClass &palette, int time = 0, void (*callback)() = nullptr);
void Set_Palette(const void *palette);

extern void (*Misc_Focus_Loss_Function)();
extern void (*Misc_Focus_Restore_Function)();
extern void (*Audio_Focus_Loss_Function)();

void __cdecl Prog_End();
void Delay(int duration);

extern "C" {
	WORD __cdecl Processor();
	WORD __cdecl Operating_System();
	int __cdecl Clip_Rect(int *x, int *y, int *dw, int *dh, int width, int height);
	int __cdecl Confine_Rect(int *x, int *y, int dw, int dh, int width, int height);
}
