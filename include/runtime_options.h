// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#if defined(_MSC_VER) && (_MSC_VER < 1950 || _MSC_VER >= 1960 || !defined(_M_IX86))
#error Build the game with the Visual Studio 2026 v145 (14.5x) x86 compiler.
#endif

// Both switches leave the resource reader available.
#ifndef RA2_REQUIRE_LAUNCHER
#define RA2_REQUIRE_LAUNCHER 0
#endif
#ifndef RA2_REQUIRE_CD
#define RA2_REQUIRE_CD 0
#endif
