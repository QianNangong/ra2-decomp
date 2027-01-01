// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "game_edition.h"
#include "d2d_display.h"
#include "windlg.h"

#include "mainopt.h"

#include "_map.h"
#include "_mixfile.h"
#include "_rect.h"
#include "_surface.h"
#include "convert.h"
#include "data.h"
#include "dbgprint.h"
#include "dsaudio.h"
#include "dsurface.h"
#include "gamedlg.h"
#include "globals.h"
#include "init.h"
#include "language\language.h"
#include "misc.h"
#include "mixfile.h"
#include "msgbox.h"
#include "newmenu.h"
#include "ownrdraw.h"
#include "session.h"
#include "sidebar.h"
#include "sounddlg.h"
#include "techno.h"
#include "geometry.h"
#include "theme.h"
#include "stimer.h"
#include "surface.h"
#include "winfix.h"
#include "wspipx.h"
#include "lanconfig.h"
#include "wwmous.h"

#include "color.hh"

#undef LoadString
#include "stringtable.h"

#include <math.h>
#include "resources/resource_ids.h"

// Asks the network options page to show the chosen card.
#define OD_REFRESH_IPX	(WM_USER + 100)

// SYNTHETIC: GAMEMD 0x0055F760 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x0055F780 SYMBOL
// _$E9
// SYNTHETIC: GAMEMD 0x0055F7B0 SYMBOL
// _$E12
// SYNTHETIC: GAMEMD 0x0055F7D0 SYMBOL
// _$E15
// SYNTHETIC: GAMEMD 0x0055F7F0 SYMBOL
// _$E18
// SYNTHETIC: GAMEMD 0x0055F810 SYMBOL
// _$E21
// SYNTHETIC: GAMEMD 0x0055F830 SYMBOL
// _$E24
// SYNTHETIC: GAMEMD 0x0055F850 SYMBOL
// _$E27
// SYNTHETIC: GAMEMD 0x0055F890 SYMBOL
// _$E30
// SYNTHETIC: GAMEMD 0x0055F8C0 SYMBOL
// _$E33
// SYNTHETIC: GAMEMD 0x0055F8F0 SYMBOL
// _$E36
// SYNTHETIC: GAMEMD 0x0055F920 SYMBOL
// _$E39
// SYNTHETIC: GAMEMD 0x0055F930 SYMBOL
// _$E42
// SYNTHETIC: GAMEMD 0x0055F950 SYMBOL
// _$E45
// SYNTHETIC: GAMEMD 0x0055F970 SYMBOL
// _$E142
GameOptionsClass TempOptions;

// FUNCTION: GAMEMD 0x0055F980
BOOL CALLBACK Mode_Prompt_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	int rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);
	if (rc == 0) {
		int * result = (int *)GetWindowLong(window, DWL_USER);
		switch (message) {
			case WM_COMMAND:
				switch (LOWORD(wparam)) {
					case IDC_TRY_MODE_OK:
						*result = IDOK;
						break;

					case IDC_TRY_MODE_CANCEL:
						*result = IDCANCEL;
						return(FALSE);
				}
				break;

			case OD_SUBCLASSED: {
				wchar_t const * text = StringTable::LoadString("TXT_ABOUT_TO_TRY_MODE", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0xA2);
				HWND item = GetDlgItem(window, IDC_CONFIRM_MODE_TEXT);
				SendMessage(item, OD_SETTEXTW, 0, (LPARAM)text);
				return(FALSE);
			}
		}
		return(FALSE);
	}
	return(rc);
}

namespace OwnerDraw {
	HWND __fastcall Begin_Dialog(int id, DLGPROC proc, int extra);
	void __fastcall End_Dialog(HWND window);
}

// FUNCTION: GAMEMD 0x0055FA30
bool Mode_Prompt_Dialog(void)
{
	int res = -1;

	HWND dialog = OwnerDraw::Begin_Dialog(IDD_OPT_CONFIRM_MODE, (DLGPROC)Mode_Prompt_Dialog_Proc, 0);
	if (dialog != NULL) {
		SetWindowLong(dialog, DWL_USER, (LONG)&res);
		OwnerDraw::Display_Dialog(dialog);

		while (res < 0) {
			if (OwnerDraw::Dialog_Message_Handler()) {
				break;
			}
			Title_Screen_Restore();
		}
		OwnerDraw::End_Dialog(dialog);
	}
	return(res == IDOK);
}

