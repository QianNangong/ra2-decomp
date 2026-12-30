// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#define INCLUDE_COM
#include "always.h"
#include "geometry.h"
#include "light.h"
#include "_convert.h"
#include "terrain_light.h"
#include <vector>
#include "_map.h"
#include "_milsectmr.h"
#include "cell.h"
#include "crc.h"
#include "globals.h"
#include "isotype.h"
#include "lightcon.h"
#include "map.h"
#include "milsectmr.h"
#include "goptions.h"
#include "sun.h"
#include "tracker.h"
#include "vector.h"

// SYNTHETIC: GAMEMD 0x00554430 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x00554460 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x00554480 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x005544A0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x005544C0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x005544E0 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x00554500 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x00554540 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x00554570 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x005545A0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x005545D0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x005545E0 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x00554600 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00554620 SYMBOL
// _$E43
// SYNTHETIC: GAMEMD 0x00554640 SYMBOL
// _$E164
// SYNTHETIC: GAMEMD 0x00554680 SYMBOL
// _$E162
DynamicVectorClass<LightSourceClass *> LightSources;
// SYNTHETIC: GAMEMD 0x005546C0 SYMBOL
// _$E170
// SYNTHETIC: GAMEMD 0x00554700 SYMBOL
// _$E167
DynamicVectorClass<LightSourceClass::PendingCellClass *> LightSourceClass::PendingCells;

bool LightSourceClass::Recalc = true;

namespace {
// Keep one deferred update per cell even when many radiation sites overlap.
std::vector<int> pendingSlots;
int pendingCursor = 0;

template<class Visitor>
void Visit_Lit_Cells(const LightSourceClass &light, Visitor visitor)
{
	if (light.Visibility <= 0 || light.DetailLevel > Options.DetailLevel) return;
	const int radius = light.Visibility / CELL_LEPTON + 1;
	const int x = light.Position.X / CELL_LEPTON;
	const int y = light.Position.Y / CELL_LEPTON;
	const int firstX = MAX(0, x - radius);
	const int firstY = MAX(0, y - radius);
	const int lastX = MIN(MAP_CELL_W - 1, x + radius);
	const int lastY = MIN(MAP_CELL_H - 1, y + radius);
	for (int row = firstY; row <= lastY; ++row) {
		for (int col = firstX; col <= lastX; ++col) {
			const int index = col + row * MAP_CELL_W;
			if (index >= Map.Array.Length() || !Map.Array[index]) continue;
			const int dx = col * CELL_LEPTON + CELL_LEPTON / 2 - light.Position.X;
			const int dy = row * CELL_LEPTON + CELL_LEPTON / 2 - light.Position.Y;
			const int amount = TerrainLight::Falloff(dx, dy, light.Visibility);
			if (amount) visitor(index, amount);
		}
	}
}
}


// FUNCTION: GAMEMD 0x00554760
LightSourceClass::LightSourceClass(Coord coord, int visibility, int intensity, int red, int green, int blue) :
	BASECLASS(),
	Intensity(intensity),
	RedTint(red),
	GreenTint(green),
	BlueTint(blue),
	DetailLevel(2),
	Position(coord),
	Visibility(visibility),
	IsEnabled(false)
{
	LightSources.Add(this);
}

// FUNCTION: GAMEMD 0x00554830
LightSourceClass::LightSourceClass(void) :
	BASECLASS(),
	Intensity(0),
	RedTint(0),
	GreenTint(0),
	BlueTint(0),
	DetailLevel(2),
	Position(COORD_NONE),
	Visibility(0),
	IsEnabled(false)
{
	LightSources.Add(this);
}

// FUNCTION: GAMEMD 0x005548E0
LightSourceClass::LightSourceClass(NoInitClass const & x) :
	BASECLASS(x)
{
}

// FUNCTION: GAMEMD 0x00554910
LightSourceClass::~LightSourceClass(void)
{
	Detach_This_From_All(this);
	LightSources.Delete(this);

	Disable();
}

