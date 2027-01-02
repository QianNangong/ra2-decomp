// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "frame_timing.h"
#include "ftimer.h"
#include "win.h"
#include "rect.h"
#include "geometry.h"

EXTERN_C const IID IID_IGameMap = {0x96F02EC7, 0x6FE8, 0x11D1, {0xB6, 0xFD, 0x00, 0xA0, 0x24, 0xDD, 0xAF, 0xD1}};

extern bool Debug_Map;

// SYNTHETIC: GAMEMD 0x004F4030 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x004F4060 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x004F4080 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x004F40A0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x004F40C0 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x004F40E0 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x004F4100 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x004F4140 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x004F4170 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x004F41A0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x004F41D0 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x004F41E0 SYMBOL
// _$E38

#include "gscreen.h"
#include "_bench.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "_tooltip.h"
#include "_xmouse.h"
#include "bench.h"
#include "cctooltip.h"
#include "gadget.h"
#include "goptions.h"
#include "keyboard.h"
#include "session.h"
#include "surface.h"
#include "tactical.h"
#include "dsurface.h"
#include "d2d_display.h"
#include "bench.hh"

// SYNTHETIC: GAMEMD 0x004F4010 SYMBOL
// _$E2

GadgetClass * GScreenClass::Buttons;


extern bool SuppressVisibleSurfaceUpdate;

// SYNTHETIC: GAMEMD 0x004F4200 SYMBOL
// _$E41

// FUNCTION: GAMEMD 0x004F4220
GScreenClass::GScreenClass(void) :
	ScreenX(0),
	ScreenY(0),
	DrawFlags(GS_REDRAW_ALL)
{
}

// FUNCTION: GAMEMD 0x004F4240
LONG GScreenClass::QueryInterface(REFIID riid, LPVOID * ppvObject)
{
	if (ppvObject == NULL) {
		return(E_POINTER);
	}

	if (riid != IID_IUnknown && riid != IID_IGameMap) {
		return(E_NOINTERFACE);
	}

	*ppvObject = reinterpret_cast<IGameMap *>(this);

	reinterpret_cast<IUnknown *>(*ppvObject)->AddRef();
	return(S_OK);
}

// FUNCTION: GAMEMD 0x004F42A0
void GScreenClass::One_Time(void)
{
	Buttons = 0;
}

// FUNCTION: GAMEMD 0x004F42B0
void GScreenClass::Init(TheaterType theater)
{
	Init_Clear();
	Init_IO();
}

// FUNCTION: GAMEMD 0x004F42D0
void GScreenClass::Init_Clear(void)
{
	DrawFlags = GS_REDRAW_ALL;
}

// FUNCTION: GAMEMD 0x004F42E0
void GScreenClass::Init_IO(void)
{
	Buttons = 0;
}

// FUNCTION: GAMEMD 0x004F42F0
void GScreenClass::Flag_To_Redraw(GScreenRedrawFlags flags)
{
	if (TacticalMap != NULL) {
		TacticalMap->IsToRedraw = true;
	}

	if (flags != GS_REDRAW_DIRTY) {
		if (DrawFlags != GS_REDRAW_ALL) {
			DrawFlags = flags;
		}
		Map.Increment_Redraw_Counter();
	}
}

// FUNCTION: GAMEMD 0x004F4320
void GScreenClass::Input(KeyNumType & key, int & x, int & y)
{
	x = Get_Mouse_X();
	y = Get_Mouse_Y();

	if (Buttons != NULL) {
		if (Buttons->Is_List_To_Redraw()) {
			Flag_To_Redraw();
		}

		Surface * oldpage = LogicalSurface;
		LogicalSurface = HiddenSurface;

		key = Buttons->Input();

		LogicalSurface = oldpage;

	} else {
		key = Keyboard->Check();

		if (key != 0) {
			key = Keyboard->Get();
		}
	}

	AI(key, Point2D(x, y));
}

// FUNCTION: GAMEMD 0x004F43F0
bool GScreenClass::SetButtons(GadgetClass & gadget)
{
	return Buttons == &gadget.Head_Of_List();
}

