// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "win.h"
#include "game_edition.h"
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace save {

// Keep the on-disk and UDP identities independent of C++ enum ordinals.
inline unsigned EditionID() { return Edition::IsRA2() ? 1u : 2u; }
inline const char *Directory() { return Edition::Select("Saves\\RA2", "Saves\\YR"); }

inline bool LocalDirectory(const char *name, bool create)
{
	DWORD attr = GetFileAttributesA(name);
	if (attr == INVALID_FILE_ATTRIBUTES && create) {
		if (!CreateDirectoryA(name, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
		attr = GetFileAttributesA(name);
	}
	return attr != INVALID_FILE_ATTRIBUTES &&
		(attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == FILE_ATTRIBUTE_DIRECTORY;
}

inline bool EnsureDirectory(bool create = true)
{
	return LocalDirectory("Saves", create) && LocalDirectory(Directory(), create);
}

// Save APIs, dialog rows and network packets carry a leaf name. Resolve it
// exactly once at the point of disk I/O. Never fall back to the game root.
class Path {
	char path[MAX_PATH]{};
public:
	explicit Path(const char *leaf)
	{
		wchar_t wide[MAX_PATH];
		if (!leaf || !*leaf ||
			!MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, leaf, -1, wide, MAX_PATH) ||
			std::wcspbrk(wide, L"\\/:*?\"<>|")) return;
		const auto last = wide[std::wcslen(wide) - 1];
		if (last == L'.' || last == L' ') return;
		if (_snprintf_s(path, _TRUNCATE, "%s\\%s", Directory(), leaf) < 0) path[0] = '\0';
	}
	const char *c_str() const { return path; }
	explicit operator bool() const { return path[0] != '\0'; }
	bool Available(bool create = false) const
	{
		if (!*this || !EnsureDirectory(create)) return false;
		const DWORD attr = GetFileAttributesA(path);
		if (attr == INVALID_FILE_ATTRIBUTES) return create && GetLastError() == ERROR_FILE_NOT_FOUND;
		return !(attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
	}
};

// Keep ordinary maps in the resource search path. Generated seeds and their
// preview use the same logical names in the lobby on both peers.
inline bool GeneratedMap(const char *name)
{
	const char *ext = name ? std::strrchr(name, '.') : nullptr;
	return ext && (!_stricmp(ext, ".sed") || !_stricmp(name, "RandMap.img") ||
		!_stricmp(name, "RandMap.map") || !_stricmp(name, "Preview.bin"));
}

class MapFile {
	const char *original;
	Path generated;
public:
	explicit MapFile(const char *name) : original(GeneratedMap(name) ? nullptr : name),
		generated(original ? nullptr : name) {}
	const char *c_str() const
	{
		return original ? original : (generated.Available() ? generated.c_str() : "");
	}
};

} // namespace save