// FUNCTION: GAMEMD 0x0055FAA0
void Apply_Game_Settings(HWND window)
{
	HWND item = GetDlgItem(window, IDC_DETAIL_LEVEL_SLIDER);
	if (item) {
		int v = SendMessage(item, TBM_GETPOS, 0, 0) ? 2 : 0;
		if (Options.DetailLevel != v) {
			Options.DetailLevel = v;
			Map.Reinit_Cell_Drawers();
		}
	}

	item = GetDlgItem(window, IDC_DIFFICULTY_SLIDER);
	if (item) {
		Options.Difficulty = SendMessage(item, TBM_GETPOS, 0, 0);
	}

	item = GetDlgItem(window, IDC_TARGET_LINES);
	if (item) {
		Options.ActionLines = SendMessage(item, BM_GETCHECK, 0, 0) == BST_CHECKED;
		TechnoClass::Set_Action_Lines(Options.ActionLines);
	}

	item = GetDlgItem(window, IDC_SHOW_HIDDEN);
	if (item) {
		Options.ShowHidden = SendMessage(item, BM_GETCHECK, 0, 0) == BST_CHECKED;
	}

	item = GetDlgItem(window, IDC_TOOLTIPS);
	if (item) {
		Options.ToolTips = SendMessage(item, BM_GETCHECK, 0, 0) == BST_CHECKED;
	}

	item = GetDlgItem(window, IDC_SCROLL_SPEED_SLIDER);
	if (item) {
		Options.ScrollRate = (OptionsClass::MAX_SCROLL_SETTING - 1) - SendMessage(item, TBM_GETPOS, 0, 0);
	}

	item = GetDlgItem(window, IDC_MUSIC_VOLUME);
	if (item) {
		Options.Set_Score_Volume(SendMessage(item, TBM_GETPOS, 0, 0) * 0.1, false);
		if (Options.ScoreVolume == 0.0f) {
			Theme.Queue_Song(Theme.What_Is_Playing());
			Theme.Stop(false);
		}
	}

	item = GetDlgItem(window, IDC_SOUND_VOLUME);
	if (item) {
		Options.Set_Sound_Volume(SendMessage(item, TBM_GETPOS, 0, 0) * 0.1, false);
	}

	item = GetDlgItem(window, IDC_VOICE_VOLUME);
	if (item) {
		Options.Set_Voice_Volume(SendMessage(item, TBM_GETPOS, 0, 0) * 0.1, false);
	}
}

BOOL CALLBACK Main_Options_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
BOOL CALLBACK IPX_Options_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

// FUNCTION: GAMEMD 0x0055FC80
void Main_Options_Dialog(void)
{
	bool old_game_active = GameActive;
	GameActive = false;

	HWND handle;
	int rc;
	int in_rc;

	while (true) {
		do {
			TempOptions = Options;
			rc = -1;
			handle = OwnerDraw::Begin_Dialog(IDD_OPT_MAIN, (DLGPROC)Main_Options_Dialog_Proc, 0);
		} while (handle == NULL);
		SetWindowLong(handle, DWL_USER, (LONG)&rc);
		OwnerDraw::Display_Dialog(handle);

		while (rc < 0) {
			if (OwnerDraw::Dialog_Message_Handler() == true) {
				break;
			}
			Title_Screen_Restore();
		}

		Apply_Game_Settings(handle);
		OwnerDraw::End_Dialog(handle);

		switch (rc) {
			case IDC_OPTMAIN_NETWORK:
				in_rc = -1;
				Session.Read_MultiPlayer_Settings();
				handle = OwnerDraw::Begin_Dialog(IDD_OPT_IPX, (DLGPROC)IPX_Options_Proc, 0);
				if (handle) {
					SetWindowLong(handle, DWL_USER, (LONG)&in_rc);
					OwnerDraw::Display_Dialog(handle);

					while (in_rc < 0) {
						if (OwnerDraw::Dialog_Message_Handler() == true) {
							break;
						}
						Title_Screen_Restore();
					}

					OwnerDraw::End_Dialog(handle);
				}
				break;

			case IDC_OPTMAIN_KEYBOARD:
				Options.Hotkey_Dialog();
				break;

			default:
				Options.Save_Settings();
				GameActive = old_game_active;
				return;
		}
	}
}

