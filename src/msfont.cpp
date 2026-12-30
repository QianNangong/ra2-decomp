// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "msfont.h"
#include "msanim.h"
#include "_mixfile.h"
#include "_palette.h"
#include "_surface.h"
#include "ccfile.h"
#include "convert.h"
#include "data.h"
#include "dbgprint.h"
#include "draw.h"
#include "dsaudio.h"
#include "dsurface.h"
#include "globals.h"
#include "goptions.h"
#include "mixfile.h"
#include "palette.h"
#include "shapeset.h"

#include <cstring>

// SYNTHETIC: GAMEMD 0x005D2DE0 SYMBOL
// _$E2

#include "filesystem.h"

void __cdecl DebugString(char const * format, ...);
int AudioDeviceAvailable(void);

// FUNCTION: GAMEMD 0x005D2E00
MSFont::MSFont(bool use_side_palette) :
	FontWidth(0),
	FontHeight(0),
	Red(0),
	Green(0),
	Blue(0),
	Color(0),
	FontFile(nullptr),
	Drawer(nullptr),
	AllocLoaded(false)
{
	Init(use_side_palette);
}

// FUNCTION: GAMEMD 0x005D2E30
MSFont::~MSFont(void)
{
	delete Drawer;
	if (AllocLoaded) delete[] reinterpret_cast<char *>(FontFile);
}

// FUNCTION: GAMEMD 0x005D2E90
bool MSFont::Init(bool use_side_palette)
{
	// Only the cached shape is shared. Each font stores its own converter,
	// dimensions and colour, and may use a different side palette.
	if (!VisibleSurface) return false;
	CCFileClass colors(use_side_palette ? "SIDEFNT3.PAL" : "FULLFNT3.PAL");
	PaletteClass palette;
	if (!colors.Is_Available() || colors.Read(&palette, sizeof(palette)) != sizeof(palette)) return false;
	for (int i = 0; i < 256; ++i) {
		palette[i] = RGBClass(palette[i].Get_Red() << 2, palette[i].Get_Green() << 2, palette[i].Get_Blue() << 2);
	}
	auto *font = static_cast<SHPStruct *>(const_cast<void *>(FileSystem::LoadFile("FULLFNT3.SHP", false)));
	bool allocated = !font;
	if (!font) {
		CCFileClass file("FULLFNT3.SHP");
		font = SHPStruct::Load_Allocated(file);
	}
	if (!font || font->Get_Count() < 3 || font->Get_Width() <= 0 || font->Get_Height() <= 0) {
		if (allocated) delete[] reinterpret_cast<char *>(font);
		return false;
	}

	auto *drawer = new ConvertClass(palette, palette, *VisibleSurface);
	if (!drawer) {
		if (allocated) delete[] reinterpret_cast<char *>(font);
		return false;
	}
	delete Drawer;
	if (AllocLoaded) delete[] reinterpret_cast<char *>(FontFile);
	FontFile = font;
	AllocLoaded = allocated;
	Drawer = drawer;
	FontWidth = font->Get_Width();
	FontHeight = font->Get_Height();
	Red = palette[68].Get_Red();
	Green = palette[68].Get_Green();
	Blue = palette[68].Get_Blue();
	Color = DSurface::Build_Hicolor_Pixel(Red, Green, Blue);
	AudioDeviceAvailable();
	return true;
}

// FUNCTION: GAMEMD 0x005D30C0
void MSFont::Get_String_Rect(wchar_t const * string, Rect & rect)
{
	int max_width = 0;

	if (string != NULL && wcslen(string) != 0) {

		int height = FontHeight;

		do {
			int width = 0;
			while (*string && *string != '\n') {
				width += Get_Character_Width(*string++);
			}

			if (width > max_width) {
				max_width = width;
			}

			if (*string == '\n') {
				string++;
				height += FontHeight;
			}

		} while (*string);

		rect.Set(0, 0, max_width + FontWidth, height);
		return;
	}

	rect.Set(0, 0, 0, 0);
}

// FUNCTION: GAMEMD 0x005D3170
int MSFont::Get_String_Width(wchar_t const * string)
{
	int max_width = 0;

	if (string != NULL) {
		do {
			int width = 0;
			while (*string && *string != '\n') {
				width += Get_Character_Width(*string++);
			}

			if (*string == '\n') {
				string++;
			}

			if (width > max_width) {
				max_width = width;
			}

		} while (*string);
	}

	return(max_width);
}

// FUNCTION: GAMEMD 0x005D31D0
int MSFont::Get_Character_Width(wchar_t character)
{
	if (!FontFile) return 0;
	unsigned char ch = (unsigned char)character;
	CharToOemBuff((LPCSTR)&ch, (LPSTR)&ch, 1);

	if (ch == ' ') {
		return(8);
	}

	if (ch > ' ') {
		int index = (0 >= ch - 33) ? 0 : ch - 33;
		index = (216 <= index) ? 216 : index;

		int shape_frame = index * 3;
		return(FontFile->Get_Rect(shape_frame + 2).Width + 1);
	}
	return(0);
}

// FUNCTION: GAMEMD 0x005D3250
void MSFont::Draw_Character(Surface * surface, wchar_t character, int x, int y, int frame, bool do_sound)
{
	if (!surface || !Drawer || !FontFile || unsigned(frame) >= 3) return;
	unsigned char ch = static_cast<unsigned char>(character);
	CharToOemBuff((LPCSTR)&ch, (LPSTR)&ch, 1);

	if ((unsigned char)ch > ' ') {

		int index = (0 >= (unsigned char)ch - 33) ? 0 : (unsigned char)ch - 33;
		index = (216 <= index) ? 216 : index;

		int shape_frame = index * 3;

		Draw_Shape(*surface, *Drawer, (ShapeSet *)FontFile, shape_frame + frame, Point2D(x - FontFile->Get_Rect(shape_frame + 2).X, y), surface->Get_Rect(), SHAPE_WIN_REL);
	}
}

// FUNCTION: GAMEMD 0x005D3330
void MSFont::Draw_String(Surface * surface, wchar_t const * string, int x, int y, int frame)
{
	if (!string || !surface || !Drawer || !FontFile) return;
	int current_x = x;
	for (; *string; ++string) {
		if (*string == '\n') {
			current_x = x;
			y += FontHeight;
		} else {
			if (*string > ' ') Draw_Character(surface, *string, current_x, y, frame, false);
			current_x += Get_Character_Width(*string);
		}
	}
}

// SYNTHETIC: GAMEMD 0x005D3450
// ??_GMSFont@@UAEPAXI@Z
