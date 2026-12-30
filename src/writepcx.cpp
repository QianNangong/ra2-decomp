// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"

#include "dsurface.h"
#include "pcx.h"
#include <vector>

// PCX uses one even-width scanline per channel. A literal 0xc0..0xff
// is encoded as a one-byte run, including the last pixel of a row.
static void Encode_Plane(std::vector<unsigned char> &encoded, Pixel32 const *row, int width, int shift)
{
	for (int x = 0; x < width;) {
		const auto value = static_cast<unsigned char>(row[x] >> shift);
		int count = 1;
		while (count < 63 && x + count < width &&
			static_cast<unsigned char>(row[x + count] >> shift) == value) ++count;
		if (count > 1 || value >= 0xc0) encoded.push_back(0xc0 | count);
		encoded.push_back(value);
		x += count;
	}
	if (width & 1) encoded.push_back(0);
}

// FUNCTION: GAMEMD 0x007B05C0
bool Write_PCX_File(FileClass & file, Surface & pic, PaletteClass *)
{
	const int width = pic.Get_Width();
	const int height = pic.Get_Height();
	if (width <= 0 || width > 65534 || height <= 0 || height > 65536 ||
		pic.Bytes_Per_Pixel() != sizeof(Pixel32)) return false;
	PCX_HEADER header{};
	header.id = 10;
	header.version = 5;
	header.encoding = 1;
	header.pixelsize = 8;
	header.width = width - 1;
	header.height = height - 1;
	header.xres = header.horz_screen_size = short(width);
	header.yres = header.vert_screen_size = short(height);
	header.color_planes = 3;
	header.byte_per_line = (width + 1) & ~1;
	header.palette_type = 1;

	std::vector<unsigned char> encoded;
	encoded.reserve(6 * header.byte_per_line);
	const bool open = !file.Is_Open();
	if (open && !file.Open(FileClass::WRITE)) return false;
	bool ok = file.Write(&header, sizeof(header)) == sizeof(header);
	for (int y = 0; ok && y < height; ++y) {
		const auto row = static_cast<Pixel32 const *>(pic.Lock(Point2D(0, y)));
		if (!row) {
			ok = false;
			break;
		}
		encoded.clear();
		Encode_Plane(encoded, row, width, 16);
		Encode_Plane(encoded, row, width, 8);
		Encode_Plane(encoded, row, width, 0);
		pic.Unlock();
		ok = file.Write(encoded.data(), int(encoded.size())) == int(encoded.size());
	}
	if (open) file.Close();
	return ok;
}
