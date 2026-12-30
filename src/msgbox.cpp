// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "msgbox.h"
#include "_xmouse.h"
#include "_surface.h"
#include "bsurface.h"
#include "pixel32.h"
#include "session.h"
#include "windlg.h"
#include "globals.h"
#include "init.h"
#include "ownrdraw.h"
#include <windows.h>
#include <memory>
#include <vector>
#include "resources/resource_ids.h"
#undef LoadString

// SYNTHETIC: GAMEMD 0x005D3470 SYMBOL
// _$E2

class Surface;
void __fastcall Darken_Surface(Surface * surface, bool update);

namespace OwnerDraw { void Display_Dialog(HWND window); }
namespace OwnerDraw {
	HWND __fastcall Begin_Dialog(int resource, DLGPROC proc, int param);
	void __fastcall End_Dialog(HWND window);
	bool Dialog_Message_Handler(void);
	bool Pause_Message_Paint(HWND window, bool pause);
	void Draw_Message_Background(HWND window, Surface *fallback);
	int __fastcall Default_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
}

namespace {
// Each message owns its own snapshot. A nested prompt must resume the
// previous page, not the front-end movie or an older menu's controls.
class MessageBackground {
	HWND parent = nullptr;
	HWND focus = nullptr;
	std::unique_ptr<BSurface> saved;
	std::vector<HWND> paused;

	static BOOL CALLBACK Pause(HWND window, LPARAM context)
	{
		if (OwnerDraw::Pause_Message_Paint(window, true))
			reinterpret_cast<MessageBackground *>(context)->paused.push_back(window);
		return TRUE;
	}

public:
	void Capture()
	{
		if (!VisibleSurface || !AlternateSurface) return;
		parent = WS_Top_Window();
		focus = GetFocus();
		OwnerDraw::Hide_Tooltip();
		if (parent && (GetWindowLong(parent, GWL_STYLE) & WS_VISIBLE)) {
			// Saving can hide then immediately show this page.
			RedrawWindow(parent, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
		}
		const Rect bounds = VisibleSurface->Get_Rect();
		saved = std::make_unique<BSurface>(bounds.Width, bounds.Height, sizeof(Pixel32));
		MouseCursor->Hide_Mouse();
		if (!saved->Blit_From(*VisibleSurface)) {
			saved.reset();
			MouseCursor->Show_Mouse();
			return;
		}
		if (parent) {
			Pause(parent, LPARAM(this));
			EnumChildWindows(parent, Pause, LPARAM(this));
		}
		OwnerDraw::Draw_Message_Background(parent, saved.get());
		MouseCursor->Show_Mouse();
	}

	void Restore()
	{
		if (!saved) return;
		for (auto window : paused) {
			if (IsWindow(window)) OwnerDraw::Pause_Message_Paint(window, false);
		}
		if (VisibleSurface && AlternateSurface && saved->Get_Rect() == VisibleSurface->Get_Rect()) {
			MouseCursor->Hide_Mouse();
			AlternateSurface->Blit_From(*saved);
			VisibleSurface->Blit_From(*saved);
			MouseCursor->Show_Mouse();
		}
		if (parent && IsWindow(parent) && WS_Top_Window() == parent) {
			if (GetFocus() == parent && IsChild(parent, focus) && IsWindowEnabled(focus)) SetFocus(focus);
			RedrawWindow(parent, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
		}
	}
};
}

bool On_WM_MOVING(HWND window, WPARAM wparam, LPARAM lparam);
BOOL CALLBACK Message_Box_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
void __fastcall Message_Box_On_WM_COMMAND(HWND window, int id, int control, int notify_code);

// FUNCTION: GAMEMD 0x005D3490
int WWMessageBox::Process(wchar_t const * msg, wchar_t const * b1txt, wchar_t const * b2txt, wchar_t const * b3txt, bool preserve)
{
	int retval = -1;
	int numbuttons = 0;

	int mousestate = MouseCursor->Get_Mouse_State();

	bool hasmsg = (msg != NULL && msg[0] != L'\0');
	bool has1 = (b1txt != NULL && b1txt[0] != L'\0');
	bool has2 = (b2txt != NULL && b2txt[0] != L'\0');
	bool has3 = (b3txt != NULL && b3txt[0] != L'\0');

	MessageBackground background;
	if (Session.Is_In_Game() || preserve) background.Capture();
	else Darken_Surface(NULL, true);

	int id = IDD_MSGBOX_3;
	if (has3) {
		id = IDD_MSGBOX_3BUTTON;
	} else if (has2) {
		id = IDD_MSGBOX_2BUTTON;
	}

	HWND dialog = OwnerDraw::Begin_Dialog(id, Message_Box_Proc, 0);
	if (dialog != NULL) {
		SetWindowLong(dialog, DWL_USER, (LONG)&retval);

		if (hasmsg) {
			HWND item = GetDlgItem(dialog, IDC_MSGBOX_TEXT);
			SendMessage(item, OD_SETTEXTW, 0, (LPARAM)msg);
		}
		if (has1) {
			HWND item = GetDlgItem(dialog, IDC_MSGBOX_OK);
			SendMessage(item, OD_SETTEXTW, 0, (LPARAM)b1txt);
			numbuttons = 1;
		}
		if (has2) {
			HWND item = GetDlgItem(dialog, IDCANCEL);
			SendMessage(item, OD_SETTEXTW, 0, (LPARAM)b2txt);
			numbuttons = 2;
		}
		if (has3) {
			HWND item = GetDlgItem(dialog, IDC_MSGBOX_BTN3);
			SendMessage(item, OD_SETTEXTW, 0, (LPARAM)b3txt);
			numbuttons = 3;
		}

		OwnerDraw::Display_Dialog(dialog);

		if (numbuttons > 0) {
			while (MouseCursor->Get_Mouse_State()) {
				MouseCursor->Show_Mouse();
			}
			while (retval < 0) {
				if (OwnerDraw::Dialog_Message_Handler()) {
					break;
				}
				if (!GameActive) {
					Title_Screen_Restore(false);
				}
			}
		} else {
			retval = 0;
		}

		OwnerDraw::End_Dialog(dialog);
	}
	background.Restore();

	while (mousestate < MouseCursor->Get_Mouse_State()) {
		MouseCursor->Hide_Mouse();
	}

	return retval;
}

// FUNCTION: GAMEMD 0x005D36A0
BOOL CALLBACK Message_Box_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	BOOL rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);

	if (rc == FALSE) {
		switch (message) {
			case WM_COMMAND:
				Message_Box_On_WM_COMMAND(window, LOWORD(wparam), 0, HIWORD(wparam));
				rc = FALSE;
				break;

			case WM_MOVING:
				rc = On_WM_MOVING(window, wparam, lparam);
				break;

			default:
				rc = FALSE;
				break;
		}
	}

	return rc;
}

// FUNCTION: GAMEMD 0x005D3760
void __fastcall Message_Box_On_WM_COMMAND(HWND window, int id, int control, int notify_code)
{
	int * retval = (int *)GetWindowLong(window, DWL_USER);

	switch (id) {
		case IDOK:
		case IDCANCEL:
			if (notify_code == BN_CLICKED) {
				*retval = 1;
			}
			break;

		case IDC_MSGBOX_OK:
			if (notify_code == BN_CLICKED) {
				*retval = 0;
			}
			break;

		case IDC_MSGBOX_BTN3:
			if (notify_code == BN_CLICKED) {
				*retval = 2;
			}
			break;
	}
}
