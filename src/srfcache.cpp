// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "rect.h"
#include "dsurface.h"
#include "ccfile.h"
#include "srfcache.h"
#include "ownrdraw.h"
#include "pcx.h"
#include <new>
#include <cstdint>

// SYNTHETIC: GAMEMD 0x006B9350 SYMBOL
// _$E2

// FUNCTION: GAMEMD 0x006B9370
int SurfaceCacheConvertPixel(int red, int green, int blue)
{
	int boosted = (green * 15) / 10;
	green = MIN(255, boosted);
	return(DSurface::Build_Hicolor_Pixel(green, red, blue / 4));
}

// FUNCTION: GAMEMD 0x006B93E0
void SurfaceCacheConvertPalette(unsigned char *pal)
{
	unsigned char *p = pal;
	for (int i = 0; i < 256; i++) {
		int red = p[0];
		int green = p[1];
		int blue = p[2];

		p[0] = MIN(255, ((green * 15) / 10));
		p[1] = red;
		p[2] = blue / 4;
		p += 3;
	}
}

template<> inline char Dictionary<Wstring, SurfaceCacheEntry>::remove(Wstring &key);

static unsigned int SurfaceCache_Wstring_Hash(Wstring & string);

// FUNCTION: GAMEMD 0x006B9450
SurfaceCacheClass::SurfaceCacheClass(void) :
	Dictionary<Wstring, SurfaceCacheEntry>(SurfaceCache_Wstring_Hash)
{

}

// FUNCTION: GAMEMD 0x006B94E0
static unsigned int SurfaceCache_Wstring_Hash(Wstring & string)
{
	unsigned int hash = 0;

	hash = string.length();

	for (unsigned int i = 0; i < string.length(); i++) {
		hash += *(string.get() + i);
		hash += i;
		hash = (hash << 8) ^ (hash >> 24);
	}
	return(hash);
}

// FUNCTION: GAMEMD 0x006B9530
SurfaceCacheClass::~SurfaceCacheClass(void)
{
	Wstring key;
	SurfaceCacheEntry value;
	while (removeAny(key, value)) {
		delete value.surf;
	}
}

// FUNCTION: GAMEMD 0x006B9740
bool SurfaceCacheClass::CacheBMP(char const * name, void * bitmap, int bytes)
{
	// Lobby banners are indexed Windows bitmaps. Both the palette and the
	// pixel offset come from the file, and rows are padded to DWORDs.
	BITMAPFILEHEADER filehead;
	BITMAPINFOHEADER header;
	if (!bitmap || bytes < int(sizeof(filehead) + sizeof(header))) return false;
	auto data = static_cast<unsigned char const *>(bitmap);
	memcpy(&filehead, data, sizeof(filehead));
	memcpy(&header, data + sizeof(filehead), sizeof(header));
	if (filehead.bfType != 0x4d42 || header.biSize < sizeof(header) ||
		header.biPlanes != 1 || header.biBitCount != 8 || header.biCompression != BI_RGB ||
		header.biWidth < 1 || header.biHeight == 0 || header.biHeight == INT_MIN) return false;
	const unsigned colors = header.biClrUsed ? header.biClrUsed : 256;
	const auto palette_offset = sizeof(filehead) + uint64_t(header.biSize);
	if (colors > 256 || palette_offset + colors * sizeof(RGBQUAD) > filehead.bfOffBits) return false;
	const int width = header.biWidth;
	const int height = abs(header.biHeight);
	const unsigned row_bytes = (unsigned(width) + 3u) & ~3u;
	const auto end = filehead.bfOffBits + uint64_t(row_bytes) * height;
	if (end > unsigned(bytes) || (filehead.bfSize && end > filehead.bfSize) ||
		uint64_t(width) * height * sizeof(Pixel32) > INT_MAX) return false;

	Pixel32 palette[256]{};
	for (unsigned i = 0; i < colors; ++i) {
		const auto p = data + palette_offset + i * sizeof(RGBQUAD);
		palette[i] = Pack_RGB32(p[2], p[1], p[0]);
	}
	auto surface = new BSurface(width, height, sizeof(Pixel32));
	auto output = static_cast<Pixel32 *>(surface->Lock());
	if (!output) {
		delete surface;
		return false;
	}
	const int pitch = surface->Stride() / int(sizeof(Pixel32));
	for (int y = 0; y < height; ++y) {
		const auto input = data + filehead.bfOffBits + row_bytes * (header.biHeight < 0 ? y : height - y - 1);
		for (int x = 0; x < width; ++x) output[y * pitch + x] = palette[input[x]];
	}
	surface->Unlock();
	SurfaceCacheEntry new_entry;
	new_entry.surf = surface;

	Wstring key(name);
	key.toLower();

	SurfaceCacheEntry old_entry;
	if (getValue(key, old_entry)) {
		remove(key);
		delete old_entry.surf;
	}

	add(key, new_entry);

	return(true);
}