namespace OwnerDraw {
	int __fastcall Default_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
}
char const * Main_Options_Detail_Level_Labels[OptionsClass::MAX_DETAIL_SETTING] = {
	"TXT_LOW", "TXT_MEDIUM", "TXT_HIGH"
};

char const * Main_Options_Difficulty_Labels[OptionsClass::MAX_DIFFICULTY_SETTING] = {
	"TXT_EASY", "TXT_NORMAL", "TXT_HARD"
};

char const * Main_Options_Scroll_Speed_Labels[OptionsClass::MAX_SCROLL_SETTING] = {
	"TXT_SLOWEST", "TXT_SLOWER", "TXT_SLOW", "TXT_MEDIUM", "TXT_FAST", "TXT_FASTER", "TXT_FASTEST"
};

extern int AudioDeviceAvailable(void);

// Both options pages use the same 32-bit modes, including widescreen
// resolutions. The list item's data always indexes the original pair.
static int Populate_Display_Modes(HWND list, int *&modes, bool combo, int width, int height)
{
	delete [] modes;
	modes = EnumDisplayModes(640, 480, 4096, 4096, 32);
	if (Display::ValidMode(width, height)) {
		int i = 0;
		while (modes && modes[i] && (modes[i] != width || modes[i + 1] != height)) i += 2;
		if (!modes || !modes[i]) {
			auto *expanded = new int[i + 3];
			if (i) memcpy(expanded, modes, sizeof(int) * i);
			delete[] modes;
			modes = expanded;
			modes[i] = width;
			modes[i + 1] = height;
			modes[i + 2] = 0;
		}
	}
	int initial = -1;
	for (int i = 0; modes && modes[2 * i]; ++i) {
		const int w = modes[2 * i];
		const int h = modes[2 * i + 1];
		char label[64];
		sprintf_s(label, "%d x %d x 32", w, h);
		int item = int(SendMessage(list, combo ? OD_COMBOADDSTRING : OD_ADDSTRING, 0, (LPARAM)label));
		if (item < 0) continue;
		if (combo) {
			ComboBox_SetItemData(list, item, i);
		} else {
			ListBox_SetItemData(list, item, i);
		}
		if (w == width && h == height) initial = item;
	}
	return initial;
}

bool Test_Display_Mode_Dialog(int width, int height);

static BOOL CALLBACK Discard_Control_Background(HWND window, LPARAM)
{
	// The control may have cached part of a modal dialog while it was
	// exposed at its new coordinates. Rebuild it from the page artwork.
	On_WM_NCDESTROY(window);
	return TRUE;
}