// FUNCTION: GAMEMD 0x005549A0
void LightSourceClass::Reset(void)
{
	Recalc = false;

	while (LightSources.Count() != 0) {
		delete LightSources[LightSources.Count() - 1];
	}

	for (int i = 0; i < PendingCells.Count(); ++i) delete PendingCells[i];
	PendingCells.Clear();
	pendingSlots.clear();
	pendingCursor = 0;

	Recalc = true;
}

// FUNCTION: GAMEMD 0x00554A60
void LightSourceClass::Enable(bool defer)
{
	if (!IsEnabled) {
		IsEnabled = true;
		Recalculate_Affected_Cells(defer);
	}
}

// FUNCTION: GAMEMD 0x00554A80
void LightSourceClass::Disable(bool defer)
{
	if (IsEnabled) {
		IsEnabled = false;
		Recalculate_Affected_Cells(defer);
	}
}

// FUNCTION: GAMEMD 0x00554AA0
void LightSourceClass::ChangeLevels(int intensity, int red, int green, int blue, bool defer)
{
	if (Intensity != intensity || RedTint != red || GreenTint != green || BlueTint != blue) {
		Intensity = intensity;
		RedTint = red;
		GreenTint = green;
		BlueTint = blue;
		if (IsEnabled) {
			Recalculate_Affected_Cells(defer);
		}
	}
}

// FUNCTION: GAMEMD 0x00554AF0
void LightSourceClass::Recalculate_Affected_Cells(bool defer)
{
	if (!Recalc || DetailLevel > Options.DetailLevel || Visibility <= 0) return;
	if (!defer && Has_Pending_Updates()) Process_Lighting(0, true);
	if (defer && pendingSlots.size() != static_cast<size_t>(Map.Array.Length())) {
		if (Has_Pending_Updates()) Process_Lighting(0, true);
		pendingSlots.assign(Map.Array.Length(), -1);
	}
	Visit_Lit_Cells(*this, [&](int index, int) {
		auto *cell = Map.Array[index];
		if (!defer) {
			cell->Init_Drawer();
			return;
		}
		int &slot = pendingSlots[index];
		if (slot < 0) {
			auto *pending = new PendingCellClass(cell->CellID);
			if (PendingCells.Add(pending)) slot = PendingCells.Count() - 1;
			else delete pending;
		} else {
			PendingCells[slot]->Converter = nullptr;
			pendingCursor = MIN(pendingCursor, slot);
		}
	});
	if (!defer) Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
}

bool LightSourceClass::Has_Pending_Updates(void)
{
	return PendingCells.Count() != 0;
}

// FUNCTION: GAMEMD 0x00554D50
void LightSourceClass::Process_Lighting(int time_budget_ms, bool force)
{
	static unsigned frames;
	const unsigned start = MillisecondTimer;
	const int first = pendingCursor;
	while (pendingCursor < PendingCells.Count()) {
		if (!force && pendingCursor != first && (pendingCursor - first) % 16 == 0 &&
			int(unsigned(MillisecondTimer) - start) >= time_budget_ms) return;

		PendingCellClass *pending = PendingCells[pendingCursor++];
		if (pending->Converter) continue;
		int intensity, ambient, brightness, tile, alt;
		Map[pending->CellID].Pick_Drawer(pending->Converter, intensity, ambient, brightness, tile, alt);
		pending->Intensity = intensity;
		pending->Ambient = ambient;
		pending->Brightness = brightness;
		pending->TileBrightness = tile;
		pending->AltBrightness = alt;
	}
	if (Has_Pending_Updates()) {
		for (int i = 0; i < PendingCells.Count(); ++i) {
			auto *p = PendingCells[i];
			const int index = p->CellID.X + p->CellID.Y * MAP_CELL_W;
			if (index >= 0 && index < Map.Array.Length() && Map.Array[index] && p->Converter) {
				Map.Array[index]->Init_Drawer(p->Converter, p->Intensity, p->Ambient, p->Brightness, p->TileBrightness, p->AltBrightness);
			}
			if (index >= 0 && index < int(pendingSlots.size())) pendingSlots[index] = -1;
			delete p;
		}
		PendingCells.Clear();
		pendingCursor = 0;
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
	}
	if (++frames % 50 == 0) IsometricTileTypeClass::Free_Unused_Drawers(1, false);
}

