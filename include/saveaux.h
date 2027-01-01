// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "savepath.h"
#include "rawfile.h"

namespace save {
// INI writers sum the bytes written, so a nonzero result alone cannot detect
// a short write. Preserve an existing seed, preview or co-op file on failure.
class CheckedOutput final : public RawFileClass {
public:
	using RawFileClass::RawFileClass;
	bool complete = true;
	int Write(const void *data, int size) override
	{
		const int count = RawFileClass::Write(data, size);
		if (count != size) complete = false;
		return count;
	}
};

template<class Writer>
bool PublishAuxiliary(const char *leaf, Writer writer)
{
	const Path target(leaf);
	if (!target.Available(true)) return false;
	struct Temporary {
		char name[MAX_PATH]{};
		~Temporary() { if (*name) DeleteFileA(name); }
	} temp;
	if (!GetTempFileNameA(Directory(), "R2A", 0, temp.name)) {
		temp.name[0] = '\0';
		return false;
	}
	CheckedOutput output(temp.name);
	if (!output.Open(FileClass::WRITE) || !writer(output) || !output.complete ||
		!FlushFileBuffers(output.Get_File_Handle())) return false;
	output.Close();
	if (!MoveFileExA(temp.name, target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return false;
	temp.name[0] = '\0';
	return true;
}
} // namespace save