// FUNCTION: GAMEMD 0x0055FDB0
BOOL CALLBACK Main_Options_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{

	static int * _video_modes;
	static int _current_mode = -1;
	static bool _initialized = false;
	int rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);
	if (rc == 0) {
		int * result = (int *)GetWindowLong(window, DWL_USER);
		switch (message) {
			case WM_COMMAND:
				switch (LOWORD(wparam)) {
					case IDC_OPTMAIN_NETWORK:
					case IDC_OPTMAIN_KEYBOARD:
						delete [] _video_modes;
						_video_modes = NULL;
						*result = LOWORD(wparam);
						break;
					case IDC_BACK:
						if (HIWORD(wparam) == BN_CLICKED) {
							delete [] _video_modes;
							_video_modes = NULL;
							*(int *)GetWindowLong(window, DWL_USER) = IDC_OPTMAIN_MAINMENU;
						}
						break;
					case IDC_OPTMAIN_RESOLUTION:
						if (HIWORD(wparam) == CBN_SELCHANGE) {
							Center_Window_Within_Window(window, MainWindow);
							HWND list = GetDlgItem(window, IDC_OPTMAIN_RESOLUTION);
							if (list) {
								int selected = ComboBox_GetCurSel(list);
								int index = ComboBox_GetItemData(list, selected);
								if (index < 0 || !_video_modes) break;
								TempOptions.ScreenWidth = _video_modes[2 * index];
								TempOptions.ScreenHeight = _video_modes[2 * index + 1];
								if (TempOptions.ScreenWidth != Options.ScreenWidth || TempOptions.ScreenHeight != Options.ScreenHeight) {
									const bool shared = Edition::IsRA2() && !Debug_IngameModeChange;
									if (Edition::IsRA2() && (!Mode_Prompt_Dialog() ||
										(shared && !Test_Display_Mode_Dialog(TempOptions.ScreenWidth, TempOptions.ScreenHeight)))) {
										for (int i = 0; i < ComboBox_GetCount(list); ++i) {
											const int mode = ComboBox_GetItemData(list, i);
											if (mode >= 0 && _video_modes[2 * mode] == Options.ScreenWidth &&
												_video_modes[2 * mode + 1] == Options.ScreenHeight) {
												ComboBox_SetCurSel(list, i);
												break;
											}
										}
										TempOptions.ScreenWidth = Options.ScreenWidth;
										TempOptions.ScreenHeight = Options.ScreenHeight;
									} else {
										Options.ScreenWidth = TempOptions.ScreenWidth;
										Options.ScreenHeight = TempOptions.ScreenHeight;
										if (shared) {
											Options.ShellWidth = Options.ScreenWidth;
											Options.ShellHeight = Options.ScreenHeight;
										}
									}
									// The trial dialog painted into the game surface. Once it
									// closes, repaint the entire page even on cancel or timeout.
									if (Edition::IsRA2()) {
										EnumChildWindows(window, Discard_Control_Background, 0);
										Title_Screen_Restore(true);
									}
								}
							}
						}
						break;
				}
				break;
			case WM_DESTROY:
				if (_video_modes != NULL) {
					delete [] _video_modes;
					_video_modes = NULL;
				}
				break;
			case WM_HSCROLL:
				if (LOWORD(wparam) == SB_THUMBTRACK) {
					int index = HIWORD(wparam);
					char const * name;
					HWND handle = NULL;
					if ((HWND)lparam == GetDlgItem(window, IDC_DETAIL_LEVEL_SLIDER)) {
						int detail = index;
						if (index) detail = 2;
						name = Main_Options_Detail_Level_Labels[detail];
						handle = GetDlgItem(window, IDC_DETAIL_LEVEL_LABEL);
					} else if ((HWND)lparam == GetDlgItem(window, IDC_DIFFICULTY_SLIDER)) {
						name = Main_Options_Difficulty_Labels[index];
						handle = GetDlgItem(window, IDC_DIFFICULTY_LABEL);
					} else if ((HWND)lparam == GetDlgItem(window, IDC_SCROLL_SPEED_SLIDER)) {
						name = Main_Options_Scroll_Speed_Labels[index];
						handle = GetDlgItem(window, IDC_SCROLL_SPEED_LABEL);
					} else if ((HWND)lparam == GetDlgItem(window, IDC_MUSIC_VOLUME)) {
						if (_initialized) Options.Set_Score_Volume(SendMessage((HWND)lparam, TBM_GETPOS, 0, 0) * 0.1, true);
					} else if ((HWND)lparam == GetDlgItem(window, IDC_SOUND_VOLUME)) {
						if (_initialized) Options.Set_Sound_Volume(SendMessage((HWND)lparam, TBM_GETPOS, 0, 0) * 0.1, true);
					} else if ((HWND)lparam == GetDlgItem(window, IDC_VOICE_VOLUME)) {
						if (_initialized) Options.Set_Voice_Volume(SendMessage((HWND)lparam, TBM_GETPOS, 0, 0) * 0.1, true);
					}
					if (handle) {
						wchar_t const * text = StringTable::LoadString(name, NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x229);
						SendMessage(handle, OD_SETTEXTW, 0, (LPARAM)text);
					}
				}
				break;
			case OD_SUBCLASSED: {
				_initialized = false;
				HWND handle = GetDlgItem(window, IDC_DETAIL_LEVEL_SLIDER);
				if (handle) {
					SendMessage(handle, OD_TRACKNUMBERS, 0, 0);
					Slider_SetRange(handle, 0, 1);
					Slider_SetPos(handle, Options.DetailLevel != 0);
				}
				HWND list = GetDlgItem(window, IDC_OPTMAIN_RESOLUTION);
				int initial_mode = Populate_Display_Modes(list, _video_modes, true, TempOptions.ScreenWidth, TempOptions.ScreenHeight);
				ComboBox_SetCurSel(list, initial_mode);
				_current_mode = initial_mode;
				handle = GetDlgItem(window, IDC_DIFFICULTY_SLIDER);
				if (handle) {
					SendMessage(handle, OD_TRACKNUMBERS, 0, 0);
					Slider_SetRange(handle, 0, OptionsClass::MAX_DIFFICULTY_SETTING - 1);
					Slider_SetPos(handle, Options.Difficulty);
				}
				handle = GetDlgItem(window, IDC_TARGET_LINES);
				if (handle) Button_SetCheck(handle, Options.ActionLines != false);
				handle = GetDlgItem(window, IDC_SHOW_HIDDEN);
				if (handle) Button_SetCheck(handle, Options.ShowHidden != false);
				handle = GetDlgItem(window, IDC_TOOLTIPS);
				if (handle) Button_SetCheck(handle, Options.ToolTips != false);
				handle = GetDlgItem(window, IDC_SCROLL_SPEED_SLIDER);
				if (handle) {
					SendMessage(handle, OD_TRACKNUMBERS, 0, 0);
					Slider_SetRange(handle, 0, OptionsClass::MAX_SCROLL_SETTING - 1);
					Slider_SetPos(handle, (OptionsClass::MAX_SCROLL_SETTING - 1) - Options.ScrollRate);
				}
				int available = AudioDeviceAvailable();
				handle = GetDlgItem(window, IDC_MUSIC_VOLUME);
				if (handle) {
					SendMessage(handle, OD_TRACKSILENT, 0, 0);
					Slider_SetRange(handle, 0, 10);
					Slider_SetPos(handle, (int)(Options.ScoreVolume * 10.0 + 0.5));
					EnableWindow(handle, available);
				}
				handle = GetDlgItem(window, IDC_SOUND_VOLUME);
				if (handle) {
					SendMessage(handle, OD_TRACKSILENT, 0, 0);
					Slider_SetRange(handle, 0, 10);
					Slider_SetPos(handle, (int)(Options.SoundVolume * 10.0 + 0.5));
					EnableWindow(handle, available);
				}
				handle = GetDlgItem(window, IDC_VOICE_VOLUME);
				if (handle) {
					SendMessage(handle, OD_TRACKSILENT, 0, 0);
					Slider_SetRange(handle, 0, 10);
					Slider_SetPos(handle, (int)(Options.VoiceVolume * 10.0 + 0.5));
					EnableWindow(handle, available);
				}
				_initialized = true;
				break;
			}
		}
		return FALSE;
	}
	return rc;
}


