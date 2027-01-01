// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <cstdint>

namespace lan {
// Increment this when the simulation protocol or network event layout changes.
constexpr std::uint32_t Revision = 3;
constexpr std::uint32_t Magic = 0x5241324c; // RA2L

// All fields in this envelope are network-order. The inner packet belongs
// to the exact Win32 game version and retains the existing event encoding.
struct Header {
	std::uint32_t magic;
	std::uint32_t revision;
	std::uint32_t game;
	std::uint32_t edition;
	std::uint32_t size;
	std::uint32_t checksum;
};
static_assert(sizeof(Header) == 24);
}
