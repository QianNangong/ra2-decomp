// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "house.h"
#include "super.h"
#include "suprtype.h"

// Type and PreDependent are effect names in rules.ini. Events and the
// targeting cursor use positions in the owner's actual weapon list.
inline SuperClass *House_Super_At(HouseClass *house, int slot)
{
	if (!house || unsigned(slot) >= unsigned(house->SuperWeapon.Count())) return nullptr;
	auto *weapon = house->SuperWeapon[slot];
	return weapon && weapon->Class ? weapon : nullptr;
}

inline SuperClass *Find_House_Super(HouseClass *house, SuperWeaponType effect)
{
	if (!house || unsigned(effect) >= SUPER_COUNT) return nullptr;
	SuperClass *best = nullptr;
	for (int i = 0; i < house->SuperWeapon.Count(); ++i) {
		auto *item = House_Super_At(house, i);
		if (!item || item->Class->Type != effect) continue;
		if (item->Is_Present() && item->Is_Ready()) return item;
		if (!best || (item->Is_Present() && (!best->Is_Present() || item->Control.Value() < best->Control.Value())))
			best = item;
	}
	return best;
}

inline bool Super_Nearly_Ready(SuperClass *weapon, double required)
{
	if (!weapon || !weapon->Is_Present()) return false;
	if (weapon->Is_Ready()) return true;
	const int recharge = weapon->GetRechargeTime();
	return recharge > 0 && weapon->Control.Value() <= (1.0 - required) * recharge;
}
