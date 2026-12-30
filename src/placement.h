// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#pragma once

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>

namespace Placement {
// INI placement records have positional optional fields. Splitting in place
// keeps empty columns and avoids sharing a strtok cursor with object creation.
class Record
{
public:
	explicit Record(char * line)
	{
		while (line && count < 16) {
			char * end = std::strchr(line, ',');
			if (end) *end = 0;
			while (*line == ' ' || *line == '\t') ++line;
			char * last = line + std::strlen(line);
			while (last > line && (last[-1] == ' ' || last[-1] == '\t')) *--last = 0;
			fields[count++] = *line ? line : nullptr;
			line = end ? end + 1 : nullptr;
		}
	}

	char const * operator[](int index) const
	{
		return index >= 0 && index < count ? fields[index] : nullptr;
	}

	int Number(int index, int fallback = 0) const
	{
		const char * field = (*this)[index];
		if (!field) return fallback;
		char * end;
		errno = 0;
		const long value = std::strtol(field, &end, 10);
		return errno == ERANGE || *end || value < INT_MIN || value > INT_MAX ? fallback : int(value);
	}

	bool Has_Position(bool separate_xy) const
	{
		const int x = Number(3, -1);
		const int y = Number(4, -1);
		return fields[0] && fields[1] && x >= 0 && (!separate_xy || (x <= SHRT_MAX && y >= 0 && y <= SHRT_MAX));
	}

private:
	char * fields[16] = {};
	int count = 0;
};

constexpr int Health(int fraction, int maximum)
{
	if (fraction >= 256) return maximum;
	if (fraction <= 0) return 1;
	const int hp = int((static_cast<long long>(maximum) * fraction) / 256);
	return hp > maximum - 3 ? maximum : hp > 0 ? hp : 1;
}

constexpr int Deployed_Health(int hp, int maximum, int new_maximum)
{
	if (hp <= 0 || maximum <= 0 || new_maximum <= 0) return 0;
	if (hp >= maximum) return new_maximum;
	const int value = int((static_cast<long long>(hp) * new_maximum + maximum / 2) / maximum);
	return value > 0 ? value : 1;
}
}