template<> inline char Dictionary<Wstring, SurfaceCacheEntry>::remove(Wstring &key)
{
	SurfaceCacheEntry value;
	return(remove(key, value));
}

// FUNCTION: GAMEMD 0x006B9D00
bool SurfaceCacheClass::CachePCX(char const *name, bool keep_indices, bool red_channel)
{
	int i;
	RGBClass pal[256];
	SurfaceCacheEntry new_entry;
	CCFileClass file(name);
	Surface *pcx = Read_PCX_File(file, (PaletteClass *)&pal);
	Surface *surf = pcx;
	if (pcx == NULL) {
		return(false);
	}
	if (keep_indices && pcx->Bytes_Per_Pixel() != 1) {
		delete pcx;
		return false;
	}
	if (pcx->Bytes_Per_Pixel() == sizeof(Pixel32)) {
		// A planar RGB PCX was already expanded while decoding.
	} else if (!keep_indices) {
		Pixel32 palette_colors[256];
		for (i = 0; i < 256; i++) {
			RGBClass &rgb = pal[i];
			palette_colors[i] = Pack_RGB32(rgb.Get_Red(), rgb.Get_Green(), rgb.Get_Blue());
		}
		Rect rect = pcx->Get_Rect();
		surf = new BSurface(rect.Width, rect.Height, sizeof(Pixel32));
		Pixel32 *s = (Pixel32 *)surf->Lock();
		unsigned char *p = (unsigned char *)pcx->Lock();
		for (i = 0; i < rect.Width * rect.Height; i++) {
			s[i] = palette_colors[p[i]];
		}
		pcx->Unlock();
		surf->Unlock();
		delete pcx;
	} else {
		memcpy(new_entry.palette, pal, sizeof(pal));
	}
	if (red_channel && keep_indices) {
		Rect rect = surf->Get_Rect();
		unsigned char *s = (unsigned char *)surf->Lock();
		for (i = 0; i < rect.Width * rect.Height; i++) {
			s[i] = pal[s[i]].Get_Red();
		}
		surf->Unlock();
	}
	new_entry.surf = surf;
	Wstring key(name);
	key.toLower();
	SurfaceCacheEntry old_entry;
	SurfaceCacheEntry *old_pointer = NULL;
	char found = getPointer(key, &old_pointer);
	if (found && old_pointer) {
		old_entry = *old_pointer;
	}
	if (found) {
		remove(key);
		delete old_entry.surf;
	}
	add(key, new_entry);
	return(true);
}

// FUNCTION: GAMEMD 0x006BA120
bool SurfaceCacheClass::CachePalettedPCX(char const *name)
{
	return(CachePCX(name, true, true));
}

// FUNCTION: GAMEMD 0x006BA140
Surface * SurfaceCacheClass::GetSurface(char const * name, void * palette)
{
	// Look up the cached surface by name.
	{
		Wstring n(name);
		n.toLower();
		static SurfaceCacheEntry _x;

		_x.surf = NULL;

		SurfaceCacheEntry *p = &_x;
		if (getPointer(n, &p)) {
			if (p != NULL) {
				_x = *p;
			}
			if (palette != NULL) {
				memcpy(palette, _x.palette, sizeof(_x.palette));
			}
			return(_x.surf);
		}
	}
	return(NULL);
}

