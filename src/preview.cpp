// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "game_edition.h"
#include "data.h"
#include "preview.h"
#include "preview_codec.h"
#include "display_viewport.h"
#include "rawfile.h"
#include "saveaux.h"
#include <memory>
#include "rect.h"
#include "overtype.h"
#include "_map.h"
#include "_surface.h"
#include "_tactica.h"
#include "ccfile.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "dsurface.h"
#include "language\language.h"
#include "pcx.h"
#include "scenario.h"
#include "surface.h"
#include "tactical.h"
#include "geometry.h"
#include "windlg.h"
#include "dialog.h"
#include "scheme.h"
#include "draw.h"
#include "scenario.h"
#include "shapeset.h"
#include "color.hh"

#include <math.h>

// SYNTHETIC: GAMEMD 0x006404D0 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x006404F0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x00640520 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x00640540 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x00640560 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x00640580 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x006405A0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x006405C0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x00640600 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x00640630 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00640660 SYMBOL
// _$E41
// SYNTHETIC: GAMEMD 0x00640690 SYMBOL
// _$E44
// SYNTHETIC: GAMEMD 0x006406A0 SYMBOL
// _$E47
// SYNTHETIC: GAMEMD 0x006406C0 SYMBOL
// _$E50

// FUNCTION: GAMEMD 0x006406E0
MapPreviewClass::MapPreviewClass(void) :
	SurfacePtr(NULL)
{
}

#include "filesystem.h"

// FUNCTION: GAMEMD 0x006406F0
MapPreviewClass::~MapPreviewClass(void)
{
	if (SurfacePtr != NULL) {
		delete SurfacePtr;
		SurfacePtr = NULL;
	}
}

static ShapeSet * Load_Shape_File(char const * name, bool & allocated)
{
	return static_cast<ShapeSet *>(FileSystem::LoadWholeFileEx(name, allocated));
}

ConvertClass * Get_Shell_Converter(void);

#include "house.h"
#include "lightcon.h"

extern const int StandardResWidth;
extern const int StandardResHeight;
extern const int LowResWidth;
extern const int LowResHeight;

// FUNCTION: GAMEMD 0x00640710
void MapPreviewClass::Blit_Preview(HWND window)
{
	ValidateRect(window, NULL);

	if (SurfacePtr != NULL) {
		RECT winrect;
		Get_Display_Rect(GetDlgItem(window, IDC_PREVIEW_FRAME), &winrect);
		Rect framerect(winrect.left, winrect.top, winrect.right - winrect.left, winrect.bottom - winrect.top);
		const auto box = Display::Viewport::Fit(framerect.Width, framerect.Height, SurfacePtr->Get_Width(), SurfacePtr->Get_Height());
		if (!box.width || !box.height) return;
		Rect destrect(framerect.X + box.left, framerect.Y + box.top, box.width, box.height);
		AlternateSurface->Fill_Rect(framerect, 0);
		AlternateSurface->Blit_From(destrect, *SurfacePtr, SurfacePtr->Get_Rect(), false, false);

		// Retail previews already mark the starts. Only YR numbers them
		// for the start-position selectors on its lobby dialogs.
		if (Edition::IsRA2()) return;
		bool allocated = false;
		static ShapeSet * button = Load_Shape_File("STARTBUT.SHP", allocated);
		ConvertClass * convert = Get_Shell_Converter();
		ColorScheme * scheme = Fetch_Scheme_By_Name("Yellow", 1);

		if (Scen->Width > 0 && Scen->Height > 0 && Scen->NumberStartingPoints > 0 && Scen->NumberStartingPoints <= MAX_PLAYERS) {
			for (int i = 0; i < Scen->NumberStartingPoints; i++) {
				int x = int((1LL * Scen->StartingPoints[i].X - Scen->StartX) * destrect.Width / Scen->Width) + destrect.X;
				int y = int((1LL * Scen->StartingPoints[i].Y - Scen->StartY) * destrect.Height / Scen->Height) + destrect.Y;
				if (button && convert) {
					Draw_Shape(*AlternateSurface, *convert, button, 0, Point2D(x - 9, y - 6), AlternateSurface->Get_Rect(), SHAPE_WIN_REL);
				}
				Fancy_Text_Print_Wide(L"%d", AlternateSurface, &AlternateSurface->Get_Rect(), &(Point2D const &)Point2D(x - 2, y - 6), scheme, 8, TextPrintType(TPF_EFNT|TPF_NOSHADOW), i + 1);
			}
		}
	}
}

