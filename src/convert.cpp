// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"

#include "convert.h"
#include <array>

#include "blitblit.h"
#include "dsurface.h"
#include "rlerle.h"
#include "vector.h"

// SYNTHETIC: GAMEMD 0x0048E680 SYMBOL
// _$E3

DynamicVectorClass<ConvertClass *> ConvertClass::Drawers;

// SYNTHETIC: GAMEMD 0x0048E6A0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x0048E6E0 SYMBOL
// _$E26

// FUNCTION: GAMEMD 0x0048E740
ConvertClass::ConvertClass(PaletteClass const & artpalette, PaletteClass const & screenpalette, Surface const & surface, int intensity_levels, bool quick_init) :
	PlainBlitter(NULL),
	TransBlitter(NULL),
	ShadowBlitter(NULL),
	RemapBlitter(NULL),
	Translucent1Blitter(NULL),
	Translucent2Blitter(NULL),
	Translucent3Blitter(NULL),
	BlitPlainXlatZReadPtr(NULL),
	BlitTransXlatZReadPtr(NULL),
	BlitTransDarkenZReadPtr(NULL),
	BlitTransZRemapXlatZReadPtr(NULL),
	BlitTransLucent75ZReadPtr(NULL),
	BlitTransLucent50ZReadPtr(NULL),
	BlitTransLucent25ZReadPtr(NULL),
	BlitTransLucent75ZReadWarpPtr(NULL),
	BlitTransLucent50ZReadWarpPtr(NULL),
	BlitTransLucent25ZReadWarpPtr(NULL),
	BlitPlainXlatZReadWritePtr(NULL),
	BlitTransXlatZReadWritePtr(NULL),
	BlitTransDarkenZReadWritePtr(NULL),
	BlitTransZRemapXlatZReadWritePtr(NULL),
	BlitTransLucent75ZReadWritePtr(NULL),
	BlitTransLucent50ZReadWritePtr(NULL),
	BlitTransLucent25ZReadWritePtr(NULL),
	BlitPlainXlatAlphaPtr(NULL),
	BlitTransXlatAlphaPtr(NULL),
	BlitTransZRemapXlatAlphaPtr(NULL),
	BlitTransLucent75AlphaPtr(NULL),
	BlitTransLucent50AlphaPtr(NULL),
	BlitTransLucent25AlphaPtr(NULL),
	BlitTransXlatWriteAlphaPtr(NULL),
	BlitTransXlatMultWriteAlphaPtr(NULL),
	BlitTranslucentWriteAlphaPtr(NULL),
	BlitTranslucent50NonzeroAlphaPtr(NULL),
	BlitTranslucent50ZeroAlphaPtr(NULL),
	BlitPlainXlatAlphaZReadPtr(NULL),
	BlitTransXlatAlphaZReadPtr(NULL),
	BlitTransZRemapXlatAlphaZReadPtr(NULL),
	BlitTransLucent75AlphaZReadPtr(NULL),
	BlitTransLucent50AlphaZReadPtr(NULL),
	BlitTransLucent25AlphaZReadPtr(NULL),
	BlitTransLucent75AlphaZReadWarpPtr(NULL),
	BlitTransLucent50AlphaZReadWarpPtr(NULL),
	BlitTransLucent25AlphaZReadWarpPtr(NULL),
	BlitPlainXlatAlphaZReadWritePtr(NULL),
	BlitTransXlatAlphaZReadWritePtr(NULL),
	BlitTransZRemapXlatAlphaZReadWritePtr(NULL),
	BlitTransLucent75AlphaZReadWritePtr(NULL),
	BlitTransLucent50AlphaZReadWritePtr(NULL),
	BlitTransLucent25AlphaZReadWritePtr(NULL),
	RLETransBlitter(NULL),
	RLEShadowBlitter(NULL),
	RLERemapBlitter(NULL),
	RLETranslucent1Blitter(NULL),
	RLETranslucent2Blitter(NULL),
	RLETranslucent3Blitter(NULL),
	RLEBlitTransXlatZReadPtr(NULL),
	RLEBlitTransZRemapXlatZReadPtr(NULL),
	RLEBlitTransDarkenZReadPtr(NULL),
	RLEBlitTransLucent75ZReadPtr(NULL),
	RLEBlitTransLucent50ZReadPtr(NULL),
	RLEBlitTransLucent25ZReadPtr(NULL),
	RLEBlitTransLucent75ZReadWarpPtr(NULL),
	RLEBlitTransLucent50ZReadWarpPtr(NULL),
	RLEBlitTransLucent25ZReadWarpPtr(NULL),
	RLEBlitTransXlatZReadWritePtr(NULL),
	RLEBlitTransZRemapXlatZReadWritePtr(NULL),
	RLEBlitTransDarkenZReadWritePtr(NULL),
	RLEBlitTransLucent75ZReadWritePtr(NULL),
	RLEBlitTransLucent50ZReadWritePtr(NULL),
	RLEBlitTransLucent25ZReadWritePtr(NULL),
	RLEBlitTransXlatAlphaPtr(NULL),
	RLEBlitTransZRemapXlatAlphaPtr(NULL),
	RLEBlitTransLucent75AlphaPtr(NULL),
	RLEBlitTransLucent50AlphaPtr(NULL),
	RLEBlitTransLucent25AlphaPtr(NULL),
	RLEBlitTransXlatAlphaZReadPtr(NULL),
	RLEBlitTransZRemapXlatAlphaZReadPtr(NULL),
	RLEBlitTransLucent75AlphaZReadPtr(NULL),
	RLEBlitTransLucent50AlphaZReadPtr(NULL),
	RLEBlitTransLucent25AlphaZReadPtr(NULL),
	RLEBlitTransLucent75AlphaZReadWarpPtr(NULL),
	RLEBlitTransLucent50AlphaZReadWarpPtr(NULL),
	RLEBlitTransLucent25AlphaZReadWarpPtr(NULL),
	RLEBlitTransXlatAlphaZReadWritePtr(NULL),
	RLEBlitTransZRemapXlatAlphaZReadWritePtr(NULL),
	RLEBlitTransLucent75AlphaZReadWritePtr(NULL),
	RLEBlitTransLucent50AlphaZReadWritePtr(NULL),
	RLEBlitTransLucent25AlphaZReadWritePtr(NULL),
	IntensityLevels(intensity_levels),
	IntensityTranslator(NULL),
	Translator(NULL),
	RemapTable(NULL)
{
	if (IntensityLevels < 1) {
		IntensityLevels = 1;
	}

	// Unit body, barrel and turret are composited as original palette
	// indices. These are source data for the final 32-bit house-color blit.
	if (surface.Bytes_Per_Pixel() == 1) {
		Create_Blitters();
		Drawers.Add(this);
		return;
	}

	IntensityTranslator = new Pixel32[256 * IntensityLevels]();
	Translator = IntensityTranslator + 256 * ((IntensityLevels - 1) / 2);
	if (!quick_init) {
		DSurface::Build_Remap_Table(IntensityTranslator, IntensityLevels, artpalette);
	}
	HalfbrightMask = DSurface::Get_Halfbright_Mask();
	QuarterbrightMask = DSurface::Get_Quarterbright_Mask();

	if (!quick_init) {
		Create_Blitters();
	}

	Drawers.Add(this);
}