// SYNTHETIC: GAMEMD 0x006BA220 SYMBOL
// _$E27

// FUNCTION: GAMEMD 0x006BA230
void SurfaceCacheClass::Remove(char const *name)
{
	Wstring key(name);
	key.toLower();
	SurfaceCacheEntry entry;
	if (getValue(key, entry)) {
		Surface * surf = entry.surf;
		remove(key, entry);
		delete surf;
	}
	getEntries();
}

// FUNCTION: GAMEMD 0x006BA3E0
bool SurfaceCacheClass::Draw(Rect const & rect, Surface & tosurface, Surface & fromsurface, int x, int y)
{
	if (tosurface.Bytes_Per_Pixel() != sizeof(Pixel32) || fromsurface.Bytes_Per_Pixel() != sizeof(Pixel32) ||
		fromsurface.Get_Width() <= 0 || fromsurface.Get_Height() <= 0) return false;
	Pixel32 * dest = (Pixel32 *)tosurface.Lock();
	if (dest == NULL) {
		return(false);
	}
	Pixel32 const * src = (Pixel32 const *)fromsurface.Lock();
	if (src == NULL) {
		tosurface.Unlock();
		return(false);
	}

	int dest_pitch = tosurface.Stride() / int(sizeof(Pixel32));
	int src_pitch = fromsurface.Stride() / int(sizeof(Pixel32));
	Rect image = fromsurface.Get_Rect();
	Rect trect = tosurface.Get_Rect();

	int x_margin = MAX((image.Width - rect.Width) / 2, 0);
	int y_margin = MAX((image.Height - rect.Height) / 2, 0);
	for (int row = MAX(-rect.Y, 0); row < MIN(rect.Height, trect.Height - rect.Y); ++row) {
		auto output = dest + (rect.Y + row) * dest_pitch;
		int src_row = (y_margin + y + row) % image.Height;
		if (src_row < 0) src_row += image.Height;
		for (int column = MAX(-rect.X, 0); column < MIN(rect.Width, trect.Width - rect.X); ++column) {
			int src_column = (x_margin + x + column) % image.Width;
			if (src_column < 0) src_column += image.Width;
			output[rect.X + column] = src[src_row * src_pitch + src_column];
		}
	}
	fromsurface.Unlock();
	tosurface.Unlock();
	return(true);
}

// FUNCTION: GAMEMD 0x006BA580
bool SurfaceCacheClass::DrawTrans(Rect const & rect, Surface & tosurface, Surface & fromsurface, Pixel32 trans)
{
	if (tosurface.Bytes_Per_Pixel() != sizeof(Pixel32) || fromsurface.Bytes_Per_Pixel() != sizeof(Pixel32) ||
		fromsurface.Get_Width() <= 0 || fromsurface.Get_Height() <= 0) return false;
	Pixel32 * dest = (Pixel32 *)tosurface.Lock();
	if (dest == NULL) {
		return(false);
	}
	Pixel32 * src = (Pixel32 *)fromsurface.Lock();
	if (src == NULL) {
		tosurface.Unlock();
		return(false);
	}
	Rect area = rect;
	area.Width = fromsurface.Get_Width();
	area.Height = fromsurface.Get_Height();
	int pitch = tosurface.Stride() / int(sizeof(Pixel32));
	const int src_pitch = fromsurface.Stride() / int(sizeof(Pixel32));
	for (int y = MAX(-area.Y, 0); y < MIN(area.Height, tosurface.Get_Height() - area.Y); ++y) {
		for (int x = MAX(-area.X, 0); x < MIN(area.Width, tosurface.Get_Width() - area.X); ++x) {
			auto value = src[y * src_pitch + x];
			if (value != trans) dest[(y + area.Y) * pitch + x + area.X] = value;
		}
	}
	tosurface.Unlock();
	fromsurface.Unlock();
	return(true);
}