void LightSourceClass::Retint_Map(int red, int green, int blue)
{
	if (Has_Pending_Updates()) Process_Lighting(0, true);
	if (!TileDrawers.Count()) IsometricTileTypeClass::Init_Drawers();
	auto *neutral = TileDrawers[0];
	if (neutral->UseIonLighting || neutral->NormalRedTint != NORMAL_LIGHT ||
		neutral->NormalGreenTint != NORMAL_LIGHT || neutral->NormalBlueTint != NORMAL_LIGHT) {
		neutral->Apply_Tint(NORMAL_LIGHT, NORMAL_LIGHT, NORMAL_LIGHT, false);
	}

	auto acquire = [](int r, int g, int b, int &intensity) {
		intensity = TerrainLight::Normalize(r, g, b);
		auto *drawer = IsometricTileTypeClass::Find_Or_Make_Drawer(r, g, b);
		if (drawer && drawer->UseIonLighting) drawer->Apply_Tint(-1, -1, -1, false);
		return drawer;
	};
	int globalIntensity;
	auto *global = acquire(red, green, blue, globalIntensity);
	if (!global) return;

	// Accumulate from the sources before normalizing. Re-tinting the old
	// palette would scale the brightness twice and erase local color.
	std::vector<int> slots(Map.Array.Length(), -1);
	std::vector<TerrainLight::Contribution> contributions;
	for (int i = 0; i < LightSources.Count(); ++i) {
		const auto *light = LightSources[i];
		if (!light || !light->Is_Enabled()) continue;
		Visit_Lit_Cells(*light, [&](int index, int amount) {
			int &slot = slots[index];
			if (slot < 0) {
				slot = int(contributions.size());
				contributions.emplace_back();
			}
			contributions[slot].Add(*light, amount);
		});
	}
	for (int index = 0; index < Map.Array.Length(); ++index) {
		auto *cell = Map.Array[index];
		if (!cell) continue;
		if (slots[index] < 0) {
			cell->Init_Drawer(global, globalIntensity, 0);
		} else {
			const auto &local = contributions[slots[index]];
			int intensity;
			auto *drawer = acquire(red + local.Red, green + local.Green, blue + local.Blue, intensity);
			cell->Init_Drawer(drawer, intensity, local.Ambient);
		}
		cell->Recalc_Light();
	}
	IsometricTileTypeClass::Free_Unused_Drawers(0, true);
}

// FUNCTION: GAMEMD 0x00555070
void LightSourceClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
}

// FUNCTION: GAMEMD 0x00555080
HRESULT STDMETHODCALLTYPE LightSourceClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_LightSource;
	return(S_OK);
}

// FUNCTION: GAMEMD 0x005550C0
HRESULT STDMETHODCALLTYPE LightSourceClass::Load(IStream * stream)
{
	return BASECLASS::Load(stream);
}

// FUNCTION: GAMEMD 0x00555110
HRESULT STDMETHODCALLTYPE LightSourceClass::Save(IStream * stream, BOOL cleardirty)
{
	return BASECLASS::Save(stream, cleardirty);
}

// FUNCTION: GAMEMD 0x00555130
int LightSourceClass::Fetch_Object_Size(void) const
{
	return(sizeof(*this));
}

// FUNCTION: GAMEMD 0x00555140
RTTIType LightSourceClass::Fetch_RTTI(void) const
{
	return(RTTI_LIGHTSOURCE);
}

// SYNTHETIC: GAMEMD 0x00555150
// ??_GLightSourceClass@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x00555200
// ?Clear@?$DynamicVectorClass@PAVLightSourceClass@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x00555230
// ?ID@?$DynamicVectorClass@PAVLightSourceClass@@@@UAEHPBQAVLightSourceClass@@@Z

