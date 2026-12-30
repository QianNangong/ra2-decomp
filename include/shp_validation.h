// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors

#pragma once

#include "msanim.h"
#include <cstring>

namespace ShapeValidation {
// References initially read only the fixed file header. The in-memory
// reference marker may never originate in an external file.
inline bool Header(const SHPStruct *shape, int size)
{
	return shape && size >= int(sizeof(SHPStruct)) && shape->Flags != -1 &&
		shape->Count >= 0 && shape->Width >= 0 && shape->Height >= 0 &&
		int(sizeof(SHPStruct) + shape->Count * sizeof(SHPFrame)) <= size;
}

// A frame has no separate length field. Check every byte range in the
// original file before handing a frame pointer to the drawing routines.
inline bool File(const SHPStruct *shape, int size)
{
	if (!Header(shape, size)) return false;
	const auto *data = reinterpret_cast<const unsigned char *>(shape);
	const auto *frames = reinterpret_cast<const SHPFrame *>(data + sizeof(SHPStruct));
	const int first = int(sizeof(SHPStruct) + shape->Count * sizeof(SHPFrame));
	for (int index = 0; index < shape->Count; ++index) {
		const auto &frame = frames[index];
		if (!frame.Offset) continue;
		if (frame.Width < 0 || frame.Height < 0 || frame.Offset < first || frame.Offset > size) return false;
		if (!frame.Width || !frame.Height) continue;
		int cursor = frame.Offset;
		if (!(frame.Flags & 2)) {
			if (frame.Width * frame.Height > size - cursor) return false;
			continue;
		}
		// Length words include the prefix and can be unaligned.
		for (int y = 0; y < frame.Height; ++y) {
			unsigned short bytes;
			if (size - cursor < int(sizeof(bytes))) return false;
			std::memcpy(&bytes, data + cursor, sizeof(bytes));
			if (bytes < 2 || bytes > size - cursor) return false;
			cursor += bytes;
		}
	}
	return true;
}
}