#include "terrain.h"

// FUNCTION: GAMEMD 0x00640A40
void MapPreviewClass::DrawMap(XSurface &surface)
{
	if (!SurfacePtr) return;
	// The loading artwork is centered at 640x480 or 800x600 even in
	// widescreen modes. Use the same origin as LoadProgressMgr::Compute_Rects.
	const bool low = VideoModeWidth == LowResWidth;
	Rect frame = low ? Rect(385, 270, 200, 200) : Rect(499, 379, 216, 166);
	frame.X += (surface.Get_Width() - (low ? LowResWidth : StandardResWidth)) / 2;
	frame.Y += (surface.Get_Height() - (low ? LowResHeight : StandardResHeight)) / 2;
	auto box = Display::Viewport::Fit(frame.Width, frame.Height, SurfacePtr->Get_Width(), SurfacePtr->Get_Height());
	if (!box.width || !box.height) return;

	DSurface thumbnail(frame.Width, frame.Height);
	if (!thumbnail.Fill(0)) return;
	Rect dest(box.left, box.top, box.width, box.height);
	thumbnail.Blit_From(dest, *SurfacePtr, SurfacePtr->Get_Rect());
	if (Scen->Width > 0 && Scen->Height > 0) {
		int minx = INT_MAX;
		int miny = INT_MAX;
		Map.Reset_Iterator();
		while (CellClass *cell = Map.Iterate()) {
			if (Map.In_Local_Radar(cell->CellID, false)) {
				auto pixel = Cell_To_Preview_Pixel(cell->CellID);
				minx = MIN(minx, pixel.X);
				miny = MIN(miny, pixel.Y);
			}
		}
		bool allocated = false;
		ShapeSet *shape = Load_Shape_File("mmpb.shp", allocated);
		for (int i = 0; shape && minx != INT_MAX && i < MAX_PLAYERS; ++i) {
			if (!Scen->Is_Valid_Waypoint(i)) continue;
			const auto pixel = Cell_To_Preview_Pixel(Scen->Get_Waypoint_Cell(i)) - Point2D(minx, miny);
			const int x = int(1LL * pixel.X * dest.Width / Scen->Width) + dest.X;
			const int y = int(1LL * pixel.Y * dest.Height / Scen->Height) + dest.Y;
			const int index = Scen->HouseIndices[i];
			if (index < 0 || index >= Houses.Count() || !Houses[index]) {
				thumbnail.Fill_Rect(Rect(x - 1, y - 1, 4, 4), 0);
				continue;
			}
			const int scheme = Houses[index]->Scheme;
			if (scheme < 0 || scheme >= ColorSchemes.Count() || !ColorSchemes[scheme]) continue;
			if (ConvertClass *convert = ColorSchemes[scheme]->Converter) {
				Draw_Shape(thumbnail, *convert, shape, 0, Point2D(x - 3, y - 2), thumbnail.Get_Rect(), SHAPE_WIN_REL);
			}
		}
		if (allocated) delete[] reinterpret_cast<char const *>(shape);
	}
	surface.Blit_From(frame, thumbnail, thumbnail.Get_Rect());
}

// FUNCTION: GAMEMD 0x006410C0
Point2D MapPreviewClass::Cell_To_Preview_Pixel(Cell cell) const
{
	int x;
	int y;
	TacticalMap->Lepton_To_Map_Pixel(Coord(cell).X, Coord(cell).Y, x, y);
	return(Point2D(x / ISO_TILE_PIXEL_W, y / ISO_TILE_PIXEL_H));
}

void __cdecl DebugString(char const * format, ...);

