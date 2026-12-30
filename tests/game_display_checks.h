// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#pragma once

#include "builtype.h"
#include "ccfile.h"
#include "conquer.h"
#include "dbgprint.h"
#include "disguise_visibility.h"
#include "msanim.h"
#include "sun.h"
#include "globals.h"
#include "house.h"
#include "session.h"
#include "_map.h"

namespace GameTest {
inline bool Check_Image_Types()
{
	auto mismatch = [](int line) {
		DebugString("TEST shape check failed at line %d\n", line);
		return false;
	};
	// Terrain and buildings use the same terminated, row-major cell lists.
	for (int i = 0; i < BSIZE_COUNT; ++i) {
		auto *cells = BuildingTypeClass::Foundation_Occupation(BSizeType(i));
		int width = BuildingTypeClass::SizeWidth[i];
		int height = BuildingTypeClass::SizeHeight[i];
		// Refinery omits cell (2, 1) from the 3x3 footprint.
		int expected = width * height - (i == BSIZE_33_REF ? 1 : 0);
		for (int j = 0; j < expected; ++j) {
			if (unsigned(cells[j].X) >= unsigned(width) || unsigned(cells[j].Y) >= unsigned(height)) return mismatch(__LINE__);
			for (int k = 0; k < j; ++k) if (cells[j] == cells[k]) return mismatch(__LINE__);
		}
		if (cells[expected] != REFRESH_EOL) return mismatch(__LINE__);
	}
	if (BuildingTypeClass::Foundation_Occupation(BSIZE_NONE) != BuildingTypeClass::Foundation_Occupation(BSIZE_11)) return mismatch(__LINE__);

	Cell copied[] = {Cell(10, 20), Cell(1, 1), Cell(2, 2)};
	const auto *large = BuildingTypeClass::Foundation_Occupation(BSIZE_64);
	List_Copy(large, 0, copied + 1);
	if (copied[0] != Cell(10, 20) || copied[1] != Cell(1, 1)) return mismatch(__LINE__);
	List_Copy(nullptr, 2, copied + 1);
	if (copied[1] != REFRESH_EOL) return mismatch(__LINE__);
	List_Copy(large, 2, copied + 1);
	if (copied[1] != Cell(0, 0) || copied[2] != REFRESH_EOL) return mismatch(__LINE__);
	List_Copy(BuildingTypeClass::Foundation_Occupation(BSIZE_00), 2, copied + 1);
	if (copied[1] != REFRESH_EOL) return mismatch(__LINE__);

	INIClass ini;
	const char *key = "DisguiseBlinkingVisibility";
	using namespace DisguiseVisibility;
	if (Read(ini, "country", -1) != -1) return mismatch(__LINE__);
	ini.Put_String("country", key, "owner, ALLIES, neutral");
	if (Read(ini, "country", -1) != (Owner | Allies | Neutral)) return mismatch(__LINE__);
	ini.Put_String("country", key, "others");
	if (Read(ini, "country", -1) != (Allies | Enemies)) return mismatch(__LINE__);
	ini.Put_String("country", key, "none");
	if (Read(ini, "country", -1) != 0) return mismatch(__LINE__);
	ini.Put_String("country", key, "team, invalid");
	if (Read(ini, "country", Enemies) != Enemies) return mismatch(__LINE__);

	// Validate both owned file bytes and the shared, reloadable shape handle.
	RawFileClass incomplete("test_local.dat");
	if (SHPStruct::Load_Allocated(incomplete)) return mismatch(__LINE__);
	SHPReference pips("PIPS.SHP");
	const int count = pips.Get_Count();
	if (count <= 0) return mismatch(__LINE__);
	for (int cycle = 0; cycle < 3; ++cycle) {
		pips.Load();
		if (!pips.Loaded || !pips.Data || pips.GetData()->Get_Count() != count) return mismatch(__LINE__);
		if (pips.Get_Data(-1) || pips.Get_Data(count)) return mismatch(__LINE__);
		pips.Unload();
		if (pips.Loaded || pips.Data || !pips.GetData()) return mismatch(__LINE__);
	}
	DebugString("TEST shape cache, foundations and disguise settings checked\n");
	return true;
}

inline bool Check_Building_Modes()
{
	if (!PlayerPtr || Map.PendingObject || !Map.Can_Repair_Or_Sell()) return false;
	const int buildings = PlayerPtr->CurBuildings;
	PlayerPtr->CurBuildings = 0;
	Map.Repair_Mode_Control(1);
	bool valid = Map.IsRepairMode && !Map.IsSellMode;
	Map.Sell_Mode_Control(1);
	valid = valid && Map.IsSellMode && !Map.IsRepairMode;
	Map.Sell_Mode_Control(0);

	PlayerPtr->IsDefeated = true;
	Map.Sell_Mode_Control(1);
	valid = valid && !Map.IsSellMode;
	PlayerPtr->IsDefeated = false;
	Session.MultiplayerObserver = TRUE;
	Map.Repair_Mode_Control(1);
	valid = valid && !Map.IsRepairMode;
	Session.MultiplayerObserver = FALSE;
	PlayerPtr->CurBuildings = buildings;
	Map.Sell_Mode_Control(0);
	Map.Repair_Mode_Control(0);
	if (valid) DebugString("TEST repair and sell modes checked\n");
	return valid;
}
}