// TEMPLATE: GAMEMD 0x00555250
// ?GetItem@?$VectorClass@PAVLightSourceClass@@@@UBEPAVLightSourceClass@@H@Z

// TEMPLATE: GAMEMD 0x00555260
// ?Clear@?$DynamicVectorClass@PAVPendingCellClass@LightSourceClass@@@@UAEXXZ

// TEMPLATE: GAMEMD 0x00555290
// ?ID@?$DynamicVectorClass@PAVPendingCellClass@LightSourceClass@@@@UAEHPBQAVPendingCellClass@LightSourceClass@@@Z

// TEMPLATE: GAMEMD 0x005552B0
// ?GetItem@?$VectorClass@PAVPendingCellClass@LightSourceClass@@@@UBEPAVPendingCellClass@LightSourceClass@@H@Z

// TEMPLATE: GAMEMD 0x005552C0
// ??8?$VectorClass@PAVLightSourceClass@@@@UBE_NABV0@@Z
// TEMPLATE: GAMEMD 0x00555300
// ?Resize@?$VectorClass@PAVLightSourceClass@@@@UAE_NHPBQAVLightSourceClass@@@Z
// TEMPLATE: GAMEMD 0x005553B0
// ?Clear@?$VectorClass@PAVLightSourceClass@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x005553E0
// ?ID@?$VectorClass@PAVLightSourceClass@@@@UAEHABQAVLightSourceClass@@@Z
// TEMPLATE: GAMEMD 0x00555420
// ?ID@?$VectorClass@PAVLightSourceClass@@@@UAEHPBQAVLightSourceClass@@@Z

// TEMPLATE: GAMEMD 0x00555440
// ?Resize@?$DynamicVectorClass@PAVLightSourceClass@@@@UAE_NHPBQAVLightSourceClass@@@Z
// TEMPLATE: GAMEMD 0x005554F0
// ?ID@?$DynamicVectorClass@PAVLightSourceClass@@@@UAEHABQAVLightSourceClass@@@Z

// TEMPLATE: GAMEMD 0x00555520
// ??8?$VectorClass@PAVPendingCellClass@LightSourceClass@@@@UBE_NABV0@@Z
// TEMPLATE: GAMEMD 0x00555560
// ?Resize@?$VectorClass@PAVPendingCellClass@LightSourceClass@@@@UAE_NHPBQAVPendingCellClass@LightSourceClass@@@Z
// TEMPLATE: GAMEMD 0x00555610
// ?Clear@?$VectorClass@PAVPendingCellClass@LightSourceClass@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x00555640
// ?ID@?$VectorClass@PAVPendingCellClass@LightSourceClass@@@@UAEHABQAVPendingCellClass@LightSourceClass@@@Z
// TEMPLATE: GAMEMD 0x00555680
// ?ID@?$VectorClass@PAVPendingCellClass@LightSourceClass@@@@UAEHPBQAVPendingCellClass@LightSourceClass@@@Z

// TEMPLATE: GAMEMD 0x005556A0
// ?Resize@?$DynamicVectorClass@PAVPendingCellClass@LightSourceClass@@@@UAE_NHPBQAVPendingCellClass@LightSourceClass@@@Z
// TEMPLATE: GAMEMD 0x00555750
// ?ID@?$DynamicVectorClass@PAVPendingCellClass@LightSourceClass@@@@UAEHABQAVPendingCellClass@LightSourceClass@@@Z

// SYNTHETIC: GAMEMD 0x00555780
// ??_G?$VectorClass@PAVLightSourceClass@@@@UAEPAXI@Z
// SYNTHETIC: GAMEMD 0x005557D0
// ??_G?$DynamicVectorClass@PAVLightSourceClass@@@@UAEPAXI@Z
// SYNTHETIC: GAMEMD 0x00555820
// ??_G?$VectorClass@PAVPendingCellClass@LightSourceClass@@@@UAEPAXI@Z
// SYNTHETIC: GAMEMD 0x00555870
// ??_G?$DynamicVectorClass@PAVPendingCellClass@LightSourceClass@@@@UAEPAXI@Z
