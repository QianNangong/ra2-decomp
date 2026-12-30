// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Terrain and palette restoration follows the Phobos ScenarioLightingState fix.

#define INCLUDE_COM
#include "always.h"
#include "savefields.h"
#include "ftimer.h"
#include "geometry.h"
#include "_convert.h"
#include "_map.h"
#include "_palette.h"
#include "_surface.h"
#include "cell.h"
#include "hashtable.h"
#include "intensty.hh"
#include "isotype.h"
#include "lightcon.h"
#include "mouse.h"
#include "scheme.h"
#include "sun.h"

#include <map>
#include <string>

extern PaletteClass IsoTilePalette;
DynamicVectorClass<ColorScheme *> * __fastcall GetPaletteSchemesFromIterator(HashIterator *it, const char **name);

namespace save {
namespace {
using Schemes = DynamicVectorClass<ColorScheme *>;
using PaletteMap = std::map<std::string, Schemes *>;

struct Tint {
	int r, g, b;

	bool Save(IStream *stream) const
	{
		return SUCCEEDED(Write(stream, r)) && SUCCEEDED(Write(stream, g)) && SUCCEEDED(Write(stream, b));
	}
	bool Load(IStream *stream)
	{
		return SUCCEEDED(Read(stream, r)) && SUCCEEDED(Read(stream, g)) && SUCCEEDED(Read(stream, b))
			&& r >= 0 && r <= 2000 && g >= 0 && g <= 2000 && b >= 0 && b <= 2000;
	}
};

Tint Normal(const LightConvertClass &drawer)
{
	return {drawer.NormalRedTint, drawer.NormalGreenTint, drawer.NormalBlueTint};
}

// The main color schemes and each custom palette have a shared normal tint.
// Match palettes by their names because hash traversal order can change.
PaletteMap Palettes()
{
	PaletteMap result;
	result.emplace("", &ColorSchemes);
	HashIterator iterator{};
	const char *name = nullptr;
	while (auto *schemes = GetPaletteSchemesFromIterator(&iterator, &name)) {
		if (name && *name) result.emplace(name, schemes);
	}
	return result;
}

bool SavePalettes(IStream *stream)
{
	std::map<std::string, Tint> tints;
	for (auto &palette : Palettes()) {
		auto &schemes = *palette.second;
		for (int i = 0; i < schemes.Count(); ++i) {
			auto *scheme = schemes[i];
			if (scheme && scheme->IntensityLevels > 1 && scheme->Converter) {
				tints.emplace(palette.first, Normal(*scheme->Converter));
				break;
			}
		}
	}
	if (FAILED(WriteCount(stream, int(tints.size())))) return false;
	for (auto &entry : tints) {
		const int length = int(entry.first.size());
		if (FAILED(WriteCount(stream, length, 255)) ||
			FAILED(stream->Write(entry.first.data(), length, nullptr)) || !entry.second.Save(stream)) return false;
	}
	return true;
}

bool LoadPalettes(IStream *stream)
{
	int count = 0;
	if (FAILED(ReadCount(stream, count))) return false;
	auto palettes = Palettes();
	for (int i = 0; i < count; ++i) {
		char name[256]{};
		int length = 0;
		Tint tint{};
		if (FAILED(ReadCount(stream, length, 255)) || FAILED(stream->Read(name, length, nullptr))
			|| !tint.Load(stream)) return false;
		auto found = palettes.find(name);
		if (found == palettes.end()) continue;
		auto &schemes = *found->second;
		for (int j = 0; j < schemes.Count(); ++j) {
			auto *scheme = schemes[j];
			if (!scheme || scheme->IntensityLevels <= 1 || !scheme->Converter) continue;
			auto &drawer = *scheme->Converter;
			drawer.NormalRedTint = tint.r;
			drawer.NormalGreenTint = tint.g;
			drawer.NormalBlueTint = tint.b;
		}
	}
	return true;
}
} // namespace

bool SaveLighting(IStream *stream)
{
	if (!SavePalettes(stream)) return false;

	// Zero denotes absence. Reserve index one for the native default even
	// when all visible terrain currently uses a different tint.
	std::vector<LightConvertClass *> drawers;
	std::unordered_map<LightConvertClass *, int> indices;
	auto add = [&](LightConvertClass *drawer) {
		if (!drawer) return;
		if (indices.emplace(drawer, int(drawers.size()) + 1).second) drawers.push_back(drawer);
	};
	const bool hasDefault = TileDrawers.Count() > 0 && TileDrawers[0];
	if (hasDefault) add(TileDrawers[0]);
	for (int i = 0; i < Map.Array.Length(); ++i) {
		if (auto *cell = Map.Array[i]) add(cell->Drawer);
	}
	if (FAILED(Write(stream, hasDefault)) ||
		FAILED(WriteCount(stream, int(drawers.size()), Map.Array.Length() + 1))) return false;
	for (auto *drawer : drawers) {
		if (!Normal(*drawer).Save(stream) || FAILED(Write(stream, drawer->Shade_Count()))) return false;
	}
	for (int i = 0; i < Map.Array.Length(); ++i) {
		auto *cell = Map.Array[i];
		if (cell && FAILED(Write(stream, cell->Drawer ? indices.at(cell->Drawer) : 0))) return false;
	}
	return true;
}

bool LoadLighting(IStream *stream)
{
	if (!LoadPalettes(stream)) return false;
	bool hasDefault = false;
	int count = 0;
	if (FAILED(Read(stream, hasDefault)) || FAILED(ReadCount(stream, count, Map.Array.Length() + 1))
		|| (hasDefault && !count)) return false;
	std::vector<LightConvertClass *> drawers(count + 1, nullptr);
	if (count && !VisibleSurface) return false;
	if (count && !TileDrawers.Count()) IsometricTileTypeClass::Init_Drawers();
	if (count && (!TileDrawers.Count() || !TileDrawers[0])) return false;

	for (int id = 1; id <= count; ++id) {
		Tint tint{};
		int levels = 0;
		if (!tint.Load(stream) || FAILED(Read(stream, levels)) ||
			(levels != 27 && levels != DRAWER_INTENSITY_LEVELS)) return false;
		auto *drawer = hasDefault && id == 1 ? TileDrawers[0] : nullptr;
		if (!drawer) {
			drawer = new LightConvertClass(IsoTilePalette, GamePalette, *VisibleSurface,
				tint.r, tint.g, tint.b, true, nullptr, levels);
			if (!TileDrawers.Add(drawer)) {
				delete drawer;
				return false;
			}
		}
		// Post_Load_Game reapplies any superweapon tint to these normal colors.
		drawer->NormalRedTint = tint.r;
		drawer->NormalGreenTint = tint.g;
		drawer->NormalBlueTint = tint.b;
		drawers[id] = drawer;
	}
	for (int i = 0; i < Map.Array.Length(); ++i) {
		auto *cell = Map.Array[i];
		if (!cell) continue;
		int id = 0;
		if (FAILED(ReadCount(stream, id, count))) return false;
		if (cell->Drawer) cell->Drawer->Remove_Reference();
		cell->Drawer = drawers[id];
		if (cell->Drawer) cell->Drawer->Add_Reference();
	}
	return true;
}

} // namespace save
