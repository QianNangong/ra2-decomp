// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
#pragma once

#include "misc.h"
#include "palette.h"
#include "win.h"
#include "xsurface.h"

#include "pixel32.h"

namespace Display { struct Scroll; }

class DSurface : public XSurface
{
		typedef XSurface BASECLASS;

	public:
		virtual ~DSurface(void) override;

		enum class Layout { Fixed, Scrolling, Panel };
		DSurface(int width, int height, unsigned char = false, bool = false);
		DSurface(int width, int height, Layout layout);

		HDC GetDC(void);
		int ReleaseDC(HDC hdc);

		static DSurface * Create_Primary(DSurface ** backsurface1=NULL);

		virtual bool Draw_Depth_Shaded_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, unsigned color, int start_depth, int end_depth, bool write_depth = false) override;
		virtual bool Draw_Depth_Glow_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, int glow_strength, int start_depth, int end_depth, bool write_depth = false) override;
		virtual bool Draw_Depth_Antialiased_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, RGBClass & color, int start_depth, int end_depth, bool write_depth, bool blend_red, bool blend_green, bool blend_blue, float intensity) override;
		virtual bool DrawRGBMultiplyingLine(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, RGBClass const & color, float intensity, int start_depth, int end_depth) override;

		virtual int Draw_Masked_Dashed_Line(Point2D const & startpoint, Point2D const & endpoint, unsigned color, bool pattern[], int offset, bool draw_on_zero_alpha) override;
		virtual bool Draw_Masked_Line(Point2D const & startpoint, Point2D const & endpoint, unsigned color, bool draw_on_zero_alpha) override;
		virtual bool Draw_Ping_Pong_Gradient_Line(Rect const & cliprect, Point2D const & startpoint, Point2D const & endpoint, RGBClass const & start_color, RGBClass const & end_color, float & gradient_step, float & gradient_position) const;
		bool Draw_Trail_Line(Rect const & cliprect, Point2D & startpoint, Point2D & endpoint, RGBClass & color, int alpha, int start_height, int end_height);

		virtual void * Lock(Point2D point = Point2D(0, 0)) const override;
		virtual void * Lock_Region(Point2D point, Rect const &area) const override;
		virtual void Mark_Changed(Rect const &area) const override;
		virtual bool Unlock(void) const override;
		virtual bool Can_Lock(int x = 0, int y = 0) const override;

		virtual int Bytes_Per_Pixel(void) const override {return sizeof(Pixel32);}
		virtual int Stride(void) const override {return Width * int(sizeof(Pixel32));}
		bool Present(void) const;

		// The battlefield pages, sidebar and primary track their own writes.
		bool Pan_Battlefield(DSurface &tiles, Rect const &area, int dx, int dy);
		bool Restore_Terrain(DSurface &tiles, Rect const &area);
		bool Copy_Battlefield(DSurface &source, Rect const &dest, int dx, int dy, int field);
		void Copy_Panel(DSurface &panel, int x);

		// Only the panel has retained artwork. A write to any of the
		// covered scanlines, including a temporary overlay, invalidates it.
		struct PanelArt {
			int top, height;
			const void *image, *palette;
			int value;
			Pixel32 color = 0;
		};
		bool Has_Panel_Art(const PanelArt &art) const;
		void Keep_Panel_Art(const PanelArt &art);

		static constexpr bool AllowStretchBlits = true;
		static constexpr int RedRight = 16;
		static constexpr int GreenRight = 8;
		static constexpr int BlueRight = 0;
		static constexpr int RedLeft = 0;
		static constexpr int GreenLeft = 0;
		static constexpr int BlueLeft = 0;

		static int Build_Hicolor_Pixel(int red, int green, int blue)
		{
			return Pack_RGB32(red, green, blue);
		}
		static int Build_Hicolor_Pixel(RGBClass const & rgb)
		{
			return Build_Hicolor_Pixel(rgb.Get_Red(), rgb.Get_Green(), rgb.Get_Blue());
		}
		static RGBClass Deconstruct_Hicolor_Pixel(Pixel32 color)
		{
			return RGBClass((color >> 16) & 255, (color >> 8) & 255, color & 255);
		}
		static Pixel32 Blend_Pixel(Pixel32 src, Pixel32 dst, int level)
		{
			return Blend_RGB32(src, dst, level > 0 ? level : 0);
		}
		static void Build_Remap_Table(Pixel32 * table, int count, PaletteClass const & palette);
		static constexpr Pixel32 Get_Halfbright_Mask() {return 0x007f7f7fu;}
		static constexpr Pixel32 Get_Quarterbright_Mask() {return 0x003f3f3fu;}
		static constexpr Pixel32 Get_Eighthbright_Mask() {return 0x001f1f1fu;}
		static constexpr int Get_Red_Right() {return RedRight;}
		static constexpr int Get_Red_Left() {return RedLeft;}
		static constexpr int Get_Green_Right() {return GreenRight;}
		static constexpr int Get_Green_Left() {return GreenLeft;}
		static constexpr int Get_Blue_Right() {return BlueRight;}
		static constexpr int Get_Blue_Left() {return BlueLeft;}
		bool Is_Lost(void) const {return Pixels == nullptr;}

	private:
		struct Changes;
		void Track_Changes();
		void Make_Room(int delta);
		void Scroll_Primary(const Display::Scroll &scroll);
		Pixel32 *Storage = nullptr;
		int MarginRows = 0;
		Changes *Damage = nullptr;
		Pixel32 *Pixels = nullptr;
		HBITMAP Bitmap = nullptr;
		HDC DrawingDC = nullptr;
		HGDIOBJ OriginalBitmap = nullptr;
		bool IsPrimary = false;
		mutable CRITICAL_SECTION BufferGuard;

		DSurface(DSurface const &) = delete;
		DSurface &operator=(DSurface const &) = delete;
};
