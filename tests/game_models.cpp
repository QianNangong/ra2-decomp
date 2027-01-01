// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#define INCLUDE_COM
#include "always.h"
#include "game_driver.h"
#include "ftimer.h"
#include "rect.h"
#include "ccfile.h"
#include "airctype.h"
#include "unittype.h"
#include "unit.h"
#include "planning.h"
#include "isotype.h"
#include "voxlib.h"
#include "motlib.h"
#include "dbgprint.h"
#include "globals.h"
#include "game_edition.h"
#include "credits.h"
#include "house.h"
#include "scenario.h"
#include "sidebar.h"
#include "../src/isospan.h"
#include <cstdio>
#include <cstring>
#include <memory>

extern PlanningNodeClass *PlanningHoverNode;
extern PlanningNodeClass *PlanningSelectedNode;
extern int PlanningRejectedHoverAddress;
extern HouseClass *ObserverHouse;
void __fastcall Planning_Update_Hover(PlanningNodeClass *node);

namespace GameTest {

static bool Check_Observer_HUD()
{
	if (!PlayerPtr || !Scen) return false;
	auto *const saved = ObserverHouse;
	const int credits = PlayerPtr->Available_Money();
	CreditClass counter;
	ObserverHouse = nullptr;
	counter.AI(true);
	bool ok = !SidebarClass::Show_Observer_Sidebar() && counter.Current == (credits < 0 ? 0 : credits);
	ObserverHouse = PlayerPtr;
	const int before = Scen->ElapsedTimer() / TIMER_SECOND;
	counter.AI(true);
	const int after = Scen->ElapsedTimer() / TIMER_SECOND;
	ok = ok && SidebarClass::Show_Observer_Sidebar() == !Edition::IsRA2();
	ok = ok && (Edition::IsRA2() ? counter.Current == (credits < 0 ? 0 : credits) :
		counter.Current >= before && counter.Current <= after);
	ObserverHouse = saved;
	DebugString("TEST observer HUD %s\n", ok ? "passed" : "failed");
	return ok;
}

static bool Check_Planning_Hover()
{
	// At mission start the local player's first units may not have arrived.
	// Use two vehicles already on the map and view the plan as its owner.
	if (Units.Count() < 2 || !Units[0]->House) return false;
	PlanningMemberClass member;
	member.Set_Owner(Units[0]);
	PlanningNodeClass node(1);
	if (!node.PlanningMembers.Add(&member)) return false;

	auto *const oldPlayer = PlayerPtr;
	auto *const oldHover = PlanningHoverNode;
	auto *const oldSelected = PlanningSelectedNode;
	const int oldRejected = PlanningRejectedHoverAddress;
	const bool wasActive = PlanningNodeClass::PlanningModeActive;
	PlayerPtr = Units[0]->House;
	PlanningNodeClass::PlanningModeActive = true;
	PlanningSelectedNode = nullptr;
	Planning_Update_Hover(&node);
	bool ok = PlanningHoverNode == &node;

	// A hotkey selects a unit whose plan does not include this node.
	// Keep the hit-test result unchanged throughout.
	auto *unit = Units[1];
	auto *const oldPlan = unit->Get_Planning_Token();
	{
		PlanningTokenClass otherPlan(unit);
		unit->Set_Planning_Token(&otherPlan);
		if (CurrentObject.Add(unit)) {
			Planning_Update_Hover(&node);
			ok = ok && PlanningHoverNode == nullptr;
			CurrentObject.Delete_Index(CurrentObject.Count() - 1);
		} else {
			ok = false;
		}
	}
	unit->Set_Planning_Token(oldPlan);
	Planning_Update_Hover(&node);
	ok = ok && PlanningHoverNode == &node;

	PlanningNodeClass::PlanningModeActive = wasActive;
	PlanningSelectedNode = oldSelected;
	PlanningHoverNode = oldHover;
	PlanningRejectedHoverAddress = oldRejected;
	PlayerPtr = oldPlayer;
	DebugString("TEST planning hover after selection change %s\n", ok ? "passed" : "failed");
	return ok;
}

static bool Check_Deploy_Weapon()
{
	for (int i = 0; i < Units.Count(); ++i) {
		auto unit = Units[i];
		auto type = unit->Class;
		if (!unit->Is_Weapon_Valid(unit->Get_Class_Weapon_Data(0))) continue;
		const bool configured = type->DeployFireWeaponConfigured;
		const int weapon = type->DeployFireWeapon;
		const int ready = unit->DeployFireReadyFrame;

		type->DeployFireWeaponConfigured = true;
		type->DeployFireWeapon = 0;
		bool ok = unit->Deploy_Fire_Weapon(nullptr) == 0;
		type->DeployFireWeapon = 1;
		const bool secondary = unit->Is_Weapon_Valid(unit->Get_Class_Weapon_Data(1));
		ok = ok && unit->Deploy_Fire_Weapon(nullptr) == (secondary ? 1 : 0);
		type->DeployFireWeapon = INT_MAX;
		ok = ok && unit->Deploy_Fire_Weapon(nullptr) == 0;
		unit->DeployFireReadyFrame = Frame + 1;
		ok = ok && !unit->Deploy_Fire_Ready();
		unit->DeployFireReadyFrame = Frame;
		ok = ok && unit->Deploy_Fire_Ready();

		type->DeployFireWeaponConfigured = configured;
		type->DeployFireWeapon = weapon;
		unit->DeployFireReadyFrame = ready;
		DebugString("TEST deploy weapon and cooldown %s\n", ok ? "passed" : "failed");
		return ok;
	}
	DebugString("TEST deploy not exercised, no armed vehicles\n");
	return true;
}

bool Validate_Models()
{
	// A stale or overwritten lighting table produces speckles even when
	// every column was decoded correctly. Compare against the file again.
	CCFileClass file("voxels.vpl");
	RGBStruct colors[VOXEL_PALETTE_SIZE];
	unsigned char lookup[MAX_PALETTE_LOOKUP_ENTRIES][VOXEL_PALETTE_SIZE];
	VoxelPaletteLibrary palette(colors, lookup);
	if (palette.Read_File(file) || std::memcmp(lookup, VoxelPaletteTranslateTable, sizeof(lookup))) {
		DebugString("TEST voxel light palette mismatch\n");
		return false;
	}
	DebugString("TEST voxel light palette levels %d\n", palette.Header.LUTCount);
	int failures = 0;
	int models = 0;
	int animations = 0;
	int tiles = 0;
	int records = 0;

	// Read independently of the live object caches. Some entries name unused
	// models which are absent from the distribution, so count present files.
	auto check = [&](const auto &types) {
		for (int i = 0; i < types.Count(); ++i) {
			auto type = types[i];
			if (!type || !type->IsVoxel) continue;
			char name[64];
			std::snprintf(name, sizeof(name), "%s.VXL", type->Graphic_Name());
			CCFileClass vxl(name);
			if (!vxl.Is_Available()) continue;
			VoxelLibrary model(vxl);
			if (model.Load_Failed() || !model.Get_Layer_Count()) {
				DebugString("TEST invalid voxel %s\n", name);
				++failures;
				continue;
			}
			++models;
			std::snprintf(name, sizeof(name), "%s.HVA", type->Graphic_Name());
			CCFileClass hva(name);
			if (!hva.Is_Available()) continue;
			MotionLibrary motion(hva);
			if (motion.Load_Failed() || motion.Get_Frame_Count() <= 0 || motion.Get_Layer_Count() <= 0) {
				DebugString("TEST invalid motion %s\n", name);
				++failures;
				continue;
			}
			++animations;
			const Matrix3D &first = motion.Get_Layer_Matrix(0, 0);
			if (&first != &motion.Get_Layer_Matrix(0, motion.Get_Frame_Count())) ++failures;
		}
	};
	check(UnitTypes);
	check(AircraftTypes);

	for (int i = 0; i < IsometricTileTypes.Count(); ++i) {
		for (auto type = IsometricTileTypes[i]; type; type = type->NextTileTypeInSet) {
			if (!type->Filename[0]) continue;
			CCFileClass file(type->Filename);
			if (!file.Is_Available()) continue;
			const int size = file.Size();
			std::unique_ptr<unsigned char[]> tile(size > 0 ? new unsigned char[size] : nullptr);
			if (!tile || file.Read(tile.get(), size) != size || !IsoTile::Valid_Data(tile.get(), size)) {
				DebugString("TEST invalid terrain %s\n", type->Filename);
				++failures;
				continue;
			}
			++tiles;
			const int count = IsoTile::Read_Int(tile.get()) * IsoTile::Read_Int(tile.get() + 4);
			for (int sub = 0; sub < count; ++sub) {
				if (IsoTile::Read_Int(tile.get() + IsoTile::HeaderBytes + sub * 4)) ++records;
			}
		}
	}
	DebugString("TEST models %d motions %d tiles %d records %d failures %d\n", models, animations, tiles, records, failures);
	return models && animations && tiles && records && !failures && Check_Observer_HUD() &&
		Check_Deploy_Weapon() && Check_Planning_Hover();
}

}
