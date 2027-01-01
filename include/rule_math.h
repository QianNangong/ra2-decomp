// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <cstdint>
#include <limits>

// Gameplay arithmetic used by map and rules authors. Keep this separate from
// bounds checks, allocation sizes and screen coordinates.
namespace RuleMath {
static_assert(std::numeric_limits<int>::digits == 31);

constexpr int Signed(std::uint32_t bits) noexcept
{
	return bits <= 0x7fffffffu ? static_cast<int>(bits) : -1 - static_cast<int>(~bits);
}

// The Westwood VC6 _ftol helper stored a truncated signed 64-bit integer.
// Callers assigning to int consumed the low 32 bits, even for negative bonuses
// outside int range. A masked invalid conversion produced 0x8000000000000000.
constexpr int ToInt(double value) noexcept
{
	if (value >= -0x1p31 && value < 0x1p31) return static_cast<int>(value);
	if (!(value >= -0x1p63 && value < 0x1p63)) return 0;
	return Signed(static_cast<std::uint32_t>(static_cast<std::int64_t>(value)));
}

// The decimal accumulator in the original 32-bit runtime wraps as it
// consumes digits. Limit this behavior to gameplay parameters.
constexpr int Decimal(const char *text) noexcept
{
	while (*text == ' ' || (*text >= '\t' && *text <= '\r')) ++text;
	const bool negative = *text == '-';
	if (negative || *text == '+') ++text;
	std::uint32_t value = 0;
	while (*text >= '0' && *text <= '9') {
		value = value * 10u + static_cast<unsigned>(*text - '0');
		++text;
	}
	return Signed(negative ? 0u - value : value);
}

constexpr int Add(int a, int b) noexcept
{
	return Signed(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
}

constexpr int Multiply(int a, int b) noexcept
{
	return Signed(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b));
}

// The low 32 bits of the product are shifted arithmetically by eight.
constexpr int ProjectileDamage(int multiplier, int strength) noexcept
{
	const int scaled = Multiply(multiplier, strength);
	return scaled < 0 ? -1 - ((-1 - scaled) >> 8) : scaled >> 8;
}

// Prism support uses unsigned division after the 32-bit shift.
constexpr int PrismMultiplier(int modifier, int towers) noexcept
{
	const std::uint32_t percent = static_cast<std::uint32_t>(modifier) * static_cast<std::uint32_t>(towers) + 100u;
	return static_cast<int>((percent << 8) / 100u);
}
}
