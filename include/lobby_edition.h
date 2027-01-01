// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <cstring>
#include <string>
#include "country.hh"
#include "game_edition.h"

namespace Lobby {
	inline int LastCountry()
	{
		// The next entry in RA2 is a non-player house, not Yuri.
		return Edition::IsRA2() ? COUNTRY_RUSSIA : COUNTRY_YURI;
	}

	inline bool IsCustomMap(char const *name)
	{
		const char *ext = name ? strrchr(name, '.') : nullptr;
		return ext && !_stricmp(ext, Edition::Select(".MPR", ".YRM"));
	}

	inline bool IsOtherEditionMap(char const *name)
	{
		const char *ext = name ? strrchr(name, '.') : nullptr;
		return ext && !_stricmp(ext, Edition::Select(".YRM", ".MPR"));
	}

	// LAN options are comma-separated fields, with ':' and '@' between lists.
	// Preserve these characters in map and player names through tokenization.
	inline std::string EncodeField(char const *name)
	{
		std::string out;
		for (; *name; ++name) {
			switch (*name) {
			case '%': out += "%25"; break;
			case ',': out += "%2C"; break;
			case ':': out += "%3A"; break;
			case '@': out += "%40"; break;
			default: out += *name; break;
			}
		}
		return out;
	}

	inline void DecodeField(char *name)
	{
		char *out = name;
		while (*name) {
			if (*name == '%') {
				if (!strncmp(name, "%25", 3)) { *out++ = '%'; name += 3; continue; }
				if (!strncmp(name, "%2C", 3)) { *out++ = ','; name += 3; continue; }
				if (!strncmp(name, "%3A", 3)) { *out++ = ':'; name += 3; continue; }
				if (!strncmp(name, "%40", 3)) { *out++ = '@'; name += 3; continue; }
			}
			*out++ = *name++;
		}
		*out = '\0';
	}
}
