// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "anim.h"
#include "ccrand.h"
#include "vanim.h"

// Both warheads and destroyed units can supply parallel lists of voxel
// debris and per-type limits. Never wrap a short list or spin on zero limits.
template<class Type, class AnimList>
void Spawn_Debris(const Type &type, const AnimList &animations, const Coord &where, HouseClass *owner, bool use_animations = true)
{
	if (type.MaxDebris <= 0) return;
	const int lower = std::clamp(type.MinDebris, 0, type.MaxDebris);
	int remaining = Random_Pick(lower, type.MaxDebris);
	const int pairs = min(type.DebrisTypes.Count(), type.DebrisMaximums.Count());
	for (int i = 0; i < pairs && remaining; ++i) {
		const int limit = type.DebrisMaximums[i];
		if (!type.DebrisTypes[i] || limit <= 0) continue;
		// A single kind in the stock rules is the entire voxel pool. With
		// multiple kinds visit each once, honoring all individual limits.
		int count = pairs == 1 ? remaining : (std::min)(remaining, Random_Pick(0, limit));
		remaining -= count;
		while (count-- > 0) new VoxelAnimClass(type.DebrisTypes[i], where, owner);
	}
	if (!use_animations || !animations.Count()) return;
	for (int i = 0; i < remaining; ++i) {
		auto kind = animations[Random_Pick(0, animations.Count() - 1)];
		if (!kind) continue;
		AnimClass *anim = new AnimClass(kind, where + Coord(0, 0, 20), 0, 1,
			ShapeFlags_Type(SHAPE_WIN_REL | SHAPE_CENTER), 0, false);
		if (anim) anim->Set_Owner_House(owner);
	}
}