// FUNCTION: GAMEMD 0x0048EBF0
void ConvertClass::Create_Blitters(void)
{
	if (Is_Index_Buffer()) {
		static constexpr auto identity = [] {
			std::array<unsigned char, 256> indices{};
			for (int i = 0; i < 256; ++i) indices[i] = static_cast<unsigned char>(i);
			return indices;
		}();
		PlainBlitter = new BlitPlain<unsigned char>();
		TransBlitter = new BlitTrans<unsigned char>();
		RLETransBlitter = new RLEBlitTransXlat<unsigned char>(identity.data());
		return;
	}

	PlainBlitter = new BlitPlainXlat<Pixel32>(Translator);
	TransBlitter = new BlitTransXlat<Pixel32>(Translator);
	RemapBlitter = new BlitTransZRemapXlat<Pixel32>(&RemapTable, Translator);
	ShadowBlitter = new BlitTransDarken<Pixel32>(HalfbrightMask);
	Translucent1Blitter = new BlitTransLucent75<Pixel32>(Translator, QuarterbrightMask);
	Translucent2Blitter = new BlitTransLucent50<Pixel32>(Translator, HalfbrightMask);
	Translucent3Blitter = new BlitTransLucent25<Pixel32>(Translator, QuarterbrightMask);

	BlitPlainXlatZReadPtr = new BlitPlainXlatZRead<Pixel32>(Translator);
	BlitTransXlatZReadPtr = new BlitTransXlatZRead<Pixel32>(Translator);
	BlitTransZRemapXlatZReadPtr = new BlitTransZRemapXlatZRead<Pixel32>(&RemapTable, Translator);
	BlitTransDarkenZReadPtr = new BlitTransDarkenZRead<Pixel32>(HalfbrightMask);
	BlitTransLucent75ZReadPtr = new BlitTransLucent75ZRead<Pixel32>(Translator, QuarterbrightMask);
	BlitTransLucent50ZReadPtr = new BlitTransLucent50ZRead<Pixel32>(Translator, HalfbrightMask);
	BlitTransLucent25ZReadPtr = new BlitTransLucent25ZRead<Pixel32>(Translator, QuarterbrightMask);
	BlitTransLucent75ZReadWarpPtr = new BlitTransLucent75ZReadWarp<Pixel32>(Translator, QuarterbrightMask);
	BlitTransLucent50ZReadWarpPtr = new BlitTransLucent50ZReadWarp<Pixel32>(Translator, HalfbrightMask);
	BlitTransLucent25ZReadWarpPtr = new BlitTransLucent25ZReadWarp<Pixel32>(Translator, QuarterbrightMask);

	BlitPlainXlatZReadWritePtr = new BlitPlainXlatZReadWrite<Pixel32>(Translator);
	BlitTransXlatZReadWritePtr = new BlitTransXlatZReadWrite<Pixel32>(Translator);
	BlitTransZRemapXlatZReadWritePtr = new BlitTransZRemapXlatZReadWrite<Pixel32>(&RemapTable, Translator);
	BlitTransDarkenZReadWritePtr = new BlitTransDarkenZReadWrite<Pixel32>(HalfbrightMask);
	BlitTransLucent75ZReadWritePtr = new BlitTransLucent75ZReadWrite<Pixel32>(Translator, QuarterbrightMask);
	BlitTransLucent50ZReadWritePtr = new BlitTransLucent50ZReadWrite<Pixel32>(Translator, HalfbrightMask);
	BlitTransLucent25ZReadWritePtr = new BlitTransLucent25ZReadWrite<Pixel32>(Translator, QuarterbrightMask);

	BlitPlainXlatAlphaPtr = new BlitPlainXlatAlpha<Pixel32>(IntensityTranslator, IntensityLevels);
	BlitTransXlatAlphaPtr = new BlitTransXlatAlpha<Pixel32>(IntensityTranslator, IntensityLevels);
	BlitTransZRemapXlatAlphaPtr = new BlitTransZRemapXlatAlpha<Pixel32>(&RemapTable, IntensityTranslator, IntensityLevels);
	BlitTransLucent75AlphaPtr = new BlitTransLucent75Alpha<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	BlitTransLucent50AlphaPtr = new BlitTransLucent50Alpha<Pixel32>(IntensityTranslator, IntensityLevels, HalfbrightMask);
	BlitTransLucent25AlphaPtr = new BlitTransLucent25Alpha<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);

	BlitTransXlatWriteAlphaPtr = new BlitTransXlatWriteAlpha<Pixel32>();
	BlitTransXlatMultWriteAlphaPtr = new BlitTransXlatMultWriteAlpha<Pixel32>();
	BlitTranslucentWriteAlphaPtr = new BlitTranslucentWriteAlpha<Pixel32>(IntensityTranslator);
	BlitTranslucent50NonzeroAlphaPtr = new BlitTranslucent50NonzeroAlpha<Pixel32>(Translator, HalfbrightMask);
	BlitTranslucent50ZeroAlphaPtr = new BlitTranslucent50ZeroAlpha<Pixel32>(Translator, HalfbrightMask);

	BlitPlainXlatAlphaZReadPtr = new BlitPlainXlatAlpha<Pixel32>(IntensityTranslator, IntensityLevels);
	BlitTransXlatAlphaZReadPtr = new BlitTransXlatAlphaZRead<Pixel32>(IntensityTranslator, IntensityLevels);
	BlitTransZRemapXlatAlphaZReadPtr = new BlitTransZRemapXlatAlphaZRead<Pixel32>(&RemapTable, IntensityTranslator, IntensityLevels);
	BlitTransLucent75AlphaZReadPtr = new BlitTransLucent75AlphaZRead<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	BlitTransLucent50AlphaZReadPtr = new BlitTransLucent50AlphaZRead<Pixel32>(IntensityTranslator, IntensityLevels, HalfbrightMask);
	BlitTransLucent25AlphaZReadPtr = new BlitTransLucent25AlphaZRead<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	BlitTransLucent75AlphaZReadWarpPtr = new BlitTransLucent75AlphaZReadWarp<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	BlitTransLucent50AlphaZReadWarpPtr = new BlitTransLucent50AlphaZReadWarp<Pixel32>(IntensityTranslator, IntensityLevels, HalfbrightMask);
	BlitTransLucent25AlphaZReadWarpPtr = new BlitTransLucent25AlphaZReadWarp<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);

	BlitPlainXlatAlphaZReadWritePtr = new BlitPlainXlatAlpha<Pixel32>(IntensityTranslator, IntensityLevels);
	BlitTransXlatAlphaZReadWritePtr = new BlitTransXlatAlphaZReadWrite<Pixel32>(IntensityTranslator, IntensityLevels);
	BlitTransZRemapXlatAlphaZReadWritePtr = new BlitTransZRemapXlatAlphaZReadWrite<Pixel32>(&RemapTable, IntensityTranslator, IntensityLevels);
	BlitTransLucent75AlphaZReadWritePtr = new BlitTransLucent75AlphaZReadWrite<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	BlitTransLucent50AlphaZReadWritePtr = new BlitTransLucent50AlphaZReadWrite<Pixel32>(IntensityTranslator, IntensityLevels, HalfbrightMask);
	BlitTransLucent25AlphaZReadWritePtr = new BlitTransLucent25AlphaZReadWrite<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);

	RLETransBlitter = new RLEBlitTransXlat<Pixel32>(Translator);
	RLERemapBlitter = new RLEBlitTransZRemapXlat<Pixel32>(&RemapTable, Translator);
	RLEShadowBlitter = new RLEBlitTransDarken<Pixel32>(HalfbrightMask);
	RLETranslucent1Blitter = new RLEBlitTransLucent75<Pixel32>(Translator, QuarterbrightMask);
	RLETranslucent2Blitter = new RLEBlitTransLucent50<Pixel32>(Translator, HalfbrightMask);
	RLETranslucent3Blitter = new RLEBlitTransLucent25<Pixel32>(Translator, QuarterbrightMask);

	RLEBlitTransXlatZReadPtr = new RLEBlitTransXlatZRead<Pixel32>(Translator);
	RLEBlitTransZRemapXlatZReadPtr = new RLEBlitTransZRemapXlatZRead<Pixel32>(&RemapTable, Translator);
	RLEBlitTransDarkenZReadPtr = new RLEBlitTransDarkenZRead<Pixel32>(HalfbrightMask);
	RLEBlitTransLucent75ZReadPtr = new RLEBlitTransLucent75ZRead<Pixel32>(Translator, QuarterbrightMask);
	RLEBlitTransLucent50ZReadPtr = new RLEBlitTransLucent50ZRead<Pixel32>(Translator, HalfbrightMask);
	RLEBlitTransLucent25ZReadPtr = new RLEBlitTransLucent25ZRead<Pixel32>(Translator, QuarterbrightMask);
	RLEBlitTransLucent75ZReadWarpPtr = new RLEBlitTransLucent75ZReadWarp<Pixel32>(Translator, QuarterbrightMask);
	RLEBlitTransLucent50ZReadWarpPtr = new RLEBlitTransLucent50ZReadWarp<Pixel32>(Translator, HalfbrightMask);
	RLEBlitTransLucent25ZReadWarpPtr = new RLEBlitTransLucent25ZReadWarp<Pixel32>(Translator, QuarterbrightMask);

	RLEBlitTransXlatZReadWritePtr = new RLEBlitTransXlatZReadWrite<Pixel32>(Translator);
	RLEBlitTransZRemapXlatZReadWritePtr = new RLEBlitTransZRemapXlatZReadWrite<Pixel32>(&RemapTable, Translator);
	RLEBlitTransDarkenZReadWritePtr = new RLEBlitTransDarkenZReadWrite<Pixel32>(HalfbrightMask);
	RLEBlitTransLucent75ZReadWritePtr = new RLEBlitTransLucent75ZReadWrite<Pixel32>(Translator, QuarterbrightMask);
	RLEBlitTransLucent50ZReadWritePtr = new RLEBlitTransLucent50ZReadWrite<Pixel32>(Translator, HalfbrightMask);
	RLEBlitTransLucent25ZReadWritePtr = new RLEBlitTransLucent25ZReadWrite<Pixel32>(Translator, QuarterbrightMask);

	RLEBlitTransXlatAlphaPtr = new RLEBlitTransXlatAlpha<Pixel32>(IntensityTranslator, IntensityLevels);
	RLEBlitTransZRemapXlatAlphaPtr = new RLEBlitTransZRemapXlatAlpha<Pixel32>(&RemapTable, IntensityTranslator, IntensityLevels);
	RLEBlitTransLucent75AlphaPtr = new RLEBlitTransLucent75Alpha<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	RLEBlitTransLucent50AlphaPtr = new RLEBlitTransLucent50Alpha<Pixel32>(IntensityTranslator, IntensityLevels, HalfbrightMask);
	RLEBlitTransLucent25AlphaPtr = new RLEBlitTransLucent25Alpha<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);

	RLEBlitTransXlatAlphaZReadPtr = new RLEBlitTransXlatAlphaZRead<Pixel32>(IntensityTranslator, IntensityLevels);
	RLEBlitTransZRemapXlatAlphaZReadPtr = new RLEBlitTransZRemapXlatAlphaZRead<Pixel32>(&RemapTable, IntensityTranslator, IntensityLevels);
	RLEBlitTransLucent75AlphaZReadPtr = new RLEBlitTransLucent75AlphaZRead<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	RLEBlitTransLucent50AlphaZReadPtr = new RLEBlitTransLucent50AlphaZRead<Pixel32>(IntensityTranslator, IntensityLevels, HalfbrightMask);
	RLEBlitTransLucent25AlphaZReadPtr = new RLEBlitTransLucent25AlphaZRead<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	RLEBlitTransLucent75AlphaZReadWarpPtr = new RLEBlitTransLucent75AlphaZReadWarp<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	RLEBlitTransLucent50AlphaZReadWarpPtr = new RLEBlitTransLucent50AlphaZReadWarp<Pixel32>(IntensityTranslator, IntensityLevels, HalfbrightMask);
	RLEBlitTransLucent25AlphaZReadWarpPtr = new RLEBlitTransLucent25AlphaZReadWarp<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);

	RLEBlitTransXlatAlphaZReadWritePtr = new RLEBlitTransXlatAlphaZReadWrite<Pixel32>(IntensityTranslator, IntensityLevels);
	RLEBlitTransZRemapXlatAlphaZReadWritePtr = new RLEBlitTransZRemapXlatAlphaZReadWrite<Pixel32>(&RemapTable, IntensityTranslator, IntensityLevels);
	RLEBlitTransLucent75AlphaZReadWritePtr = new RLEBlitTransLucent75AlphaZReadWrite<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
	RLEBlitTransLucent50AlphaZReadWritePtr = new RLEBlitTransLucent50AlphaZReadWrite<Pixel32>(IntensityTranslator, IntensityLevels, HalfbrightMask);
	RLEBlitTransLucent25AlphaZReadWritePtr = new RLEBlitTransLucent25AlphaZReadWrite<Pixel32>(IntensityTranslator, IntensityLevels, QuarterbrightMask);
}