// FUNCTION: GAMEMD 0x004F4410
bool GScreenClass::Add_A_Button(GadgetClass & gadget)
{
	if (SetButtons(gadget)) {
		return false;
	}

	if (Buttons) {
		gadget.Add_Tail(*Buttons);
	} else {
		Buttons = &gadget;
	}
	return true;
}

// FUNCTION: GAMEMD 0x004F4450
bool GScreenClass::Remove_A_Button(GadgetClass & gadget)
{
	if (!SetButtons(gadget)) {
		return false;
	}

	Buttons = (GadgetClass *)gadget.Remove();
	return true;
}

#include "chronoscreen.h"
extern void Multiplayer_Debug_Print(bool);

// FUNCTION: GAMEMD 0x004F4480
void GScreenClass::Render(void)
{
	// Sidebar, command bar, cursor and battlefield belong to one frame.
	Display::FrameBatch frame;
	Surface * oldpage = LogicalSurface;
	LogicalSurface = CompositeSurface;

	MouseCursor->Erase_Mouse(CompositeSurface);

	bool redraw = DrawFlags != GS_REDRAW_DIRTY;
	bool complete = DrawFlags == GS_REDRAW_ALL;
	DrawFlags = GS_REDRAW_DIRTY;

	if (!ChronoScreenEffect::Is_Running()) {
		FrameTiming::Scope stage(FrameTiming::Pan);
		TacticalMap->Render(CompositeSurface, redraw, DRAW_PASS_PAN);
		stage.Next(FrameTiming::Background);
		TacticalMap->Render(CompositeSurface, redraw, DRAW_PASS_BACKGROUND);
		stage.Next(FrameTiming::UI);
		Draw_It(complete);
		stage.Next(FrameTiming::Foreground);
		TacticalMap->Render(CompositeSurface, redraw, DRAW_PASS_FOREGROUND);
	}

	if (SidebarClass::IsToEraseSidebarMouse && !Debug_Map) {
		MouseCursor->Erase_Mouse(SidebarSurface, true);
		SidebarClass::IsToEraseSidebarMouse = false;
	}

	if (Buttons) Buttons->Draw_All(false);

	Session.Messages.Draw();

	if (ToolTips != NULL) {
		ToolTips->Draw_Current();
	}

	if (Session.EnableMultiplayerDebug) {
		Multiplayer_Debug_Print(false);
	}

	MouseCursor->Draw_Mouse(CompositeSurface);
	{
		FrameTiming::Scope measure(FrameTiming::Composite);
		Blit_Display();
	}
	LogicalSurface = oldpage;
}

// FUNCTION: GAMEMD 0x004F45B0
void GScreenClass::Blit_Display(void)
{
	if (!SuppressVisibleSurfaceUpdate) {
		Update_Visible_Surface(false, CompositeSurface, NULL);
		SuppressVisibleSurfaceUpdate = false;
	}
}

extern bool TacticalActive;
extern Rect * CommandBarRect;

