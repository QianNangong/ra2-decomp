// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include "object.h"
#include "bomb.h"

// Deployment replaces the original object. Preserve the bomb's existing
// timer and visibility and detach it before the old object is removed.
inline void Transfer_Deployment_Bomb(ObjectClass & from, ObjectClass & to)
{
	auto bomb = from.AttachedBomb;
	if (!bomb || to.AttachedBomb || bomb->Target != &from) return;
	bomb->Target = &to;
	to.AttachedBomb = bomb;
	to.BombVisible = from.BombVisible;
	from.AttachedBomb = nullptr;
	from.BombVisible = false;
}