#include "ccini.h"
#include "rawfile.h"
#include "firewall.h"

extern CCINIClass ConfigINI;

bool __fastcall Focus_Next_Tab_Item(HWND window, bool previous);

// FUNCTION: GAMEMD 0x00560480
BOOL CALLBACK IPX_Options_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	static int _current_ipx = -1;

	HWND handle;
	int i;
	int *result;
	char socket_string[16];
	char addr_string[32]{};

	int rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);

	if (rc == 0) {
		result = (int *)GetWindowLong(window, DWL_USER);

		switch (message) {
			case OD_SUBCLASSED: {
				char addr_str[64];
				HWND combobox = GetDlgItem(window, IDC_IPX_NETCARD);

				for (i = 0; i < 20; i++) {
					if (!IPXInterfaceClass::Get_Network_Card_Address_As_String(i, addr_str, sizeof(addr_str))) break;
					SendMessage(combobox, OD_COMBOADDSTRING, 0, (LPARAM)addr_str);
				}

				if (SendMessage(combobox, CB_GETCOUNT, 0, 0) == 0) {
					SendMessage(combobox, OD_COMBOADDSTRINGW, 0, (LPARAM)StringTable::LoadString("TXT_NO_BOUND_NET_CARD", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x37E));
				}
				int netcard = Options.NetCard;
				if (netcard < 0 || netcard >= SendMessage(combobox, CB_GETCOUNT, 0, 0)) {
					netcard = 0;
				}
				SendMessage(combobox, CB_SETCURSEL, netcard, 0);
				SendMessage(window, OD_REFRESH_IPX, 0, 0);

				_current_ipx = -1;
				handle = GetDlgItem(window, IDC_IPX_SOCKET);
				if (Options.Socket != 0xFFFF) {
					sprintf(socket_string, "%d", Options.Socket);
					SendMessage(handle, OD_SETTEXT, 0, (LPARAM)socket_string);
				}
				SendMessage(handle, EM_LIMITTEXT, 5, 0);
				handle = GetDlgItem(window, IDC_IPX_DESTNET);
				if (strlen(Options.DestNet)) {
					SendMessage(handle, OD_SETTEXT, 0, (LPARAM)Options.DestNet);
				}
				SendMessage(handle, EM_LIMITTEXT, 15, 0);
				if (Session.SendDelay) {
					SendDlgItemMessage(window, IDC_IPX_FIREWALL, BM_SETCHECK, BST_CHECKED, 0);
				} else {
					SendDlgItemMessage(window, IDC_IPX_FIREWALL, BM_SETCHECK, BST_UNCHECKED, 0);
				}
				handle = GetDlgItem(window, IDC_IPX_PORT);
				if (handle != (HWND)-1 && Session.PortNumberOverride) {
					sprintf(socket_string, "%d", Session.PortNumberOverride);
					SendMessage(handle, OD_SETTEXT, 0, (LPARAM)socket_string);
				}
				return(0);
			}

			case OD_TABPRESSED:
				Focus_Next_Tab_Item((HWND)lparam, wparam != 0);
				return(0);

			case WM_COMMAND: {
				switch (LOWORD(wparam)) {
					case IDOK: {
						handle = GetDlgItem(window, IDC_IPX_SOCKET);
						SendMessage(handle, OD_GETTEXT, sizeof(socket_string), (LPARAM)socket_string);
						int socket = 0xffff;
						if (*socket_string && !lan::Parse_Socket(socket_string, socket)) {
							WWMessageBox().Process(StringTable::LoadString("TXT_INVALID_SOCKET", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x3D7), StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x3D7), NULL, NULL);
							return(0);
						}
						handle = GetDlgItem(window, IDC_IPX_DESTNET);
						SendMessage(handle, OD_GETTEXT, sizeof(addr_string), (LPARAM)addr_string);
						handle = GetDlgItem(window, IDC_IPX_NETCARD);
						const int card = SendMessage(handle, CB_GETCURSEL, 0, 0);
						if (!IPXInterfaceClass::Validate_Destination(card, addr_string)) {
							WWMessageBox().Process(StringTable::LoadString("TXT_DESTNET_ADDR_ERROR", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x3F9), StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x3F9), NULL, NULL);
							return(0);
						}
						Options.NetCard = card;
						Options.Socket = (unsigned short)socket;
						strcpy_s(Options.DestNet, addr_string);

						handle = GetDlgItem(window, IDC_IPX_PORT);
						char port_string[32];
						memset(port_string, 0, sizeof(port_string));
						SendMessage(handle, OD_GETTEXT, 8, (LPARAM)port_string);
						char port_copy[32];
						strncpy(port_copy, port_string, sizeof(port_string));
						int port = atoi(port_copy);
						if (port > 0xFFFF) {
							WWMessageBox().Process(StringTable::LoadString("TXT_PORT_NUMBER_ERROR", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x422), StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x422), NULL, NULL);
							return(0);
						}

						if (SendDlgItemMessage(window, IDC_IPX_FIREWALL, BM_GETCHECK, 0, 0) == BST_CHECKED) {
							if (!Session.SendDelay) {
								WWMessageBox().Process(StringTable::LoadString("TXT_FIREWALL_SETTINGS_WARNING1", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x42B), StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x42B), NULL, NULL);
							}
							Session.SendDelay = true;
						} else {
							Session.SendDelay = false;
						}

						if (port > 0 && Session.PortNumberOverride == 0) {
							WWMessageBox().Process(StringTable::LoadString("TXT_FIREWALL_SETTINGS_WARNING2", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x436), StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x436), NULL, NULL);
						}
						Session.PortNumberOverride = port;
						FirewallHelper.Clear();

						RawFileClass file(Edition::ConfigFile());
						ConfigINI.Put_Bool("MultiPlayer", "SendDelay", Session.SendDelay);
						ConfigINI.Put_Int("MultiPlayer", "PortNumberOverride", Session.PortNumberOverride, 0);
						ConfigINI.Save(file, false);
						break;
					}

					case IDCANCEL:
						break;

					case IDC_IPX_NETCARD:
						handle = GetDlgItem(window, IDC_IPX_NETCARD);
						_current_ipx = SendMessage(handle, CB_GETCURSEL, 0, 0);
						return(0);

					default:
						return(0);
				}
				*result = 2;
			}
		}
		rc = 0;
	}

	return(rc);
}

