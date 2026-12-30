// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include "radio.hh"
#include <climits>

namespace Movement {
enum class Boarding { Proceed, Wait, Refuse };

constexpr Boarding Docking_Reply(RadioMessageType reply, bool tethered)
{
	if (tethered || reply == RADIO_ROGER) return Boarding::Proceed;
	// A transport heading for the passenger echoes the docking request.
	return reply == RADIO_DOCKING ? Boarding::Wait : Boarding::Refuse;
}

constexpr Boarding Bridge_Boarding(bool vehicle_on_bridge, bool passenger_on_bridge)
{
	if (!vehicle_on_bridge) return Boarding::Proceed;
	return passenger_on_bridge ? Boarding::Refuse : Boarding::Wait;
}

// Keep the original short-distance tolerance, but don't step over a waypoint
// that is already reachable this frame.
constexpr bool Reached(int distance, int speed, int tolerance)
{
	return distance < tolerance || distance <= speed;
}

constexpr int Step(double base, double multiplier)
{
	if (!(base > 0.0 && multiplier > 0.0)) return 0;
	const double value = base * multiplier;
	// The longest approach threshold is calculated as 50 times speed.
	if (value >= INT_MAX / 50) return INT_MAX / 50;
	return value < 1.0 ? 1 : static_cast<int>(value);
}

constexpr double Jet_Speed(double current, double target, int limit, double acceleration)
{
	if (limit <= 0) return 0.0;
	if (target > limit) target = limit;
	if (target < 0.0) target = 0.0;
	if (acceleration <= 0.0) return target;
	if (current < target) {
		const double next = current + acceleration;
		return next < target ? next : target;
	}
	const double next = current - acceleration * 1.5;
	return next > target ? next : target;
}

constexpr unsigned Terrain_Spots(unsigned config)
{
	return (config & 7u) << 2;
}

constexpr bool Infantry_Remain(unsigned occupied, unsigned terrain)
{
	return (occupied & 0x1cu & ~terrain) != 0;
}

constexpr bool Powered(bool deactivated, bool emp)
{
	return !deactivated && !emp;
}

constexpr int Approach_Height(int height, int bridge_height)
{
	return height >= bridge_height ? height - bridge_height : height;
}

constexpr bool At_Deck(int aircraft_height, int carrier_height)
{
	const auto difference = static_cast<long long>(aircraft_height) - carrier_height;
	return difference > -20 && difference < 20;
}

constexpr int Deploy_Ready_Frame(int frame, int reload, int unload_delay)
{
	const int wait = reload < unload_delay ? reload : unload_delay;
	if (wait <= 0) return frame;
	return frame > INT_MAX - wait ? INT_MAX : frame + wait;
}
}
