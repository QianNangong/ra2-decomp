// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "mpu.h"
#include "win.h"
#include <cmath>
#include <intrin.h>

// FUNCTION: GAMEMD 0x005CAF70
unsigned int Get_CPU_Rate(unsigned int & high)
{
	LARGE_INTEGER frequency;
	if (QueryPerformanceFrequency(&frequency)) {
		high = frequency.HighPart;
		return frequency.LowPart;
	}
	high = 0;
	return(0);
}

static unsigned long TSC_High;
static unsigned long TSC_Low;

// FUNCTION: GAMEMD 0x005CAFB0
void RDTSC(void)
{
	const unsigned __int64 stamp = __rdtsc();
	TSC_Low = static_cast<unsigned long>(stamp);
	TSC_High = static_cast<unsigned long>(stamp >> 32);
}

// FUNCTION: GAMEMD 0x005CAFC0
int Get_RDTSC_CPU_Speed(void)
{
	LARGE_INTEGER frequency;
	if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) return 0;

	// Measure at least 100 us per sample. Keep both counters full-width so a
	// fast QPC, a wrap of its low part or a scheduling delay cannot divide by zero.
	const auto interval = frequency.QuadPart / 10000 + 1;
	unsigned long long cycles = 0;
	long long ticks = 0;
	double recent[3] = {};
	for (int attempt = 0; attempt < 20; ++attempt) {
		LARGE_INTEGER begin, end;
		if (!QueryPerformanceCounter(&begin)) return 0;
		const auto before = __rdtsc();
		do {
			if (!QueryPerformanceCounter(&end)) return 0;
		} while (end.QuadPart - begin.QuadPart < interval);
		const auto elapsed = __rdtsc() - before;
		const auto duration = end.QuadPart - begin.QuadPart;
		cycles += elapsed;
		ticks += duration;
		recent[attempt % 3] = double(elapsed) * frequency.QuadPart / duration / 1e6;
		const double average = (recent[0] + recent[1] + recent[2]) / 3.0;
		if (attempt >= 2 && std::abs(recent[0] - average) <= 1.0
			&& std::abs(recent[1] - average) <= 1.0 && std::abs(recent[2] - average) <= 1.0) break;
	}
	return static_cast<int>(double(cycles) * frequency.QuadPart / ticks / 1e6 + 0.5);
}

// FUNCTION: GAMEMD 0x007C6064
extern "C" unsigned int __cdecl Get_CPU_Clock(unsigned int & high)
{
	const unsigned __int64 stamp = __rdtsc();
	high = static_cast<unsigned int>(stamp >> 32);
	return static_cast<unsigned int>(stamp);
}
