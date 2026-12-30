// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "getcpu.h"
#include <cstdio>
#include <cstring>
#include <math.h>
#include "cpuclass.hh"

#include <intrin.h>
#include <float.h>

extern "C" {
	char CPUType;
	char CPUModel;
	char VendorID[16] = "Not available";

	// FUNCTION: GAMEMD 0x007C5F3D
	bool __cdecl Detect_MMX_Availability(void)
	{
		int regs[4];
		__cpuid(regs, 0);
		memcpy(VendorID, &regs[1], 4);
		memcpy(VendorID + 4, &regs[3], 4);
		memcpy(VendorID + 8, &regs[2], 4);
		VendorID[12] = '\0';
		if (regs[0] < 1) {
			CPUType = 4;
			CPUModel = 0;
			return false;
		}
		__cpuid(regs, 1);
		CPUType = (regs[0] >> 8) & 0x0f;
		CPUModel = (regs[0] >> 4) & 0x0f;
		return CPUType >= 5 && (regs[3] & (1 << 23)) != 0;
	}

	// FUNCTION: GAMEMD 0x007C5FFF
	bool __cdecl Detect_CMOV_Availability(void)
	{
		if (CPUType < 5) return false;
		int regs[4];
		__cpuid(regs, 1);
		return (regs[3] & (1 << 15)) != 0;
	}

	// FUNCTION: GAMEMD 0x007C6072
	unsigned short __cdecl Processor(void)
	{
		// All supported Win32 processors implement CPUID.
		return PROC_PENTIUM;
	}

	extern int FPU_FLAG;

	// FUNCTION: GAMEMD 0x007C5EE4
	void __cdecl set_control_word(void)
	{
		// The MSVC runtime handles truncating casts. Retain the CRT control word for diagnostics.
		FPU_FLAG = static_cast<int>(_controlfp(0, 0));
	}
}

// FUNCTION: GAMEMD 0x004E6150
void Get_CPU_Type(int & cpu_type, bool & mmx, char * vendor_id, int vendor_id_length)
{
	mmx = Detect_MMX_Availability();
	Detect_CMOV_Availability();

	cpu_type = (int)CPUType;

	if (vendor_id != NULL && vendor_id_length > 0) {
		strncpy_s(vendor_id, vendor_id_length, VendorID, _TRUNCATE);
	}
}

// FUNCTION: GAMEMD 0x004E6190
int Get_CPU_Class(void)
{
	char vendor[64];

	Detect_MMX_Availability();
	Detect_CMOV_Availability();
	int cpu = (int)CPUType;
	strcpy_s(vendor, VendorID);
	if (cpu == 0 || CPUModel == 0) {
		return CPU_CLASS_UNKNOWN;
	}
	if (strcmpi(vendor, "AuthenticAMD") == 0) {
		return CPU_CLASS_AMD;
	}
	if (strcmpi(vendor, "CyrixInstead") == 0) {
		return CPU_CLASS_CYRIX;
	}
	switch (cpu) {
	case 4:
		return CPU_CLASS_486;
	case 5:
		return CPU_CLASS_PENTIUM;
	case 6:
		switch (CPUModel) {
		case 3:
		case 5:
			return CPU_CLASS_PENTIUM_II;
		case 4:
			return CPU_CLASS_PENTIUM_PRO;
		case 6:
			return CPU_CLASS_CELERON;
		case 7:
		case 8:
		case 10:
			return CPU_CLASS_PENTIUM_III;
		default:
			return CPU_CLASS_PENTIUM_PRO;
		}
	}
	return CPU_CLASS_PENTIUM_4;
}

// FUNCTION: GAMEMD 0x004E62B0
const char * Get_CPU_Type_Name(void)
{
	static const char * names[] = {
		"486", "Pentium", "Pentium Pro", "Pentium II", "Pentium III",
		"Celeron", "Pentium 4", "AMD", "Cyrix"
	};
	int type = Get_CPU_Class();
	if (type > CPU_CLASS_UNKNOWN && type < ARRAY_SIZE(names)) {
		return names[type];
	}
	return "Unknown";
}
