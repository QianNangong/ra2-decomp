// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#pragma once

#include <cmath>

namespace TerrainLight {
constexpr int Neutral = 1000;
constexpr int One = 65536;
constexpr int Limit(int value) { return value < 0 ? 0 : value > 2 * Neutral ? 2 * Neutral : value; }

// Separate relative RGB from 16.16 brightness. A black tint needs a zero
// multiplier even after the ambient light changes on a subsequent frame.
inline int Normalize(int &r, int &g, int &b)
{
	r = Limit(r);
	g = Limit(g);
	b = Limit(b);
	const int peak = r > g ? (r > b ? r : b) : (g > b ? g : b);
	const int intensity = peak * One / Neutral;
	if (intensity < 66) {
		r = g = b = Neutral;
		return 0;
	}
	auto relative = [&](int value) { return value == peak ? Neutral : value * One / intensity; };
	r = relative(r);
	g = relative(g);
	b = relative(b);
	return intensity;
}

inline int Falloff(int dx, int dy, int visibility)
{
	if (visibility <= 0 || dx < -visibility || dx > visibility || dy < -visibility || dy > visibility) return 0;
	const long long square = 1LL * dx * dx + 1LL * dy * dy;
	if (square >= 1LL * visibility * visibility) return 0;
	const int distance = int(std::sqrt(double(square)));
	return int(1LL * Neutral * (visibility - distance) / visibility);
}

struct Contribution {
	int Red = 0, Green = 0, Blue = 0, Ambient = 0;
	template<class Source>
	void Add(const Source &source, int factor)
	{
		auto weighted = [factor](int value) { return int(1LL * factor * value / Neutral); };
		Red += weighted(source.RedTint);
		Green += weighted(source.GreenTint);
		Blue += weighted(source.BlueTint);
		Ambient += weighted(source.Intensity);
	}
};
}