#include "filesystem.h"

extern const int SidebarWidth;
Rect Get_Title_Screen_Area(void);
void Relayout_Interface_Art(int width, int height);
HWND WS_Next_Lower_Dialog(HWND window);

namespace OwnerDraw {
	void __fastcall UpdateControlPosition(HWND dialog, LPARAM lparam);
}

// FUNCTION: GAMEMD 0x00560BF0
bool Change_Display_Mode(int width, int height)
{
	DebugString("About to set video mode\n");

	Point2D oldsize(VideoModeWidth, VideoModeHeight);

	if (!Display::ValidCanvas(width, height)) return false;
	Hide_Mouse();
	Wait_Blit();

	// Keep the old display and cursor alive until every replacement is ready.
	if (!Set_Video_Mode(MainWindow, width, height, 32)) {
		Show_Mouse();
		return false;
	}
	DSurface *screen = DSurface::Create_Primary();
	const Rect previous = VisibleRect;
	VisibleRect = Rect(0, 0, width, height);
	Rect temp = Get_Title_Screen_Area();
	const Rect battlefield(0, 0, temp.Width, height);
	if (!screen || !Allocate_Surfaces(VisibleRect, battlefield, battlefield, Rect(0, 0, SidebarWidth, height), false)) {
		delete screen;
		VisibleRect = previous;
		Set_Video_Mode(MainWindow, oldsize.X, oldsize.Y, 32);
		Show_Mouse();
		return false;
	}

	Surface *old_screen = VisibleSurface;
	VisibleSurface = screen;
	LogicalSurface = HiddenSurface;
	if (MouseCursor) static_cast<WWMouseClass *>(MouseCursor)->Set_Surface(screen);
	delete old_screen;
	if (WindowedMode) Display::SizeWindow(MainWindow, width, height);

	Map.Set_View_Dimensions(temp);
	Relayout_Interface_Art(VideoModeWidth, VideoModeHeight);
	Map.Init_IO();
	Map.Activate(1);
	Map.Reposition_Sidebar();
	Map.Flag_To_Redraw(GS_REDRAW_ALL);

	HWND dialog = WS_Top_Window();
	while (dialog != NULL) {
		On_WM_NCDESTROY(dialog);
		OwnerDraw::UpdateControlPosition(dialog, (LPARAM)&oldsize);
		dialog = WS_Next_Lower_Dialog(dialog);
	}

	Show_Mouse();

	DebugString("Mode change complete.\n");

	return(true);
}

