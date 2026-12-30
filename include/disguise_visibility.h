// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once
#include "ini.h"
#include <cstring>

namespace DisguiseVisibility {
	enum { Owner = 1, Allies = 2, Enemies = 4, Neutral = 8, All = 15 };

	inline int Read(const INIClass &ini, const char *section, int previous)
	{
		char buffer[128];
		if (!ini.Get_String(section, "DisguiseBlinkingVisibility", "", buffer, sizeof(buffer))) return previous;
		int flags = 0;
		char *context = nullptr;
		for (char *word = strtok_s(buffer, ", \t", &context); word; word = strtok_s(nullptr, ", \t", &context)) {
			if (!_stricmp(word, "all")) flags |= All;
			else if (!_stricmp(word, "owner") || !_stricmp(word, "self")) flags |= Owner;
			else if (!_stricmp(word, "ally") || !_stricmp(word, "allies")) flags |= Allies;
			else if (!_stricmp(word, "team")) flags |= Owner | Allies;
			else if (!_stricmp(word, "others")) flags |= Allies | Enemies;
			else if (!_stricmp(word, "enemy") || !_stricmp(word, "enemies")) flags |= Enemies;
			else if (!_stricmp(word, "neutral")) flags |= Neutral;
			else if (_stricmp(word, "none")) return previous;
		}
		return flags;
	}
}