// FUNCTION: GAMEMD 0x00490400
// ConvertClass::~ConvertClass
// SYNTHETIC: GAMEMD 0x00491210
// ??_GConvertClass@@UAEPAXI@Z
ConvertClass::~ConvertClass(void)
{
	Destroy_Blitters();

	delete [] IntensityTranslator;
	IntensityTranslator = NULL;

	Drawers.Delete(this);
}

// FUNCTION: GAMEMD 0x00490490
void ConvertClass::Destroy_Blitters(void)
{
	delete PlainBlitter;
	PlainBlitter = NULL;

	delete TransBlitter;
	TransBlitter = NULL;

	delete ShadowBlitter;
	ShadowBlitter = NULL;

	delete RemapBlitter;
	RemapBlitter = NULL;

	delete Translucent1Blitter;
	Translucent1Blitter = NULL;

	delete Translucent2Blitter;
	Translucent2Blitter = NULL;

	delete Translucent3Blitter;
	Translucent3Blitter = NULL;

	delete BlitPlainXlatZReadPtr;
	BlitPlainXlatZReadPtr = NULL;

	delete BlitTransXlatZReadPtr;
	BlitTransXlatZReadPtr = NULL;

	delete BlitTransDarkenZReadPtr;
	BlitTransDarkenZReadPtr = NULL;

	delete BlitTransZRemapXlatZReadPtr;
	BlitTransZRemapXlatZReadPtr = NULL;

	delete BlitTransLucent75ZReadPtr;
	BlitTransLucent75ZReadPtr = NULL;

	delete BlitTransLucent50ZReadPtr;
	BlitTransLucent50ZReadPtr = NULL;

	delete BlitTransLucent25ZReadPtr;
	BlitTransLucent25ZReadPtr = NULL;

	delete BlitTransLucent75ZReadWarpPtr;
	BlitTransLucent75ZReadWarpPtr = NULL;

	delete BlitTransLucent50ZReadWarpPtr;
	BlitTransLucent50ZReadWarpPtr = NULL;

	delete BlitTransLucent25ZReadWarpPtr;
	BlitTransLucent25ZReadWarpPtr = NULL;

	delete BlitPlainXlatZReadWritePtr;
	BlitPlainXlatZReadWritePtr = NULL;

	delete BlitTransXlatZReadWritePtr;
	BlitTransXlatZReadWritePtr = NULL;

	delete BlitTransDarkenZReadWritePtr;
	BlitTransDarkenZReadWritePtr = NULL;

	delete BlitTransZRemapXlatZReadWritePtr;
	BlitTransZRemapXlatZReadWritePtr = NULL;

	delete BlitTransLucent75ZReadWritePtr;
	BlitTransLucent75ZReadWritePtr = NULL;

	delete BlitTransLucent50ZReadWritePtr;
	BlitTransLucent50ZReadWritePtr = NULL;

	delete BlitTransLucent25ZReadWritePtr;
	BlitTransLucent25ZReadWritePtr = NULL;

	delete BlitPlainXlatAlphaPtr;
	BlitPlainXlatAlphaPtr = NULL;

	delete BlitTransXlatAlphaPtr;
	BlitTransXlatAlphaPtr = NULL;

	delete BlitTransZRemapXlatAlphaPtr;
	BlitTransZRemapXlatAlphaPtr = NULL;

	delete BlitTransLucent75AlphaPtr;
	BlitTransLucent75AlphaPtr = NULL;

	delete BlitTransLucent50AlphaPtr;
	BlitTransLucent50AlphaPtr = NULL;

	delete BlitTransLucent25AlphaPtr;
	BlitTransLucent25AlphaPtr = NULL;

	delete BlitTranslucent50NonzeroAlphaPtr;
	BlitTranslucent50NonzeroAlphaPtr = NULL;

	delete BlitTranslucent50ZeroAlphaPtr;
	BlitTranslucent50ZeroAlphaPtr = NULL;

	delete BlitTransXlatWriteAlphaPtr;
	BlitTransXlatWriteAlphaPtr = NULL;

	delete BlitTransXlatMultWriteAlphaPtr;
	BlitTransXlatMultWriteAlphaPtr = NULL;

	delete BlitTranslucentWriteAlphaPtr;
	BlitTranslucentWriteAlphaPtr = NULL;

	delete BlitPlainXlatAlphaZReadPtr;
	BlitPlainXlatAlphaZReadPtr = NULL;

	delete BlitTransXlatAlphaZReadPtr;
	BlitTransXlatAlphaZReadPtr = NULL;

	delete BlitTransZRemapXlatAlphaZReadPtr;
	BlitTransZRemapXlatAlphaZReadPtr = NULL;

	delete BlitTransLucent75AlphaZReadPtr;
	BlitTransLucent75AlphaZReadPtr = NULL;

	delete BlitTransLucent50AlphaZReadPtr;
	BlitTransLucent50AlphaZReadPtr = NULL;

	delete BlitTransLucent25AlphaZReadPtr;
	BlitTransLucent25AlphaZReadPtr = NULL;

	delete BlitTransLucent75AlphaZReadWarpPtr;
	BlitTransLucent75AlphaZReadWarpPtr = NULL;

	delete BlitTransLucent50AlphaZReadWarpPtr;
	BlitTransLucent50AlphaZReadWarpPtr = NULL;

	delete BlitTransLucent25AlphaZReadWarpPtr;
	BlitTransLucent25AlphaZReadWarpPtr = NULL;

	delete BlitPlainXlatAlphaZReadWritePtr;
	BlitPlainXlatAlphaZReadWritePtr = NULL;

	delete BlitTransXlatAlphaZReadWritePtr;
	BlitTransXlatAlphaZReadWritePtr = NULL;

	delete BlitTransZRemapXlatAlphaZReadWritePtr;
	BlitTransZRemapXlatAlphaZReadWritePtr = NULL;

	delete BlitTransLucent75AlphaZReadWritePtr;
	BlitTransLucent75AlphaZReadWritePtr = NULL;

	delete BlitTransLucent50AlphaZReadWritePtr;
	BlitTransLucent50AlphaZReadWritePtr = NULL;

	delete BlitTransLucent25AlphaZReadWritePtr;
	BlitTransLucent25AlphaZReadWritePtr = NULL;

	delete RLETransBlitter;
	RLETransBlitter = NULL;

	delete RLEShadowBlitter;
	RLEShadowBlitter = NULL;

	delete RLERemapBlitter;
	RLERemapBlitter = NULL;

	delete RLETranslucent1Blitter;
	RLETranslucent1Blitter = NULL;

	delete RLETranslucent2Blitter;
	RLETranslucent2Blitter = NULL;

	delete RLETranslucent3Blitter;
	RLETranslucent3Blitter = NULL;

	delete RLEBlitTransXlatZReadPtr;
	RLEBlitTransXlatZReadPtr = NULL;

	delete RLEBlitTransZRemapXlatZReadPtr;
	RLEBlitTransZRemapXlatZReadPtr = NULL;

	delete RLEBlitTransDarkenZReadPtr;
	RLEBlitTransDarkenZReadPtr = NULL;

	delete RLEBlitTransLucent75ZReadPtr;
	RLEBlitTransLucent75ZReadPtr = NULL;

	delete RLEBlitTransLucent50ZReadPtr;
	RLEBlitTransLucent50ZReadPtr = NULL;

	delete RLEBlitTransLucent25ZReadPtr;
	RLEBlitTransLucent25ZReadPtr = NULL;

	delete RLEBlitTransLucent75ZReadWarpPtr;
	RLEBlitTransLucent75ZReadWarpPtr = NULL;

	delete RLEBlitTransLucent50ZReadWarpPtr;
	RLEBlitTransLucent50ZReadWarpPtr = NULL;

	delete RLEBlitTransLucent25ZReadWarpPtr;
	RLEBlitTransLucent25ZReadWarpPtr = NULL;

	delete RLEBlitTransXlatZReadWritePtr;
	RLEBlitTransXlatZReadWritePtr = NULL;

	delete RLEBlitTransZRemapXlatZReadWritePtr;
	RLEBlitTransZRemapXlatZReadWritePtr = NULL;

	delete RLEBlitTransDarkenZReadWritePtr;
	RLEBlitTransDarkenZReadWritePtr = NULL;

	delete RLEBlitTransLucent75ZReadWritePtr;
	RLEBlitTransLucent75ZReadWritePtr = NULL;

	delete RLEBlitTransLucent50ZReadWritePtr;
	RLEBlitTransLucent50ZReadWritePtr = NULL;

	delete RLEBlitTransLucent25ZReadWritePtr;
	RLEBlitTransLucent25ZReadWritePtr = NULL;

	delete RLEBlitTransXlatAlphaPtr;
	RLEBlitTransXlatAlphaPtr = NULL;

	delete RLEBlitTransZRemapXlatAlphaPtr;
	RLEBlitTransZRemapXlatAlphaPtr = NULL;

	delete RLEBlitTransLucent75AlphaPtr;
	RLEBlitTransLucent75AlphaPtr = NULL;

	delete RLEBlitTransLucent50AlphaPtr;
	RLEBlitTransLucent50AlphaPtr = NULL;

	delete RLEBlitTransLucent25AlphaPtr;
	RLEBlitTransLucent25AlphaPtr = NULL;

	delete RLEBlitTransXlatAlphaZReadPtr;
	RLEBlitTransXlatAlphaZReadPtr = NULL;

	delete RLEBlitTransZRemapXlatAlphaZReadPtr;
	RLEBlitTransZRemapXlatAlphaZReadPtr = NULL;

	delete RLEBlitTransLucent75AlphaZReadPtr;
	RLEBlitTransLucent75AlphaZReadPtr = NULL;

	delete RLEBlitTransLucent50AlphaZReadPtr;
	RLEBlitTransLucent50AlphaZReadPtr = NULL;

	delete RLEBlitTransLucent25AlphaZReadPtr;
	RLEBlitTransLucent25AlphaZReadPtr = NULL;

	delete RLEBlitTransLucent75AlphaZReadWarpPtr;
	RLEBlitTransLucent75AlphaZReadWarpPtr = NULL;

	delete RLEBlitTransLucent50AlphaZReadWarpPtr;
	RLEBlitTransLucent50AlphaZReadWarpPtr = NULL;

	delete RLEBlitTransLucent25AlphaZReadWarpPtr;
	RLEBlitTransLucent25AlphaZReadWarpPtr = NULL;

	delete RLEBlitTransXlatAlphaZReadWritePtr;
	RLEBlitTransXlatAlphaZReadWritePtr = NULL;

	delete RLEBlitTransZRemapXlatAlphaZReadWritePtr;
	RLEBlitTransZRemapXlatAlphaZReadWritePtr = NULL;

	delete RLEBlitTransLucent75AlphaZReadWritePtr;
	RLEBlitTransLucent75AlphaZReadWritePtr = NULL;

	delete RLEBlitTransLucent50AlphaZReadWritePtr;
	RLEBlitTransLucent50AlphaZReadWritePtr = NULL;

	delete RLEBlitTransLucent25AlphaZReadWritePtr;
	RLEBlitTransLucent25AlphaZReadWritePtr = NULL;
}
// FUNCTION: GAMEMD 0x00490B90
Blitter const * ConvertClass::Blitter_From_Flags(ShapeFlags_Type flags) const
{
	static ShapeFlags_Type z_read_flags = ShapeFlags_Type(SHAPE_ZREAD|SHAPE_ZGRAD);

	if (PlainBlitter == NULL) {
		((ConvertClass *)this)->Create_Blitters();
	}

	if (Is_Index_Buffer()) return (flags & SHAPE_NOTRANS) ? PlainBlitter : TransBlitter;

	if (flags & SHAPE_REMAP) {

		if (flags & SHAPE_ZWRITE) {

			if (flags & SHAPE_ALPHA) {
				return(BlitTransZRemapXlatAlphaZReadWritePtr);
			}

			return(BlitTransZRemapXlatZReadWritePtr);
		}

		if (flags & z_read_flags) {

			if (flags & SHAPE_ALPHA) {
				return(BlitTransZRemapXlatAlphaZReadPtr);
			}

			return(BlitTransZRemapXlatZReadPtr);
		}

		if (flags & SHAPE_ALPHA) {
			return(BlitTransZRemapXlatAlphaPtr);
		}

		return(RemapBlitter);
	}

	switch (flags & (SHAPE_TRANSLUCENT25 | SHAPE_TRANSLUCENT50 | SHAPE_TRANSLUCENT75)) {
		case SHAPE_TRANSLUCENT25:

			if (flags & SHAPE_ZWRITE) {

				if (flags & SHAPE_ALPHA) {
					return(BlitTransLucent25AlphaZReadWritePtr);
				}

				return(BlitTransLucent25ZReadWritePtr);
			}

			if (flags & z_read_flags) {

				if (flags & SHAPE_PREDATOR) {

					if (flags & SHAPE_ALPHA) {
						return(BlitTransLucent25AlphaZReadWarpPtr);
					}

					return(BlitTransLucent25ZReadWarpPtr);
				}

				if (flags & SHAPE_ALPHA) {
					return(BlitTransLucent25AlphaZReadPtr);
				}

				return(BlitTransLucent25ZReadPtr);
			}

			if (flags & SHAPE_ALPHA) {
				return(BlitTransLucent25AlphaPtr);
			}

			return(Translucent3Blitter);

		case SHAPE_TRANSLUCENT50:

			if (flags & SHAPE_ZWRITE) {

				if (flags & SHAPE_ALPHA) {
					return(BlitTransLucent50AlphaZReadWritePtr);
				}

				return(BlitTransLucent50ZReadWritePtr);
			}

			if (flags & z_read_flags) {

				if (flags & SHAPE_PREDATOR) {

					if (flags & SHAPE_ALPHA) {
						return(BlitTransLucent50AlphaZReadWarpPtr);
					}

					return(BlitTransLucent50ZReadWarpPtr);
				}

				if (flags & SHAPE_ALPHA) {
					return(BlitTransLucent50AlphaZReadPtr);
				}

				return(BlitTransLucent50ZReadPtr);
			}

			if (flags & SHAPE_ALPHA) {
				return(BlitTransLucent50AlphaPtr);
			}

			if (flags & SHAPE_ZERO_ALPHA) {
				return(BlitTranslucent50ZeroAlphaPtr);
			}

			if (flags & SHAPE_NONZERO_ALPHA) {
				return(BlitTranslucent50NonzeroAlphaPtr);
			}

			return(Translucent2Blitter);

		case SHAPE_TRANSLUCENT75:

			if (flags & SHAPE_ZWRITE) {

				if (flags & SHAPE_ALPHA) {
					return(BlitTransLucent75AlphaZReadWritePtr);
				}

				return(BlitTransLucent75ZReadWritePtr);
			}

			if (flags & z_read_flags) {

				if (flags & SHAPE_PREDATOR) {

					if (flags & SHAPE_ALPHA) {
						return(BlitTransLucent75AlphaZReadWarpPtr);
					}

					return(BlitTransLucent75ZReadWarpPtr);
				}

				if (flags & SHAPE_ALPHA) {
					return(BlitTransLucent75AlphaZReadPtr);
				}

				return(BlitTransLucent75ZReadPtr);
			}

			if (flags & SHAPE_ALPHA) {
				return(BlitTransLucent75AlphaPtr);
			}

			return(Translucent1Blitter);
	}

	if (flags & SHAPE_DARKEN) {

		if (flags & SHAPE_ZWRITE) {
			return(BlitTransDarkenZReadWritePtr);
		}

		if (flags & z_read_flags) {
			return(BlitTransDarkenZReadPtr);
		}

		return(ShadowBlitter);
	}

	if (flags & SHAPE_NOTRANS) {

		if (flags & SHAPE_ZWRITE) {

			if (flags & SHAPE_ALPHA) {
				return(BlitTransXlatAlphaZReadWritePtr);
			}

			return(BlitTransXlatZReadWritePtr);
		}

		if (flags & z_read_flags) {

			if (flags & SHAPE_ALPHA) {
				return(BlitTransXlatAlphaZReadPtr);
			}

			return(BlitTransXlatZReadPtr);
		}

		if (flags & SHAPE_ALPHA) {
			return(BlitPlainXlatAlphaPtr);
		}

		return(PlainBlitter);
	}

	if (flags & SHAPE_ZWRITE) {

		if (flags & SHAPE_ALPHA) {
			return(BlitTransXlatAlphaZReadWritePtr);
		}

		return(BlitTransXlatZReadWritePtr);
	}

	if (flags & z_read_flags) {

		if (flags & SHAPE_ALPHA) {
			return(BlitTransXlatAlphaZReadPtr);
		}

		return(BlitTransXlatZReadPtr);
	}

	if (flags & SHAPE_ALPHA_WRITE) {
		return(BlitTransXlatWriteAlphaPtr);
	}

	if (flags & SHAPE_ALPHA_WRITE_MULT) {
		return(BlitTransXlatMultWriteAlphaPtr);
	}

	if (flags & SHAPE_ALPHA_BLEND) {
		return(BlitTranslucentWriteAlphaPtr);
	}

	if (flags & SHAPE_ALPHA) {
		return(BlitTransXlatAlphaPtr);
	}

	return(TransBlitter);
}