// FUNCTION: GAMEMD 0x004F4780
void __fastcall Update_Visible_Surface(bool flip_mouse, Surface *surface, Rect *rect)
{
	Rect default_rect;

	if (rect == NULL) {
		default_rect = surface->Get_Rect();
		rect = &default_rect;
	}

	if (!VisibleSurface) return;
	Rect dest_rect(0, 0, surface->Get_Width(), surface->Get_Height());

	if (Map.ScreenX == 0 && Map.ScreenY == 0) {
	} else {
		if (Map.ScreenX > 0) {
			dest_rect.X += Map.ScreenX;
			dest_rect.Width -= Map.ScreenX;
		} else if (Map.ScreenX < 0) {
			dest_rect.Width += Map.ScreenX;
		}
		if (Map.ScreenY > 0) {
			dest_rect.Y += Map.ScreenY;
			dest_rect.Height -= Map.ScreenY;
		} else if (Map.ScreenY < 0) {
			dest_rect.Height += Map.ScreenY;
		}
	}

	if (!Options.IsSidebarOnRight && !Debug_Map) {
		dest_rect.X += MAX(MIN(SidebarSurface->Get_Width(), VisibleRect.Width - dest_rect.Width), 0);
	}

	{
	Rect src_rect = *rect;

	if (TacticalMap && (TacticalMap->ZoomFactor != 1.0)) {
		int zoom_surface_width = surface->Get_Width();
		int zoom_surface_height = surface->Get_Height();

		Rect tmp;
		double zoomed_width = (double)zoom_surface_width / TacticalMap->ZoomFactor;
		tmp.X = (int)(((double)zoom_surface_width - zoomed_width) / 2.0);
		double zoomed_height = (double)zoom_surface_height / TacticalMap->ZoomFactor;
		tmp.Y = (int)(((double)zoom_surface_height - zoomed_height) / 2.0);
		tmp.Width = (int)zoomed_width;
		tmp.Height = (int)zoomed_height;

		src_rect = tmp;

	} else {
		if (src_rect.Width >= dest_rect.Width) {
			src_rect.Width = dest_rect.Width;
		}
		if (src_rect.Height >= dest_rect.Height) {
			src_rect.Height = dest_rect.Height;
		}
	}

	if (Map.ScreenY < 0) {
		src_rect.Y -= Map.ScreenY;
	}

	if (Map.ScreenX < 0) {
		src_rect.X -= Map.ScreenX;
	}

	if (TacticalActive) {
		bool showing = ToolTips != NULL && ToolTips->IsToolTipShowing();
		if (!Map.IsCommandBarDrawn && Map.ScreenY == 0 && !showing) {
			dest_rect.Height -= CommandBarRect->Height;
			src_rect.Height -= CommandBarRect->Height;
		}
	}

	// Shift the retained view before clearing its newly exposed edges.
	// The original blit also leaves part of the bottom bar untouched.
	const bool copied = surface == CompositeSurface && TacticalActive && CommandBarRect && !flip_mouse &&
		(!TacticalMap || TacticalMap->ZoomFactor == 1.0) &&
		src_rect.Width == dest_rect.Width && src_rect.Height == dest_rect.Height &&
		dest_rect.X - src_rect.X == Map.ScreenX && dest_rect.Y - src_rect.Y == Map.ScreenY &&
		static_cast<DSurface *>(VisibleSurface)->Copy_Battlefield(*CompositeSurface, dest_rect,
			Map.ScreenX, Map.ScreenY, surface->Get_Height() - CommandBarRect->Height);
	if (Map.ScreenX != 0) {
		Rect fill_rect(0, 0, abs(Map.ScreenX), surface->Get_Height() - CommandBarRect->Height);
		fill_rect.X = Map.ScreenX < 0 ? dest_rect.X + dest_rect.Width : dest_rect.X - Map.ScreenX;

		VisibleSurface->Fill_Rect(VisibleSurface->Get_Rect(), fill_rect, 0);
	}

	if (Map.ScreenY != 0) {
		Rect fill_rect(0, 0, surface->Get_Width(), abs(Map.ScreenY));
		fill_rect.Y = Map.ScreenY < 0 ? dest_rect.Y + dest_rect.Height : dest_rect.Y - Map.ScreenY;

		VisibleSurface->Fill_Rect(VisibleSurface->Get_Rect(), fill_rect, 0);
	}

	if (flip_mouse && MouseCursor != NULL) {
		MouseCursor->Draw_Mouse(surface, false);
	}

	if (!copied) {
		VisibleSurface->Blit_From(dest_rect, *surface, src_rect, false, _dialog_count == 0);
	}

	if (flip_mouse && MouseCursor != NULL) {
		Sleep(50);
		MouseCursor->Erase_Mouse(surface, false);
	}
	}
}


// FUNCTION: GAMEMD 0x004F4BB0
void GScreenClass::AI(KeyNumType &, Point2D const &)
{
	if (!(::Frame & 1)) {
		if (ScreenX < 0) {
			ScreenX = -1 - ScreenX;
		} else if (ScreenX > 0) {
			ScreenX = 1 - ScreenX;
		}
		if (ScreenY < 0) {
			ScreenY = -1 - ScreenY;
		} else if (ScreenY > 0) {
			ScreenY = 1 - ScreenY;
		}
	}
}

// FUNCTION: GAMEMD 0x004F4C00
// GScreenClass::~GScreenClass