BOOL CALLBACK Confirm_Mode_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
void __fastcall Darken_Surface(Surface * surface, bool update);

// FUNCTION: GAMEMD 0x00561180
bool Test_Display_Mode_Dialog(int width, int height)
{
	int rc = -1;

	const Point2D previous(VideoModeWidth, VideoModeHeight);
	DebugString("Testing display mode @ %dx%d\n", width, height);
	Hide_Mouse();
	HiddenSurface->Fill(TBLACK);
	Update_Visible_Surface();

	if (!Change_Display_Mode(width, height)) {
		Show_Mouse();
		return(false);
	}

	HiddenSurface->Fill(TBLACK);
	Update_Visible_Surface();
	Show_Mouse();
	Darken_Surface(NULL, true);

	HWND dialog = OwnerDraw::Begin_Dialog(IDD_OPT_CONFIRM_MODE, (DLGPROC)Confirm_Mode_Dialog_Proc, 0);
	if (dialog) {
		SetWindowLong(dialog, DWL_USER, (LONG)&rc);
		OwnerDraw::Display_Dialog(dialog);

		CDTimerClass<SystemTimerClass> timer = 10 * TIMER_SECOND;
		while (rc < 0) {
			if (OwnerDraw::Dialog_Message_Handler() == true) {
				break;
			}
			Title_Screen_Restore();
			if (timer <= 0) {
				PostMessage(dialog, WM_COMMAND, IDC_TRY_MODE_CANCEL, 0);
				timer = 5 * TIMER_SECOND;
			}
		}

		OwnerDraw::End_Dialog(dialog);
	}
	if (rc != IDOK) {
		DebugString("Resetting display mode @ %dx%d\n", previous.X, previous.Y);
		Change_Display_Mode(previous.X, previous.Y);
		LogicalSurface = HiddenSurface;
		return false;
	}

	DebugString("Keeping display mode @ %dx%d\n", width, height);
	LogicalSurface = HiddenSurface;
	return(true);
}

