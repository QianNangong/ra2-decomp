// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <windows.h>
#include "game_edition.h"

namespace EditionResources {
	// Only the lookup uses the relocated ordinal. Dialog procedures, the
	// owner-draw layout code and all child controls retain the original IDs.
	inline LPCSTR Dialog(HINSTANCE module, LPCSTR name)
	{
		if (!IS_INTRESOURCE(name)) return name;
		// IDD_WOL_CONNECTING changed from 300 to 304 in YR.
		if (Edition::IsRA2()) {
			return LOWORD(name) == 304 ? MAKEINTRESOURCEA(300) : name;
		}
		if (LOWORD(name) < 10000) {
			LPCSTR relocated = MAKEINTRESOURCEA(10000 + LOWORD(name));
			if (FindResourceA(module, relocated, RT_DIALOG)) return relocated;
		}
		return name;
	}

	// See tools/modern/import_artwork.py. Explorer uses the lowest numbered
	// group icon. The window selects its own group independently of that.
	inline int Icon(int id)
	{
		if (Edition::IsRA2()) return id;
		return id == 93 ? 92 : 10000 + id;
	}

	inline int Cursor(int id)
	{
		return Edition::IsRA2() ? id : 10000 + id;
	}
}
