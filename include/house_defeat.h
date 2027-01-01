// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "counter.h"
#include "game_edition.h"
#include "rules.h"
#include "unittype.h"

// Original rules have two playable factions. Never dereference a third
// construction yard, MCV or refinery when the corresponding list ends at two.
template<typename T>
inline int Faction_Type_Count(TypeList<T> const &types, CounterClass const &owned)
{
	int count = 0;
	const int factions = Edition::IsRA2() ? 2 : 3;
	for (int i = 0; i < types.Count() && i < factions; ++i) {
		if (types[i]) count += owned.Value(types[i]->HeapID);
	}
	return count;
}

namespace HouseDefeat {
	inline bool Short_Game(int buildings, CounterClass const &units, RulesClass const &rules)
	{
		return buildings <= 0 && Faction_Type_Count(rules.BaseUnit, units) <= 0;
	}

	// GAME.EXE counts all remaining forces, except immune harvesters.
	inline bool RA2_Long_Game(int buildings, int aircraft, int infantry, int vehicles,
		bool immune, CounterClass const &units, RulesClass const &rules)
	{
		if (buildings || aircraft || infantry) return false;
		if (vehicles && immune) vehicles -= Faction_Type_Count(rules.HarvesterUnit, units);
		return vehicles <= 0;
	}
}