// FUNCTION: GAMEMD 0x00490E50
RLEBlitter const * ConvertClass::RLEBlitter_From_Flags(ShapeFlags_Type flags) const
{
	static ShapeFlags_Type z_read_flags = ShapeFlags_Type(SHAPE_ZREAD|SHAPE_ZGRAD);

	if (PlainBlitter == NULL) {
		((ConvertClass *)this)->Create_Blitters();
	}

	if (Is_Index_Buffer()) return RLETransBlitter;

	if (flags & SHAPE_REMAP) {

		if (flags & SHAPE_ZWRITE) {

			if (flags & SHAPE_ALPHA) {
				return(RLEBlitTransZRemapXlatAlphaZReadWritePtr);
			}

			return(RLEBlitTransZRemapXlatZReadWritePtr);
		}

		if (flags & z_read_flags) {

			if (flags & SHAPE_ALPHA) {
				return(RLEBlitTransZRemapXlatAlphaZReadPtr);
			}

			return(RLEBlitTransZRemapXlatZReadPtr);
		}

		if (flags & SHAPE_ALPHA) {
			return(RLEBlitTransZRemapXlatAlphaPtr);
		}

		return(RLERemapBlitter);
	}

	switch (flags & (SHAPE_TRANSLUCENT25 | SHAPE_TRANSLUCENT50 | SHAPE_TRANSLUCENT75)) {
		case SHAPE_TRANSLUCENT25:

			if (flags & SHAPE_ZWRITE) {

				if (flags & SHAPE_ALPHA) {
					return(RLEBlitTransLucent25AlphaZReadWritePtr);
				}

				return(RLEBlitTransLucent25ZReadWritePtr);
			}

			if (flags & z_read_flags) {
				if (flags & SHAPE_PREDATOR) {

					if (flags & SHAPE_ALPHA) {
						return(RLEBlitTransLucent25AlphaZReadWarpPtr);
					}

					return(RLEBlitTransLucent25ZReadWarpPtr);
				}

				if (flags & SHAPE_ALPHA) {
					return(RLEBlitTransLucent25AlphaZReadPtr);
				}

				return(RLEBlitTransLucent25ZReadPtr);
			}

			if (flags & SHAPE_ALPHA) {
				return(RLEBlitTransLucent25AlphaPtr);
			}

			return(RLETranslucent3Blitter);

		case SHAPE_TRANSLUCENT50:

			if (flags & SHAPE_ZWRITE) {

				if (flags & SHAPE_ALPHA) {
					return(RLEBlitTransLucent50AlphaZReadWritePtr);
				}

				return(RLEBlitTransLucent50ZReadWritePtr);
			}

			if (flags & z_read_flags) {

				if (flags & SHAPE_PREDATOR) {

					if (flags & SHAPE_ALPHA) {
						return(RLEBlitTransLucent50AlphaZReadWarpPtr);
					}

					return(RLEBlitTransLucent50ZReadWarpPtr);
				}

				if (flags & SHAPE_ALPHA) {
					return(RLEBlitTransLucent50AlphaZReadPtr);
				}

				return(RLEBlitTransLucent50ZReadPtr);
			}

			if (flags & SHAPE_ALPHA) {
				return(RLEBlitTransLucent50AlphaPtr);
			}

			return(RLETranslucent2Blitter);

		case SHAPE_TRANSLUCENT75:

			if (flags & SHAPE_ZWRITE) {

				if (flags & SHAPE_ALPHA) {
					return(RLEBlitTransLucent75AlphaZReadWritePtr);
				}

				return(RLEBlitTransLucent75ZReadWritePtr);
			}

			if (flags & z_read_flags) {

				if (flags & SHAPE_PREDATOR) {

					if (flags & SHAPE_ALPHA) {
						return(RLEBlitTransLucent75AlphaZReadWarpPtr);
					}

					return(RLEBlitTransLucent75ZReadWarpPtr);
				}

				if (flags & SHAPE_ALPHA) {
					return(RLEBlitTransLucent75AlphaZReadPtr);
				}

				return(RLEBlitTransLucent75ZReadPtr);
			}

			if (flags & SHAPE_ALPHA) {
				return(RLEBlitTransLucent75AlphaPtr);
			}

			return(RLETranslucent1Blitter);
	}

	if (flags & SHAPE_DARKEN) {

		if (flags & SHAPE_ZWRITE) {
			return(RLEBlitTransDarkenZReadWritePtr);
		}

		if (flags & z_read_flags) {
			return(RLEBlitTransDarkenZReadPtr);
		}

		return(RLEShadowBlitter);
	}

	// No plain RLE blitter is returned here: shapes drawn through this path must not
	// be RLE compressed.
	if (flags & SHAPE_NOTRANS) {

		if (flags & SHAPE_ZWRITE) {

			if (flags & SHAPE_ALPHA) {
				return(RLEBlitTransXlatAlphaZReadWritePtr);
			}

			return(RLEBlitTransXlatZReadWritePtr);
		}

		if (flags & z_read_flags) {

			if (flags & SHAPE_ALPHA) {
				return(RLEBlitTransXlatAlphaZReadPtr);
			}

			return(RLEBlitTransXlatZReadPtr);
		}

		if (flags & SHAPE_ALPHA) {
			return(RLEBlitTransXlatAlphaPtr);
		}

		return(RLETransBlitter);

	}

	if (flags & SHAPE_ZWRITE) {

		if (flags & SHAPE_ALPHA) {
			return(RLEBlitTransXlatAlphaZReadWritePtr);
		}

		return(RLEBlitTransXlatZReadWritePtr);
	}

	if (flags & z_read_flags) {

		if (flags & SHAPE_ALPHA) {
			return(RLEBlitTransXlatAlphaZReadPtr);
		}

		return(RLEBlitTransXlatZReadPtr);
	}

	if (flags & SHAPE_ALPHA) {
		return(RLEBlitTransXlatAlphaPtr);
	}

	return(RLETransBlitter);
}
