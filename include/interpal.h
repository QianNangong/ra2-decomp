// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

class Surface;
class PaletteClass;

enum class InterpolationMode { Scanlines, Double, Blend };

void Interpolate_2X_Scale(Surface *source, Surface *dest, InterpolationMode mode);
void Increase_Palette_Luminance(PaletteClass &palette, double percentage);