// FUNCTION: GAMEMD 0x00641140
void MapPreviewClass::Create_Preview(void)
{
	CellClass *cptr;

	Map.Reset_Iterator();

	int minx = 10000;
	int miny = 10000;
	int maxx = 0;
	int maxy = 0;

	cptr = Map.Iterate();
	while (cptr != NULL) {
		if (Map.In_Local_Radar(cptr->CellID, false)) {
			Point2D pixel = Cell_To_Preview_Pixel(cptr->CellID);
			if (pixel.X < minx) {
				minx = pixel.X;
			}
			if (pixel.X > maxx) {
				maxx = pixel.X;
			}
			if (pixel.Y < miny) {
				miny = pixel.Y;
			}
			if (pixel.Y > maxy) {
				maxy = pixel.Y;
			}
		}
		cptr = Map.Iterate();
	}

	int width = 2 * (maxx - minx + 1);
	int height = maxy - miny + 1;

	if (SurfacePtr != NULL) {
		delete SurfacePtr;
	}

	SurfacePtr = nullptr;
	if (!PreviewCodec::Capacity(width, height)) return;
	SurfacePtr = new DSurface(width, height);
	if (!SurfacePtr->Fill(0)) {
		delete SurfacePtr;
		SurfacePtr = nullptr;
		return;
	}

	Map.Reset_Iterator();

	cptr = Map.Iterate();

	SurfacePtr->Lock();
	while (cptr != NULL) {
		Cell cell = cptr->Fetch_CellID();
		if (Map.In_Local_Radar(cell, false)) {
			Pixel32 lowcolor, highcolor;
			Map[cell].Preview_Cell_Color(lowcolor, highcolor, false);
			Point2D pixel = Cell_To_Preview_Pixel(cell);

			Point2D offset = pixel - Point2D(minx, miny);
			Rect area(2 * offset.X, offset.Y, 2, 1);

			bool hasradarcolor = false;
			int level = 100;
			int radarcolor = 0;

			if (cptr->Overlay != OVERLAY_NONE) {
				OverlayTypeClass *optr = OverlayTypes[cptr->Overlay];
				RGBClass rgb = optr->Get_Radar_Color(cptr->OverlayData);
				if (optr->IsTiberium) {
					radarcolor = DSurface::Build_Hicolor_Pixel(
						optr->RadarColor.Get_Red(),
						optr->RadarColor.Get_Green(),
						optr->RadarColor.Get_Blue());
					if (radarcolor <= 5) {
						radarcolor = DSurface::Build_Hicolor_Pixel(
							rgb.Get_Red(),
							rgb.Get_Green(),
							rgb.Get_Blue());
					}
					level = 75;
					hasradarcolor = true;
					if (cptr->OverlayData < 2) {
						level = 25;
					} else if (cptr->OverlayData < 5) {
						level = 50;
					}
				} else {
					radarcolor = DSurface::Build_Hicolor_Pixel(
						rgb.Get_Red(),
						rgb.Get_Green(),
						rgb.Get_Blue());
					if (radarcolor <= 5) {
						radarcolor = DSurface::Build_Hicolor_Pixel(
							optr->RadarColor.Get_Red(),
							optr->RadarColor.Get_Green(),
							optr->RadarColor.Get_Blue());
					}
					if (radarcolor != 0) {
						hasradarcolor = true;
					}
				}
			} else {
				TerrainClass *optr = (TerrainClass *)cptr->Cell_Occupier();
				if (optr != NULL && optr->What_Am_I() == RTTI_TERRAIN && !optr->Class->IsStealthy) {
					hasradarcolor = true;
					level = 75;
					radarcolor = DSurface::Build_Hicolor_Pixel(
						optr->Class->RadarColor.Get_Red(),
						optr->Class->RadarColor.Get_Green(),
						optr->Class->RadarColor.Get_Blue());
				}
			}

			if (hasradarcolor) {
				if (level == 100) {
					highcolor = radarcolor;
					lowcolor = radarcolor;
				} else {
					highcolor =
						DSurface::Blend_Pixel(radarcolor, highcolor, level);
					lowcolor =
						DSurface::Blend_Pixel(radarcolor, lowcolor, level);
				}
			}

			if (lowcolor == 0 || highcolor == 0) {
				DebugString(
					"We just got a black pixel for the preview image. "
					"The cell where this happened is %d, %d\n",
					cell.X, cell.Y);
				highcolor = lowcolor =
					DSurface::Build_Hicolor_Pixel(128, 128, 128);
			}

			SurfacePtr->Put_Pixel_Clip(
				area.Top_Left(), lowcolor, SurfacePtr->Get_Rect());
			SurfacePtr->Put_Pixel_Clip(
				area.Bottom_Right(), highcolor, SurfacePtr->Get_Rect());
		}
		cptr = Map.Iterate();
	}

	for (int i = 0; i < FACING_COUNT; i++) {
		if (Scen->Is_Valid_Waypoint(i)) {
			Point2D pixel =
				Cell_To_Preview_Pixel(Scen->Get_Waypoint_Cell(i));
			pixel = pixel - Point2D(minx, miny);
			Rect rect;
			rect.X = 2 * pixel.X - 1;
			rect.Y = pixel.Y - 1;
			rect.Width = 4;
			rect.Height = 4;
			SurfacePtr->Fill_Rect(
				SurfacePtr->Get_Rect(), rect,
				DSurface::Build_Hicolor_Pixel(240, 0, 0));
		}
	}

	SurfacePtr->Unlock();
}

