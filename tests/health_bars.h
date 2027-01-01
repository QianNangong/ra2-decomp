// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "aircraft.h"
#include "airctype.h"
#include "bsurface.h"
#include "dbgprint.h"
#include "draw.h"
#include "game_edition.h"
#include "pixel32.h"
#include "shapeset.h"
#include "_convert.h"
#include "_surface.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"
#include <memory>
#include <vector>

namespace GameTest {
// Draw the actual PIPS.SHP frames through the game's palette. In the stock
// palette each filled infantry/vehicle segment has one bright highlight.
inline bool Check_Health_Bar(TechnoClass &object, int segments)
{
	constexpr int side = 512;
	std::vector<Pixel32> pixels(side * side);
	BSurface surface(side, side, sizeof(Pixel32), pixels.data());
	Surface *const saved = LogicalSurface;
	const int strength = object.Strength;
	const bool selected = object.IsSelected;
	LogicalSurface = &surface;
	object.IsSelected = true;
	bool valid = true;
	constexpr Pixel32 highlights[] = {0x00fc00, 0xfcd400, 0xfc0000};
	for (int state = 0; state < 3; ++state) {
		surface.Fill(0);
		object.HealthRatio = 1.0 / (1 << state);
		object.Draw_Health_Bar(Point2D(256, 384), surface.Get_Rect(), false);
		int matches = 0;
		for (auto color : pixels) {
			if ((color & 0xffffff) == highlights[state]) ++matches;
		}
		// Buildings use a diagonal bar whose length depends on the foundation.
		const int expected = MAX(1, int(segments * object.HealthRatio));
		if (segments ? matches != expected : !matches) {
			DebugString("TEST health bar failed type=%s state=%d pixels=%d\n",
				object.Class_Of()->Name(), state, matches);
			valid = false;
		}
	}
	object.IsSelected = selected;
	object.Strength = strength;
	LogicalSurface = saved;
	return valid;
}

inline bool Check_Rank_Pips(TechnoClass &object)
{
	constexpr Pixel32 background = 0x233542;
	std::vector<Pixel32> pixels(128 * 128);
	BSurface surface(128, 128, sizeof(Pixel32), pixels.data());
	Surface *const saved = LogicalSurface;
	const float experience = object.Veterancy.Experience;
	auto *owner = object.House;
	LogicalSurface = &surface;
	object.House = PlayerPtr;
	bool valid = true;
	// The veteran chevron covers 24 pixels, and the elite badge has three.
	const int sizes[] = {Edition::IsRA2() ? 0 : 4, 0, 24, 72};
	for (int rank = -1; rank <= 2; ++rank) {
		object.Veterancy.Experience = float(rank);
		surface.Fill(background);
		object.DrawVeterancyPips(Point2D(64, 64), surface.Get_Rect());
		int drawn = 0;
		for (auto pixel : pixels) if (pixel != background) ++drawn;
		if (drawn != sizes[rank + 1]) {
			DebugString("TEST insignia failed type=%s rank=%d pixels=%d\n", object.Class_Of()->Name(), rank, drawn);
			valid = false;
		}
	}
	object.House = owner;
	object.Veterancy.Experience = experience;
	LogicalSurface = saved;
	return valid;
}

inline bool Check_Ammo_And_Ore_Pips()
{
	const int aircraft = AircraftTypeClass::From_Name("ORCA");
	const int miner = UnitTypeClass::From_Name("HARV");
	if (aircraft < 0 || miner < 0) return false;
	std::unique_ptr<AircraftClass> plane(new AircraftClass(AircraftTypes[aircraft], PlayerPtr));
	std::unique_ptr<UnitClass> truck(new UnitClass(UnitTypes[miner], PlayerPtr));
	const auto *sheet = static_cast<const ShapeSet *>(ObjectTypeClass::Pip2Shapes);
	if (!sheet || !NormalDrawer || plane->Class->MaxAmmo != 1 || plane->Class->PipWrap != 0 ||
		truck->Class->Capacity <= 0) return false;
	std::vector<Pixel32> actual(128 * 128), expected(128 * 128);
	BSurface surface(128, 128, sizeof(Pixel32), actual.data());
	BSurface reference(128, 128, sizeof(Pixel32), expected.data());
	auto check = [&](TechnoClass &object, int y, std::initializer_list<int> frames) {
		surface.Fill(0x233542);
		reference.Fill(0x233542);
		auto *saved = LogicalSurface;
		LogicalSurface = &surface;
		object.Draw_Pips(Point2D(64, 64), Point2D(64, 64), surface.Get_Rect());
		LogicalSurface = saved;
		int x = 59;
		for (int frame : frames) {
			Draw_Shape(reference, *NormalDrawer, sheet, frame, Point2D(x, y), reference.Get_Rect(),
				ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL));
			x += 4;
		}
		if (actual == expected) return true;
		DebugString("TEST pip row failed type=%s ammo=%d wrap=%d frames=%u\n",
			object.Class_Of()->Name(), object.Ammo, object.Techno_Type_Class()->PipWrap, unsigned(frames.size()));
		return false;
	};
	plane->Ammo = 0;
	bool valid = check(*plane, 61, {});
	plane->Ammo = 1;
	valid &= check(*plane, 61, {Edition::IsRA2() ? 12 : 13});
	// Cover wrapped ammo as well as the stock single-missile planes.
	plane->Class->MaxAmmo = 8;
	plane->Class->PipWrap = 2;
	const int empty = Edition::IsRA2() ? 13 : 14;
	valid &= check(*plane, 61, {empty + 1, empty});
	plane->Ammo = 5;
	valid &= check(*plane, 61, {empty + 3, empty + 2});
	plane->Class->PipWrap = 0;
	plane->Class->MaxAmmo = 1;
	plane->Ammo = 1;
	// Campaigns may override the harvester's capacity.
	truck->Storage.Increase_Amount(truck->Class->Capacity * 0.4f, 1);
	truck->Storage.Increase_Amount(truck->Class->Capacity * 0.6f, 0);
	const int gold = Edition::IsRA2() ? 1 : 2;
	valid &= check(*truck, 64, {5, 5, gold, gold, gold});
	DebugString("TEST ammunition and ore pips %s\n", valid ? "passed" : "failed");
	return valid;
}
}
