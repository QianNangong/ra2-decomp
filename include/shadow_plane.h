// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "geometry.h"
#include "facing.hh"

namespace ShadowPlane {

// Jumpjets can cross a bridge without setting IsOnBridge. Only the supported
// deck casts a shadow, and an object below it still projects onto the ground.
template<class Cell>
int Height(Cell const & cell, int altitude)
{
	if (altitude < BRIDGE_LEPTON_HEIGHT || !cell.IsUnderBridge) return 0;
	return cell.Adjacent_Cell(cell.IsBridgeEastWest ? FACING_N : FACING_W).IsUnderBridge
		? BRIDGE_LEPTON_HEIGHT : 0;
}

constexpr bool Tilt(bool crashing, bool tilt_crash, bool tilted)
{
	return tilted && (!crashing || tilt_crash);
}

} // namespace ShadowPlane