// FUNCTION: GAMEMD 0x006BA680
bool SurfaceCacheClass::DrawNullsub(Rect const & rect, Surface & tosurface, Surface & fromsurface)
{
	return(false);
}

// FUNCTION: GAMEMD 0x006BA690
bool SurfaceCacheClass::DrawMasked(Rect const & rect, Surface & tosurface, Surface & fromsurface, Surface & masksurface, void * palette, int center, int x_offset, int y_offset)
{
	if (tosurface.Bytes_Per_Pixel() != sizeof(Pixel32) || masksurface.Bytes_Per_Pixel() != 1 ||
		fromsurface.Bytes_Per_Pixel() != (palette ? 1 : sizeof(Pixel32))) return false;
	Pixel32 palette_colors[256];
	const Rect image = fromsurface.Get_Rect();
	const int sx = MAX(x_offset, center ? MAX(0, (image.Width - rect.Width + 1) / 2) : 0);
	const int sy = MAX(y_offset, center ? MAX(0, (image.Height - rect.Height + 1) / 2) : 0);
	const int dx = rect.X + (center ? MAX(0, (rect.Width - image.Width) / 2) : 0);
	const int dy = rect.Y + (center ? MAX(0, (rect.Height - image.Height) / 2) : 0);
	const int width = min(min(rect.Width, tosurface.Get_Width() - dx), min(image.Width, masksurface.Get_Width()) - sx);
	const int height = min(min(rect.Height, tosurface.Get_Height() - dy), min(image.Height, masksurface.Get_Height()) - sy);
	if (width <= 0 || height <= 0) return true;

	Pixel32 * dest = (Pixel32 *)tosurface.Lock();
	if (dest == NULL) {
		return(false);
	}

	Pixel32 * source = NULL;
	unsigned char * palsource = NULL;
	if (palette == NULL) {
		source = (Pixel32 *)fromsurface.Lock();
	} else {
		palsource = (unsigned char *)fromsurface.Lock();
	}
	if (source == NULL && palsource == NULL) {
		tosurface.Unlock();
		return(false);
	}

	unsigned char * mask = (unsigned char *)masksurface.Lock();
	if (!mask) {
		tosurface.Unlock();
		fromsurface.Unlock();
		return false;
	}

	if (palette != NULL) {
		unsigned char * pal = (unsigned char *)palette;
		for (int i = 0; i < 256; i++) {
			palette_colors[i] = DSurface::Build_Hicolor_Pixel(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]);
		}
	}

	int dst_stride = tosurface.Stride() / int(sizeof(Pixel32));
	const int src_stride = fromsurface.Stride() / fromsurface.Bytes_Per_Pixel();
	const int mask_stride = masksurface.Stride();
	for (int y = MAX(0, -dy); y < height; ++y) {
		for (int x = MAX(0, -dx); x < width; ++x) {
			const auto alpha = mask[(sy + y) * mask_stride + sx + x];
			if (alpha) {
				const int index = (y + sy) * src_stride + x + sx;
				auto & output = dest[(dy + y) * dst_stride + dx + x];
				output = OD_Blend_Color(output, source ? source[index] : palette_colors[palsource[index]], alpha);
			}
		}
	}

	tosurface.Unlock();
	fromsurface.Unlock();
	masksurface.Unlock();
	return(true);
}

// TEMPLATE: GAMEMD 0x006BAC40
// ?remove@?$Dictionary@VWstring@@USurfaceCacheEntry@@@@QAEDAAVWstring@@AAUSurfaceCacheEntry@@@Z

// TEMPLATE: GAMEMD 0x006BAEF0
// ?shrink@?$Dictionary@VWstring@@USurfaceCacheEntry@@@@AAEXXZ

// TEMPLATE: GAMEMD 0x006BAFA0
// ?expand@?$Dictionary@VWstring@@USurfaceCacheEntry@@@@AAEXXZ