// FUNCTION: GAMEMD 0x00561350
BOOL CALLBACK Confirm_Mode_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	int rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);
	if (rc == 0) {
		int * result = (int *)GetWindowLong(window, DWL_USER);
		switch (message) {
			case WM_COMMAND:
				switch (LOWORD(wparam)) {
					case IDC_TRY_MODE_OK:
						*result = IDOK;
						break;

					case IDC_TRY_MODE_CANCEL:
						*result = IDCANCEL;
						return(FALSE);
				}
				break;

			case OD_SUBCLASSED: {
				wchar_t const * text = StringTable::LoadString("GUI:ConfirmModeChange", NULL, "D:\\ra2mdpost\\MainOpt.cpp", 0x5DD);
				HWND item = GetDlgItem(window, IDC_CONFIRM_MODE_TEXT);
				SendMessage(item, OD_SETTEXTW, 0, (LPARAM)text);
				return(FALSE);
			}
		}
		return(FALSE);
	}
	return(rc);
}


// FUNCTION: GAMEMD 0x00561400
BOOL CALLBACK Display_Options_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{

	static int * _modes = NULL;
	static int _current_mode = -1;
	static int _previous_mode = -1;
	static bool _initialized = true;

	int rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);
	if (rc != 0) {
		return(rc);
	}

	int * result = (int *)GetWindowLong(window, DWL_USER);
	switch (message) {
		case WM_COMMAND:
			switch (LOWORD(wparam)) {
				case IDC_DISPLAY_RESLIST: {
					HWND list = GetDlgItem(window, IDC_DISPLAY_RESLIST);
					_current_mode = ListBox_GetCurSel(list);
				}
				break;

				case IDOK:
				case IDC_DISPLAY_OK: {
					if (_previous_mode != _current_mode) {
						Center_Window_Within_Window(window, MainWindow);
						HWND list = GetDlgItem(window, IDC_DISPLAY_RESLIST);
						if (list) {
							int index = ListBox_GetItemData(list, _current_mode);
							if (index < 0 || !_modes) break;
							int * modes = &_modes[2 * index];
							TempOptions.ScreenWidth = modes[0];
							TempOptions.ScreenHeight = modes[1];
						}
					}
					HWND button = GetDlgItem(window, IDC_STRETCH_MOVIES);
					if (button) {
						Options.StretchMovies = Button_GetCheck(button) == BST_CHECKED;
					}
					delete [] _modes;
					_modes = NULL;
					*result = IDOK;
				}
				break;

				case IDC_BACK:
					delete [] _modes;
					_modes = NULL;
					*result = IDCANCEL;
					break;
			}
			break;

		case OD_SUBCLASSED: {
			HWND list = GetDlgItem(window, IDC_DISPLAY_RESLIST);
			int initial_mode = Populate_Display_Modes(list, _modes, false, TempOptions.ScreenWidth, TempOptions.ScreenHeight);
			ListBox_SetCurSel(list, initial_mode);
			_initialized = true;
			_current_mode = initial_mode;
			_previous_mode = initial_mode;

			HWND button = GetDlgItem(window, IDC_STRETCH_MOVIES);
			if (button) {
				bool stretch = Options.StretchMovies == true && DSurface::AllowStretchBlits == true;
				Button_SetCheck(button, stretch != false);
				EnableWindow(button, (BOOL)DSurface::AllowStretchBlits);
			}
		}
		break;

	}
	return(0);
}
