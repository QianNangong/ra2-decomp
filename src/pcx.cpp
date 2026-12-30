// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "rect.h"

// SYNTHETIC: GAMEMD 0x006302F0 SYMBOL
// _$E2

#include "pcx.h"
#include "dsurface.h"

#include <memory>
#include <vector>

namespace {
class PcxInput
{
	FileClass &file;
	unsigned char pending[2048];
	int pos = 0;
	int count = 0;
	int remaining;
public:
	PcxInput(FileClass &stream, int bytes) : file(stream), remaining(bytes) {}

	int Next()
	{
		if (pos == count) {
			if (remaining <= 0) return -1;
			count = file.Read(pending, min(int(sizeof(pending)), remaining));
			if (count <= 0) return -1;
			remaining -= count;
			pos = 0;
		}
		return pending[pos++];
	}
};
}

// FUNCTION: GAMEMD 0x00630310
Surface * Read_PCX_File(FileClass & file, PaletteClass * palette, void * buffer, int size)
{
	// The callers that request a palette use byte indices for masks or remaps.
	// Other callers receive the same 32-bit format for indexed and RGB files.
	static_assert(sizeof(PCX_HEADER) == 128);
	if (!file.Is_Available() || !file.Open(FileClass::READ)) return nullptr;
	struct CloseFile {
		FileClass &file;
		~CloseFile() { file.Close(); }
	} close{file};
	PCX_HEADER header;
	if (file.Read(&header, sizeof(header)) != sizeof(header) || header.id != 10 ||
		header.version != 5 || header.pixelsize != 8 || (header.encoding != 0 && header.encoding != 1) ||
		(header.color_planes != 1 && header.color_planes != 3)) return nullptr;

	const int width = header.width - header.x + 1;
	const int height = header.height - header.y + 1;
	const int plane_width = header.byte_per_line;
	const int scan_bytes = header.color_planes * plane_width;
	const bool indexed = header.color_planes == 1;
	const bool keep_indices = indexed && palette;
	const int bpp = keep_indices ? 1 : sizeof(Pixel32);
	if (width <= 0 || height <= 0 || plane_width < width || 1LL * width * height * bpp > INT_MAX ||
		(buffer && 1LL * width * height * bpp > size)) return nullptr;

	RGB colors[256]{};
	const int file_size = file.Size();
	const int tail = indexed ? 1 + sizeof(colors) : 0;
	if (file_size < int(sizeof(header)) + tail) return nullptr;
	const int payload = file_size - int(sizeof(header)) - tail;
	if (1LL * scan_bytes * height > 1LL * payload * (header.encoding ? 63 : 1)) return nullptr;
	if (indexed) {
		unsigned char marker;
		file.Seek(-tail, SEEK_END);
		if (file.Read(&marker, 1) != 1 || marker != 12 ||
			file.Read(colors, sizeof(colors)) != sizeof(colors)) return nullptr;
		file.Seek(sizeof(header), SEEK_SET);
	}

	PcxInput input(file, payload);
	std::vector<unsigned char> row(scan_bytes);
	auto pic = std::make_unique<BSurface>(width, height, bpp, buffer);
	auto bytes = static_cast<unsigned char *>(pic->Lock());
	if (!bytes) return nullptr;
	struct Unlock {
		Surface *surface;
		~Unlock() { surface->Unlock(); }
	} unlock{pic.get()};

	for (int y = 0; y < height; ++y) {
		for (int pos = 0; pos < scan_bytes;) {
			int token = input.Next();
			if (token < 0) return nullptr;
			int count = 1;
			if (header.encoding && token >= 0xc0) {
				count = token & 63;
				token = input.Next();
				if (token < 0 || count == 0 || count > scan_bytes - pos) return nullptr;
			}
			memset(row.data() + pos, token, count);
			pos += count;
		}
		if (keep_indices) {
			memcpy(bytes + y * width, row.data(), width);
		} else {
			auto dest = reinterpret_cast<Pixel32 *>(bytes + y * pic->Stride());
			for (int x = 0; x < width; ++x) {
				if (indexed) {
					const auto &color = colors[row[x]];
					dest[x] = Pack_RGB32(color.red, color.green, color.blue);
				} else {
					dest[x] = Pack_RGB32(row[x], row[x + plane_width], row[x + 2 * plane_width]);
				}
			}
		}
	}

	if (keep_indices) memcpy(palette, colors, sizeof(colors));
	return pic.release();
}
