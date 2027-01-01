// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include <string.h>
#include <wchar.h>

// Choose the ruleset once, before opening configuration files, loading
// language data or creating windows. argv[0] need not name the running EXE.
namespace Edition {
	enum class Game { RedAlert2, YurisRevenge };

	inline Game Detect(const wchar_t *modulePath, int argc, const char *const *argv)
	{
		for (int i = 1; i < argc; ++i) {
			if (_stricmp(argv[i], "-RA2") == 0) return Game::RedAlert2;
			if (_stricmp(argv[i], "-YR") == 0) return Game::YurisRevenge;
		}
		const wchar_t *name = modulePath;
		if (name) {
			for (const wchar_t *p = name; *p; ++p) {
				if (*p == L'\\' || *p == L'/') name = p + 1;
			}
			if (_wcsicmp(name, L"ra2.exe") == 0 || _wcsicmp(name, L"game.exe") == 0)
				return Game::RedAlert2;
		}
		return Game::YurisRevenge;
	}

	// Static initializers must not capture this value. Bind data at startup.
	inline Game current = Game::YurisRevenge;

	inline void Initialize(const wchar_t *modulePath, int argc, const char *const *argv)
	{
		current = Detect(modulePath, argc, argv);
	}

	inline bool IsRA2() { return current == Game::RedAlert2; }
	inline const char *Select(const char *ra2, const char *yr) { return IsRA2() ? ra2 : yr; }
	inline const char *ConfigFile() { return Select("RA2.INI", "RA2MD.INI"); }
	inline const char *KeyboardFile() { return Select("KEYBOARD.INI", "KEYBOARDMD.INI"); }
	inline const char *RegistryKey()
	{
		return Select("SOFTWARE\\Westwood\\Red Alert 2", "SOFTWARE\\Westwood\\Yuri's Revenge");
	}
	inline const char *UrlKey()
	{
		return Select("SOFTWARE\\Westwood\\Red Alert 2\\URL", "SOFTWARE\\Westwood\\Yuri's Revenge\\URL");
	}
	inline const char *WindowName() { return Select("Red Alert 2", "Yuri's Revenge"); }
}