// FUNCTION: GAMEMD 0x006418B0
bool MapPreviewClass::Write_INI(CCINIClass &ini)
{
	const bool temporary = !SurfacePtr;
	if (temporary) Create_Preview();
	if (!SurfacePtr) return false;
	std::vector<unsigned char> packed;
	const bool success = PreviewCodec::EncodeMap(*SurfacePtr, packed)
		&& ini.Put_Rect("Preview", "Size", SurfacePtr->Get_Rect())
		&& ini.Put_UUBlock("PreviewPack", packed.data(), int(packed.size()));
	if (temporary) {
		delete SurfacePtr;
		SurfacePtr = nullptr;
	}
	return success;
}

// FUNCTION: GAMEMD 0x00641B00
bool MapPreviewClass::Read_INI(CCINIClass const &ini)
{
	const_cast<CCINIClass &>(ini).Reset();
	delete SurfacePtr;
	SurfacePtr = nullptr;

	const Rect rect = ini.Get_Rect("Preview", "Size", RECT_NONE);
	const int capacity = PreviewCodec::Capacity(rect.Width, rect.Height);
	if (!capacity || !ini.Entry_Count("PreviewPack")) return false;
	std::vector<unsigned char> packed(capacity);
	const int length = ini.Get_UUBlock("PreviewPack", packed.data(), capacity);
	SurfacePtr = PreviewCodec::DecodeMap(packed.data(), length, rect.Width, rect.Height);
	return SurfacePtr != nullptr;
}

// FUNCTION: GAMEMD 0x00641DB0
bool MapPreviewClass::Read_PCX_Preview(char const *filename)
{
	delete SurfacePtr;
	SurfacePtr = nullptr;
	CCFileClass file(save::MapFile(filename).c_str());
	if (!file.Is_Available(true)) return false;
	std::unique_ptr<Surface> source(Read_PCX_File(file));
	if (!source || !PreviewCodec::Capacity(source->Get_Width(), source->Get_Height())) return false;
	auto image = std::make_unique<DSurface>(source->Get_Width(), source->Get_Height());
	if (!image->Blit_From(*source)) return false;
	SurfacePtr = image.release();
	return true;
}

// FUNCTION: GAMEMD 0x00641EE0
bool MapPreviewClass::Read_INI_Preview(char const *filename)
{
	delete SurfacePtr;
	SurfacePtr = nullptr;
	CCFileClass file(save::MapFile(filename).c_str());
	if (!file.Open(FileClass::READ)) return false;
	CCINIClass ini;
	if (!ini.Load(file, true, false)) return false;
	// Section order is not significant. Read the preview and start points
	// from the same complete INI, including PreviewPack after the Map section.
	ini.Reset();
	Scen->ReadStartPoints(ini);
	return Read_INI(ini);
}

bool MapPreviewClass::Write_Network_Preview(char const *filename) const
{
	if (!SurfacePtr) return false;
	std::vector<unsigned char> packed;
	if (!PreviewCodec::EncodeNetwork(*SurfacePtr, packed)) return false;
	const int size = int(packed.size());
	return save::PublishAuxiliary(filename, [&](FileClass &file) {
		return file.Write(packed.data(), size) == size;
	});
}

bool MapPreviewClass::Read_Network_Preview(char const *filename)
{
	const save::Path path(filename);
	if (!path.Available()) return false;
	RawFileClass file(path.c_str());
	if (!file.Open(FileClass::READ)) return false;
	const int size = file.Size();
	if (size <= 0 || size > PreviewCodec::Capacity(PreviewCodec::NetworkLimit, PreviewCodec::NetworkLimit)) return false;
	std::vector<unsigned char> packed(size);
	if (file.Read(packed.data(), size) != size) return false;
	DSurface *image = PreviewCodec::DecodeNetwork(packed.data(), size);
	if (!image) return false;
	delete SurfacePtr;
	SurfacePtr = image;
	return true;
}
