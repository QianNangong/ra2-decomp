// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "game_edition.h"
#ifdef RA2_GAME_TESTS
#include "../tests/game_driver.h"
#include "dbgprint.h"
#endif
#include "skirmish.h"
#include "_rules.h"
#include "globals.h"
#include "houstype.h"
#include "init.h"
#include "multiplayer.h"
#include "msgbox.h"
#include "netshare.h"
#include "tiprequest.h"
#include "rules.h"
#include "session.h"
#include "windlg.h"

#include <math.h>
#include <windows.h>
#include <commctrl.h>
#undef LoadString
#include <stddef.h>
#include "stringtable.h"
#include "geometry.h"
#include "resources/resource_ids.h"
#include "wolopt.h"
#include "skirslot.hh"

// Computer player strengths, as stored in the player combo boxes.
#define SKIRMISH_AI_NONE	-1
#define SKIRMISH_AI_HARD	0
#define SKIRMISH_AI_NORMAL	1
#define SKIRMISH_AI_EASY	2

void __fastcall WideToCharString(char * dest, wchar_t const * src, int count);

// SYNTHETIC: GAMEMD 0x006AC950 SYMBOL
// _$E18

// SYNTHETIC: GAMEMD 0x006AC970 SYMBOL
// _$E22
// SYNTHETIC: GAMEMD 0x006AC9A0 SYMBOL
// _$E25
// SYNTHETIC: GAMEMD 0x006AC9C0 SYMBOL
// _$E28
// SYNTHETIC: GAMEMD 0x006AC9E0 SYMBOL
// _$E31
// SYNTHETIC: GAMEMD 0x006ACA00 SYMBOL
// _$E34
// SYNTHETIC: GAMEMD 0x006ACA20 SYMBOL
// _$E37
// SYNTHETIC: GAMEMD 0x006ACA40 SYMBOL
// _$E40
// SYNTHETIC: GAMEMD 0x006ACA80 SYMBOL
// _$E43
// SYNTHETIC: GAMEMD 0x006ACAB0 SYMBOL
// _$E46
// SYNTHETIC: GAMEMD 0x006ACAE0 SYMBOL
// _$E49
// SYNTHETIC: GAMEMD 0x006ACB10 SYMBOL
// _$E52
// SYNTHETIC: GAMEMD 0x006ACB20 SYMBOL
// _$E55

HWND SkirmishDialog;

int __fastcall Player_Control_ID(int index);
int __fastcall Player_Side_Combo_ID(int index);
int __fastcall Player_Color_Combo_ID(int index);
int __fastcall Player_Start_Combo_ID(int index);
int __fastcall Player_Team_Combo_ID(int index);
void __fastcall Select_Side_Combo(HWND dialog, int id, int value);
void __fastcall Select_Color_Combo(HWND dialog, int id, int wanted);
void __fastcall Select_Start_Combo(HWND dialog, int id, int value);
void __fastcall Select_Team_Combo(HWND dialog, int id, int value);
void __fastcall Skirmish_Show_Players(HWND dialog, int first, int count);
void __fastcall Skirmish_Hide_Players(HWND dialog, int first);

// SYNTHETIC: GAMEMD 0x006ACB40 SYMBOL
// _$E58

// FUNCTION: GAMEMD 0x006ACB60
int __fastcall AI_Combo_ID(int slot)
{
	if (slot == 0) return IDC_SKIRMISH_AI1;
	if (slot == 1) return IDC_SKIRMISH_AI2;
	if (slot == 2) return IDC_SKIRMISH_AI3;
	if (slot == 3) return IDC_SKIRMISH_AI4;
	if (slot == 4) return IDC_SKIRMISH_AI5;
	if (slot == 5) return IDC_SKIRMISH_AI6;
	if (slot == 6) return IDC_SKIRMISH_AI7;
	return -1;
}

// FUNCTION: GAMEMD 0x006ACBC0
int __fastcall AI_Combo_Index(int id)
{
	if (id == IDC_SKIRMISH_AI1) return 0;
	if (id == IDC_SKIRMISH_AI2) return 1;
	if (id == IDC_SKIRMISH_AI3) return 2;
	if (id == IDC_SKIRMISH_AI4) return 3;
	if (id == IDC_SKIRMISH_AI5) return 4;
	if (id == IDC_SKIRMISH_AI6) return 5;
	if (id == IDC_SKIRMISH_AI7) return 6;
	return -1;
}

// FUNCTION: GAMEMD 0x006ACC20
wchar_t const * __fastcall AI_Difficulty_Name(int level)
{
	if (level == SKIRMISH_AI_NONE) return StringTable::LoadString("STT:PlayerNone", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x87);
	if (level == SKIRMISH_AI_EASY) return StringTable::LoadString("STT:PlayerDumbAI", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x89);
	if (level == SKIRMISH_AI_NORMAL) return StringTable::LoadString("STT:PlayerSmartAI", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x8b);
	if (level == SKIRMISH_AI_HARD) return StringTable::LoadString("STT:PlayerGeniusAI", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x8d);
	return NULL;
}

// FUNCTION: GAMEMD 0x006ACCA0
bool __fastcall Skirmish_Has_Computer_After(int first)
{
	HWND dialog = SkirmishDialog;
	int i = first;
	if (i < MAX_PLAYERS) {
		do {
			int id = AI_Combo_ID(i - 1);
			int sel = SendDlgItemMessage(dialog, id, CB_GETCURSEL, 0, 0);
			int data = SendDlgItemMessage(dialog, id, CB_GETITEMDATA, sel, 0);
			if (data == SKIRMISH_AI_HARD || data == SKIRMISH_AI_NORMAL || data == SKIRMISH_AI_EASY) {
				return true;
			}
			i++;
		} while (i < MAX_PLAYERS);
	}
	return false;
}

// FUNCTION: GAMEMD 0x006ACD60
void __fastcall Skirmish_Enable_Team_Combos(HWND dialog)
{
	if (Edition::IsRA2()) return;
	if (dialog == NULL) {
		dialog = WS_Find_Dialog(IDD_SKIRMISH_GAME);
	}
	bool flag = false;
	if (Session.MPGameMode != NULL) {
		flag = Session.MPGameMode->AlliesAllowed;
	}
	HWND item = GetDlgItem(dialog, IDC_TEAM1);
	if (item != NULL) {
		if (flag) {
			EnableWindow(item, TRUE);
		} else {
			EnableWindow(item, FALSE);
		}
		for (int i = 1; i < MAX_PLAYERS; i++) {
			int id = AI_Combo_ID(i - 1);
			int sel = SendDlgItemMessage(dialog, id, CB_GETCURSEL, 0, 0);
			int data = SendDlgItemMessage(dialog, id, CB_GETITEMDATA, sel, 0);
			int team = Player_Team_Combo_ID(i);
			if (team >= 0) {
				HWND teamItem = GetDlgItem(dialog, team);
				if (teamItem != NULL) {
					if (data == CB_ERR) {
						EnableWindow(teamItem, FALSE);
					} else if (!flag) {
						EnableWindow(teamItem, FALSE);
					} else {
						EnableWindow(teamItem, TRUE);
					}
				}
			}
		}
	}
}

// FUNCTION: GAMEMD 0x006ACE80
void __fastcall Skirmish_Reset_Team_Combos(HWND dialog, int first)
{
	if (Edition::IsRA2()) return;
	if (dialog != NULL && Session.MPGameMode != NULL) {
		int begin = 1;
		int end = MAX_PLAYERS;
		if (first > 0 && first < end) {
			begin = first;
			end = first + 1;
		}
		for (int i = begin; i < end; i++) {
			int team = Player_Team_Combo_ID(i);
			if (Session.MPGameMode != NULL && Session.MPGameMode->AlliesAllowed) {
				Select_Team_Combo(dialog, team, 3);
			} else {
				Select_Team_Combo(dialog, team, LOBBY_RANDOM);
			}
		}
	}
}

#include "goptions.h"
#include "msgbox.h"
#include "scenario.h"
#include "ownrdraw.h"

#include <stdio.h>


MultiplayerGameMode * First_Game_Mode(void);
void __fastcall Skirmish_Update_Player(HWND dialog, int id);
void __fastcall Skirmish_Update_Player_Count(HWND dialog, int from, int to);
int __fastcall Side_Combo_Player(int id);
void __fastcall Show_Player_Flag(HWND dialog, int slot);
void __fastcall Color_Combo_Changed(HWND dialog, int id);
void __fastcall Start_Combo_Changed(HWND dialog, int id);
int __fastcall Side_Combo_Data(HWND dialog, int id, int selection);
int __fastcall Color_Combo_Data(HWND dialog, int id, int index);
int __fastcall Start_Combo_Data(HWND dialog, int id, int index);
int __fastcall Team_Combo_Data(HWND dialog, int id, int index);
void __fastcall Set_Start_Entry_Count(int count);
void __fastcall Fill_Start_Combos(HWND dialog);
void __fastcall Fill_Team_Combos(HWND dialog);
void __fastcall Set_Game_Mode_Item_Text(HWND dialog, MultiplayerGameMode * mode);
void __fastcall Set_Skirmish_Dialog_Text(HWND dialog);
bool Play_Dialog_Move_Out(HWND dialog);

inline int Skirmish_Spot_Limit(int count)
{
	if (Session.MPGameMode->IsCooperative() && Scen->NumCoopHumanStartSpots <= count) {
		return(Scen->NumCoopHumanStartSpots);
	}
	return(count);
}

void Read_Skirmish_Sliders(HWND window)
{
	if (HWND speed = GetDlgItem(window, IDC_GAME_SPEED_SLIDER)) {
		Session.Options.GameSpeed = OptionsClass::MAX_SPEED_SETTING - 1 - SendMessage(speed, TBM_GETPOS, 0, 0);
		Options.GameSpeed = Session.Options.GameSpeed;
	}
	if (HWND credits = GetDlgItem(window, IDC_SKIRMISH_CREDITS)) {
		Session.Options.Credits = SendMessage(credits, TBM_GETPOS, 0, 0);
	}
	if (HWND units = GetDlgItem(window, IDC_SKIRMISH_UNITCOUNT)) {
		Session.Options.UnitCount = SendMessage(units, TBM_GETPOS, 0, 0);
	}
	Session.Skirmish.GameSpeed = Session.Options.GameSpeed;
	Session.Skirmish.Credits = Session.Options.Credits;
	Session.Skirmish.UnitCount = Session.Options.UnitCount;
}

// FUNCTION: GAMEMD 0x006ACEE0
void __fastcall Skirmish_On_WM_COMMAND(HWND window, int id, LPARAM lparam, int code)
{
	int * rc = (int *)GetWindowLong(window, DWL_USER);
	wchar_t buffer[256];
	wchar_t name[MPLAYER_NAME_MAX];
	HWND handle;
	int i;

	switch (id) {
		case IDC_SKIRMISH_AI1: case IDC_SKIRMISH_AI2: case IDC_SKIRMISH_AI3: case IDC_SKIRMISH_AI4: case IDC_SKIRMISH_AI5: case IDC_SKIRMISH_AI6: case IDC_SKIRMISH_AI7:
			Skirmish_Update_Player(window, id);
			Skirmish_Enable_Team_Combos(NULL);
			break;

		case IDC_START_GAME:
		case IDC_CANCEL: {
			if (code != BN_CLICKED) {
				break;
			}
			if (id == IDC_START_GAME) {
				EnableWindow(GetDlgItem(window, IDC_START_GAME), FALSE);
			}
			int waypoints = RandomMapWaypointCount(Session.Options.ScenarioIndex);
			int computers = 0;
			for (i = 0; i < MAX_PLAYERS - 1; i++) {
				int combo = AI_Combo_ID(i);
				int sel = SendDlgItemMessage(window, combo, CB_GETCURSEL, 0, 0);
				int data = SendDlgItemMessage(window, combo, CB_GETITEMDATA, sel, 0);
				if (data == SKIRMISH_AI_HARD || data == SKIRMISH_AI_NORMAL || data == SKIRMISH_AI_EASY) {
					computers++;
				}
			}
			int players = computers + 1;
			Session.Options.AIPlayers = computers;

			if (id == IDC_START_GAME) {
				if (waypoints < players) {
					swprintf(buffer, StringTable::LoadString("TXT_SCENARIO_TOO_SMALL", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x437), waypoints);
					WWMessageBox().Process(buffer, StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x438), NULL, NULL);
					EnableWindow(GetDlgItem(window, IDC_START_GAME), TRUE);
					return;
				}
				if (players <= 1) {
					swprintf(buffer, StringTable::LoadString("TXT_NEED_AT_LEAST_TWO_PLAYERS", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x43f), waypoints);
					WWMessageBox().Process(buffer, StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x440), NULL, NULL);
					EnableWindow(GetDlgItem(window, IDC_START_GAME), TRUE);
					return;
				}
				if (!Edition::IsRA2() && Team_Combo_Data(window, IDC_TEAM1, -1) >= 0) {
					bool allied = false;
					for (i = 0; i < MAX_PLAYERS - 1; i++) {
						int combo = AI_Combo_ID(i);
						int sel = SendDlgItemMessage(window, combo, CB_GETCURSEL, 0, 0);
						int data = SendDlgItemMessage(window, combo, CB_GETITEMDATA, sel, 0);
						if (data == SKIRMISH_AI_HARD || data == SKIRMISH_AI_NORMAL || data == SKIRMISH_AI_EASY) {
							int team = Team_Combo_Data(window, Player_Team_Combo_ID(i + 1), -1);
							if (Team_Combo_Data(window, IDC_TEAM1, -1) != team) {
								allied = true;
								break;
							}
						}
					}
					if (!allied) {
						swprintf(buffer, StringTable::LoadString("TXT_CANNOT_ALLY", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x457), waypoints);
						WWMessageBox().Process(buffer, StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x458), NULL, NULL);
						EnableWindow(GetDlgItem(window, IDC_START_GAME), TRUE);
						return;
					}
				}
			}
			MultiplayerGameMode * mode = Session.MPGameMode;
			WideWstring message;
			if (!mode->CheckStartConditions(&message)) {
				if (id == IDC_START_GAME) {
					WWMessageBox().Process(message.get(), StringTable::LoadString("TXT_OK", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x469), NULL, NULL);
					EnableWindow(GetDlgItem(window, IDC_START_GAME), TRUE);
					return;
				}
				First_Game_Mode();
			}

			Session.Skirmish.MPGameMode = Session.Options.MPModeIndex;
			Session.Skirmish.ScenIndex = Session.Options.ScenarioIndex;
			if (Session.Skirmish.ScenIndex >= Session.Scenarios.Count()) {
				Session.Skirmish.ScenIndex = 0;
			}

			handle = GetDlgItem(window, IDC_PLAYER_NAME);
			SendMessage(handle, OD_GETTEXTW, ARRAY_SIZE(name), (LPARAM)name);
			::WideToCharString(Session.Handle, name, -1);
			int side = Side_Combo_Data(window, IDC_SIDE1, -1);
			Session.Set_Side(side, true);

			for (i = 0; i < MAX_PLAYERS - 1; i++) {
				int slot = i + 1;
				int combo = AI_Combo_ID(i);
				int country = Player_Side_Combo_ID(slot);
				int color = Player_Color_Combo_ID(slot);
				int start = Player_Start_Combo_ID(slot);
				int team = Player_Team_Combo_ID(slot);
				int sel = SendDlgItemMessage(window, combo, CB_GETCURSEL, 0, 0);
				int data = SendDlgItemMessage(window, combo, CB_GETITEMDATA, sel, 0);
				if (data == SKIRMISH_AI_HARD || data == SKIRMISH_AI_NORMAL || data == SKIRMISH_AI_EASY) {
					sel = SendDlgItemMessage(window, combo, CB_GETCURSEL, 0, 0);
					Session.Options.AISlots.Difficulties[slot] = SendDlgItemMessage(window, combo, CB_GETITEMDATA, sel, 0);
					Session.Options.AISlots.Countries[slot] = Side_Combo_Data(window, country, -1);
					Session.Options.AISlots.Colors[slot] = Color_Combo_Data(window, color, -1);
					Session.Options.AISlots.Starts[slot] = Start_Combo_Data(window, start, -1);
					Session.Options.AISlots.Allies[slot] = Team_Combo_Data(window, team, -1);
				}
			}

			for (i = 1; i < ARRAY_SIZE(Session.Skirmish.SlotData); i++) {
				int combo = AI_Combo_ID(i - 1);
				int country = Player_Side_Combo_ID(i);
				int color = Player_Color_Combo_ID(i);
				int sel = SendDlgItemMessage(window, combo, CB_GETCURSEL, 0, 0);
				int data = SendDlgItemMessage(window, combo, CB_GETITEMDATA, sel, 0);
				int side = Side_Combo_Data(window, country, -1);
				int colour = Color_Combo_Data(window, color, -1);
				int type;
				if (data == SKIRMISH_AI_NONE) {
					type = SKIRMISH_SLOT_EMPTY;
				} else if (data == SKIRMISH_AI_HARD) {
					type = SKIRMISH_SLOT_HARD_AI;
				} else if (data == SKIRMISH_AI_NORMAL) {
					type = SKIRMISH_SLOT_NORMAL_AI;
				} else if (data == SKIRMISH_AI_EASY) {
					type = SKIRMISH_SLOT_EASY_AI;
				} else {
					type = 0;
				}
				Session.Skirmish.SlotData[i][0] = type;
				Session.Skirmish.SlotData[i][1] = side;
				Session.Skirmish.SlotData[i][2] = colour;
			}

			int color = Color_Combo_Data(window, IDC_COLOR1, -1);
			int start = Start_Combo_Data(window, IDC_START1, -1);
			int team = Team_Combo_Data(window, IDC_TEAM1, -1);
			Session.Set_Color(color, true);
			Session.Start = start;
			Session.Team = team;

			NodeNameType * who = new NodeNameType;
			if (who) {
				// Skirmish skips the network lobby's slot setup. A stale
				// observer flag would suppress the player's entire army.
				who->Slot = {};
				wcscpy(who->Name, Narrow_To_Wide(Session.Handle));
				who->Slot.Country = Session.House;
				who->Slot.ColorIdx = Session.PrefColor;
				who->Slot.Start = Session.Start;
				who->Slot.Team = Session.Team;
				who->Slot.Time = -1;
				Session.Players.Add(who);
			}
			Session.Assign_Random_Choices();

			Read_Skirmish_Sliders(window);

			handle = GetDlgItem(window, IDC_SHORT_GAME);
			if (handle) Session.Options.ShortGame = SendMessage(handle, BM_GETCHECK, 0, 0) == BST_CHECKED;
			handle = GetDlgItem(window, IDC_SUPER_WEAPONS);
			if (handle) Session.Options.SWAllowed = SendMessage(handle, BM_GETCHECK, 0, 0) == BST_CHECKED;
			handle = GetDlgItem(window, IDC_BUILD_OFF_ALLY);
			if (handle) Session.Options.BuildOffAlly = SendMessage(handle, BM_GETCHECK, 0, 0) == BST_CHECKED;
			handle = GetDlgItem(window, IDC_MCV_REPACKS);
			if (handle) Session.Options.MCVRedeploy = SendMessage(handle, BM_GETCHECK, 0, 0) == BST_CHECKED;
			handle = GetDlgItem(window, IDC_CRATES_APPEAR);
			if (handle) Session.Options.Goodies = SendMessage(handle, BM_GETCHECK, 0, 0) == BST_CHECKED;
			Session.Skirmish.ShortGame = Session.Options.ShortGame;
			Session.Skirmish.SuperWeaponsAllowed = Session.Options.SWAllowed;
			Session.Skirmish.BuildOffAlly = Session.Options.BuildOffAlly;
			Session.Skirmish.MCVRepacks = Session.Options.MCVRedeploy;
			Session.Skirmish.CratesAppear = Session.Options.Goodies;
			Session.Options.FogOfWar = false;
			Session.Options.BridgeDestruction = true;
			Session.Options.HarvTruce = false;
			Session.Options.CrapEngineers = false;

			if (MultiplayerMapPreview) {
				delete MultiplayerMapPreview;
				MultiplayerMapPreview = NULL;
			}
			*rc = id;
			break;
		}

		case IDC_MULTIMAP: {
			int old_scen = Session.Options.ScenarioIndex;
			int old_mode = Session.Options.MPModeIndex;
			Play_Dialog_Move_Out(window);
			ShowWindow(window, SW_HIDE);
			if (Scenario_Dialog(MainWindow) == IDCANCEL) {
				Session.Options.MPModeIndex = old_mode;
				Session.Options.ScenarioIndex = old_scen;
				Set_Scenario_Info_From_Index(old_scen);
				if (Session.Scenarios[Session.Options.ScenarioIndex]->Is_Random_Map()) {
					delete MultiplayerMapPreview;
					MultiplayerMapPreview = new MapPreviewClass;
					MultiplayerMapPreview->Read_PCX_Preview("RandMap.img");
					if (MultiplayerMapPreview->Get_Preview_Surface() == NULL) {
						Update_Network_Dialog_Preview(window);
					}
					InvalidateRect(window, NULL, FALSE);
				} else {
					Update_Network_Dialog_Preview(window);
				}
				InvalidateRect(window, NULL, FALSE);
			} else {
				Set_Start_Entry_Count(Skirmish_Spot_Limit(RandomMapWaypointCount(Session.Options.ScenarioIndex)));
				Fill_Start_Combos(window);
				Fill_Team_Combos(window);
				Skirmish_Update_Player_Count(window, old_scen, Session.Options.ScenarioIndex);
				if (Set_Scenario_Info_From_Index(Session.Options.ScenarioIndex)) {
					Set_Game_Mode_Item_Text(window, MultiplayerGameMode::Get(Session.Options.MPModeIndex));
					Set_Skirmish_Dialog_Text(window);
					Skirmish_Enable_Team_Combos(NULL);
					if (Session.Scenarios[Session.Options.ScenarioIndex]->Is_Random_Map()) {
						delete MultiplayerMapPreview;
						MultiplayerMapPreview = new MapPreviewClass;
						MultiplayerMapPreview->Read_PCX_Preview("RandMap.img");
						if (MultiplayerMapPreview->Get_Preview_Surface() == NULL) {
							Update_Network_Dialog_Preview(window);
						}
						InvalidateRect(window, NULL, FALSE);
					} else {
						Update_Network_Dialog_Preview(window);
					}
				} else {
					Session.Options.ScenarioIndex = old_scen;
					Session.Options.MPModeIndex = old_mode;
				}
			}
			OwnerDraw::Display_Dialog(window);
			break;
		}

		case IDC_SIDE2: case IDC_SIDE3: case IDC_SIDE5:
		case IDC_SIDE4: case IDC_SIDE6: case IDC_SIDE7: case IDC_SIDE8:
		case IDC_SIDE1:
			Show_Player_Flag(window, Side_Combo_Player(id));
			break;

		case IDC_COLOR2: case IDC_COLOR3: case IDC_COLOR4: case IDC_COLOR5: case IDC_COLOR6: case IDC_COLOR7: case IDC_COLOR8:
		case IDC_COLOR1:
			if (code == CBN_SELCHANGE) {
				Color_Combo_Changed(window, id);
			}
			break;

		case IDC_START1: case IDC_START2: case IDC_START3: case IDC_START4: case IDC_START5: case IDC_START6:
		case IDC_START7: case IDC_START8:
			if (code == CBN_SELCHANGE) {
				Start_Combo_Changed(window, id);
			}
			break;
	}
}

// FUNCTION: GAMEMD 0x006ADC20
void __fastcall Skirmish_Update_Player(HWND dialog, int id)
{
	int slot = AI_Combo_Index(id) + 1;
	int color = Player_Color_Combo_ID(slot);
	int country = Player_Side_Combo_ID(slot);
	int start = Player_Start_Combo_ID(slot);
	int team = Player_Team_Combo_ID(slot);

	Skirmish_Reset_Team_Combos(dialog, slot);

	int sel = SendDlgItemMessage(dialog, id, CB_GETCURSEL, 0, 0);
	int data = SendDlgItemMessage(dialog, id, CB_GETITEMDATA, sel, 0);
	bool enable = (data == SKIRMISH_AI_HARD || data == SKIRMISH_AI_NORMAL || data == SKIRMISH_AI_EASY);
	if (!enable) {
		Select_Color_Combo(dialog, color, LOBBY_RANDOM);
		Select_Side_Combo(dialog, country, LOBBY_RANDOM);
		Select_Start_Combo(dialog, start, LOBBY_RANDOM);
	}

	HWND colorItem = GetDlgItem(dialog, color);
	HWND countryItem = GetDlgItem(dialog, country);
	EnableWindow(colorItem, enable);
	EnableWindow(countryItem, enable);
	if (!Edition::IsRA2()) {
		EnableWindow(GetDlgItem(dialog, start), enable);
		EnableWindow(GetDlgItem(dialog, team), enable);
	}
}

// FUNCTION: GAMEMD 0x006ADDF0
void __fastcall Skirmish_Update_Player_Count(HWND dialog, int from, int to)
{
	int fromCount;
	if (from == -1) {
		fromCount = MAX_PLAYERS;
	} else {
		fromCount = RandomMapWaypointCount(from);
	}
	int toCount = RandomMapWaypointCount(to);
	int delta = toCount - fromCount;

	if (from >= 0 && to >= 0 && from < Session.Scenarios.Count() && to < Session.Scenarios.Count()) {
		bool fromRandom = Session.Scenarios[from]->Is_Random_Map();
		bool toRandom = Session.Scenarios[to]->Is_Random_Map();
		if (fromRandom && toRandom) {
			Skirmish_Hide_Players(dialog, 1);
			Skirmish_Show_Players(dialog, 1, toCount - 1);
		}
	}

	if (delta > 0) {
		Skirmish_Show_Players(dialog, fromCount, delta);
	} else if (delta < 0) {
		Skirmish_Hide_Players(dialog, toCount);
	}

	Skirmish_Reset_Team_Combos(dialog, 0);
}

// FUNCTION: GAMEMD 0x006ADF00
void __fastcall Skirmish_Show_Players(HWND dialog, int first, int count)
{
	int end = first + count;
	for (int i = first; i < end; i++) {
		int id = AI_Combo_ID(i - 1);
		int flag = Player_Control_ID(i);
		int color = Player_Color_Combo_ID(i);
		int side = Player_Side_Combo_ID(i);
		int start = Player_Start_Combo_ID(i);
		int team = Player_Team_Combo_ID(i);
		HWND hId = GetDlgItem(dialog, id);
		HWND hFlag = GetDlgItem(dialog, flag);
		HWND hColor = GetDlgItem(dialog, color);
		HWND hSide = GetDlgItem(dialog, side);
		ShowWindow(hId, SW_SHOW);
		ShowWindow(hFlag, SW_SHOW);
		ShowWindow(hColor, SW_SHOW);
		ShowWindow(hSide, SW_SHOW);
		if (!Edition::IsRA2()) {
			ShowWindow(GetDlgItem(dialog, start), SW_SHOW);
			ShowWindow(GetDlgItem(dialog, team), SW_SHOW);
		}
		Skirmish_Update_Player(dialog, id);
	}
}

// FUNCTION: GAMEMD 0x006AE080
void __fastcall Skirmish_Hide_Players(HWND dialog, int first)
{
	int i;
	for (i = first; i < MAX_PLAYERS; i++) {
		int id = AI_Combo_ID(i - 1);
		int count = SendDlgItemMessage(dialog, id, CB_GETCOUNT, 0, 0);
		for (int k = 0; k < count; k++) {
			if (SendDlgItemMessage(dialog, id, CB_GETITEMDATA, k, 0) == -1) {
				SendDlgItemMessage(dialog, id, CB_SETCURSEL, k, 0);
				break;
			}
		}
		Skirmish_Update_Player(dialog, id);
	}
	for (i = first; i < MAX_PLAYERS; i++) {
		int id = AI_Combo_ID(i - 1);
		int flag = Player_Control_ID(i);
		int side = Player_Side_Combo_ID(i);
		int color = Player_Color_Combo_ID(i);
		int start = Player_Start_Combo_ID(i);
		int team = Player_Team_Combo_ID(i);
		HWND hId = GetDlgItem(dialog, id);
		HWND hFlag = GetDlgItem(dialog, flag);
		HWND hSide = GetDlgItem(dialog, side);
		HWND hColor = GetDlgItem(dialog, color);
		ShowWindow(hId, SW_HIDE);
		ShowWindow(hFlag, SW_HIDE);
		ShowWindow(hSide, SW_HIDE);
		ShowWindow(hColor, SW_HIDE);
		if (!Edition::IsRA2()) {
			ShowWindow(GetDlgItem(dialog, start), SW_HIDE);
			ShowWindow(GetDlgItem(dialog, team), SW_HIDE);
		}
	}
}

class Surface;

BOOL CALLBACK Skirmish_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
void Load_Coop_Game_Setup_Art(void);
void Free_Coop_Game_Setup_Art(void);
void __fastcall Darken_Surface(Surface * surface, bool update);

namespace OwnerDraw { void Display_Dialog(HWND window); }
namespace OwnerDraw {
	HWND __fastcall Begin_Dialog(int resource, DLGPROC proc, int param);
	void __fastcall End_Dialog(HWND window);
	bool Dialog_Message_Handler(void);
}

// Resolve saved indices before creating controls. The last map may have
// disappeared, or the game mode may no longer have any compatible maps.
static bool Select_Skirmish_Map()
{
	auto *mode = MultiplayerGameMode::Get(Session.Skirmish.MPGameMode);
	if (mode && !mode->AreAIPlayersAllowed()) mode = nullptr;
	int index = Session.Skirmish.ScenIndex;
#ifdef RA2_GAME_TESTS
	if (FrameProfile::Enabled && (*FrameProfile::MapName || FrameProfile::Opponents > 1)) {
		index = -1;
		const size_t length = strlen(FrameProfile::MapName);
		for (int i = 0; i < Session.Scenarios.Count(); ++i) {
			auto *map = Session.Scenarios[i];
			if (!map || !mode || !mode->IsMapAllowed(map)) continue;
			const char *name = map->Get_Filename();
			if (length && (!name || _strnicmp(name, FrameProfile::MapName, length) ||
				(name[length] && name[length] != '.'))) continue;
			if (RandomMapWaypointCount(i) <= FrameProfile::Opponents) continue;
			index = i;
			break;
		}
		if (index < 0) {
			DebugString("TEST no such map for %d players: %s\n", FrameProfile::Opponents + 1, FrameProfile::MapName);
			GameTest::Finished = true;
			return false;
		}
	}
#endif
	if (mode && (index < 0 || index >= Session.Scenarios.Count() ||
		!Session.Scenarios[index] || !mode->IsMapAllowed(Session.Scenarios[index]))) {
		index = mode->FirstValidMapIndex();
	}
	if (!mode || index == -1) {
		for (int i = 0; i < Game_Modes().Count(); ++i) {
			auto *candidate = Game_Modes()[i];
			if (!candidate->AreAIPlayersAllowed()) continue;
			index = candidate->FirstValidMapIndex();
			if (index != -1) {
				mode = candidate;
				break;
			}
		}
	}
	if (!mode || index < 0 || index >= Session.Scenarios.Count() || !Session.Scenarios[index]) {
		WWMessageBox().Process(StringTable::LoadString("TXT_UNABLE_READ_SCENARIO", NULL, __FILE__, __LINE__),
			StringTable::LoadString("TXT_OK", NULL, __FILE__, __LINE__), NULL, NULL);
		return false;
	}
	auto *previous = Session.MPGameMode;
	Session.MPGameMode = mode;
	if (!Set_Scenario_Info_From_Index(index)) {
		Session.MPGameMode = previous;
		return false;
	}
	Session.Skirmish.MPGameMode = Session.Options.MPModeIndex = mode->MPModeIndex;
	Session.Skirmish.ScenIndex = Session.Options.ScenarioIndex = index;
	return true;
}

// FUNCTION: GAMEMD 0x006AE2C0
bool Skirmish_Mode_Dialog(void)
{
	int result = -1;

	Rule->Do_HouseTypes(*RuleINI);
	Rule->Do_Sides(*RuleINI);
	for (int i = 0; i < HouseTypes.Count(); i++) {
		HouseTypes[i]->Read_INI(*RuleINI);
	}

	Load_Coop_Game_Setup_Art();
	if (!Select_Skirmish_Map()) {
		Free_Coop_Game_Setup_Art();
		return false;
	}

	HWND dialog = OwnerDraw::Begin_Dialog(IDD_SKIRMISH_GAME, Skirmish_Dialog_Proc, 0);
	if (dialog) {
		SkirmishDialog = dialog;
		SetWindowLong(dialog, DWL_USER, (LONG)&result);
		OwnerDraw::Display_Dialog(dialog);
#ifdef RA2_GAME_TESTS
		if ((GameTest::Finished || GameTest::Skirmish) && !OwnerDraw::Wait_For_Dialog_Text(dialog)) {
			DebugString("TEST skirmish title animation timed out\n");
		}
		if (GameTest::Finished) {
			GameTest::Capture(L"skirmish-returned.png");
			GameTest::Click_Control(IDC_CANCEL);
			if (result != IDC_CANCEL) result = IDC_CANCEL;
		} else if (GameTest::Skirmish) {
			GameTest::Capture(L"lobby-first.png");
			if (FrameProfile::Enabled)
				SendDlgItemMessage(dialog, IDC_GAME_SPEED_SLIDER, TBM_SETPOS, TRUE, FrameProfile::Speed);
			for (int i = 0; i < MAX_PLAYERS - 1; ++i) {
				int id = AI_Combo_ID(i);
				const int difficulty = FrameProfile::Enabled ? 3 : 2;
				SendDlgItemMessage(dialog, id, CB_SETCURSEL, i < FrameProfile::Opponents ? difficulty : 0, 0);
				SendMessage(dialog, WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE), (LPARAM)GetDlgItem(dialog, id));
			}
			OwnerDraw::Dialog_Message_Handler();
			if (GameTest::Opponent) {
				const int country = Player_Side_Combo_ID(1);
				for (int i = 0; i < HouseTypes.Count(); ++i) {
					if (_stricmp(HouseTypes[i]->Name(), GameTest::Opponent)) continue;
					Select_Side_Combo(dialog, country, i);
					SendMessage(dialog, WM_COMMAND, MAKEWPARAM(country, CBN_SELCHANGE),
						(LPARAM)GetDlgItem(dialog, country));
					break;
				}
			}
			GameTest::Capture(L"skirmish.png");
			if (GameTest::Menus) {
				if (GameTest::Check_Sliders(dialog)) DebugString("TEST skirmish sliders correct\n");
				GameTest::Click_Control(IDC_MULTIMAP);
				OwnerDraw::Wait_For_Dialog_Text(dialog);
				GameTest::Capture(L"map-cancel.png");
				GameTest::Click_Control(IDC_MULTIMAP);
				OwnerDraw::Wait_For_Dialog_Text(dialog);
				GameTest::Capture(L"map-accepted.png");
			}
			GameTest::Click_Control(IDC_START_GAME);
			if (result == IDC_START_GAME) {
				if (FrameProfile::Enabled) DebugString("TEST perf started with %d computer(s)\n", Session.Options.AIPlayers);
				else DebugString("TEST skirmish started with one computer\n");
			} else result = IDC_CANCEL;
		}
#endif
		while (result != IDC_START_GAME && result != IDC_CANCEL) {
			if (OwnerDraw::Dialog_Message_Handler() == IDOK) {
				break;
			}
			Title_Screen_Restore(false);
		}
		OwnerDraw::End_Dialog(dialog);
		SkirmishDialog = NULL;
	}

	if (MultiplayerMapPreview != NULL) {
		delete MultiplayerMapPreview;
		MultiplayerMapPreview = NULL;
	}

	Free_Coop_Game_Setup_Art();
	Session.Write_MultiPlayer_Settings();

	// Prepare the shell offscreen. The next dialog presents its own
	// background and title together with the first animation step.
	if (result == IDC_CANCEL) Darken_Surface(NULL, false);
	return result == IDC_START_GAME;
}

namespace OwnerDraw {
	int __fastcall Default_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
}

void __fastcall Skirmish_On_WM_COMMAND(HWND window, int id, LPARAM lparam, int code);
int __fastcall Skirmish_On_WM_INITDIALOG(HWND window, WPARAM wparam, LPARAM lparam);
char Get_Skip_Draw(HWND dialog);
int __fastcall Side_Combo_Player(int id);
int __fastcall Color_Combo_Player(int id);
int __fastcall Start_Combo_Player(int id);
int __fastcall Start_Combo_Data(HWND dialog, int id, int index);
int __fastcall Side_Combo_Data(HWND dialog, int id, int selection);
int __fastcall Color_Combo_Data(HWND dialog, int id, int index);
wchar_t const * __fastcall Start_Combo_Text(int slot);
wchar_t const * __fastcall Side_Name(int side);
wchar_t const * __fastcall Color_Name(int color);

// FUNCTION: GAMEMD 0x006AE3F0
BOOL CALLBACK Skirmish_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	BOOL result = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);
	if (result) {
		return result;
	}

	switch (message) {
		case WM_COMMAND:
			Skirmish_On_WM_COMMAND(window, LOWORD(wparam), lparam, HIWORD(wparam));
			return TRUE;

		case WM_PAINT:
			if (MultiplayerMapPreview) {
				if (!Get_Skip_Draw(GetDlgItem(window, IDC_PREVIEW_FRAME))) {
					MultiplayerMapPreview->Blit_Preview(window);
				}
			}
			ValidateRect(window, NULL);
			return FALSE;

		case OD_SUBCLASSED:
			return Skirmish_On_WM_INITDIALOG(window, wparam, lparam);

		case OD_GETITEMTIPTEXT: {
			TooltipRequest *request = (TooltipRequest *)lparam;
			request->Text = (wchar_t const *)NULL;
			if (request->Window && request->Index != -1) {
				int id = GetDlgCtrlID(request->Window);
				if (id == IDC_SKIRMISH_AI1 || id == IDC_SKIRMISH_AI2 || id == IDC_SKIRMISH_AI3 || id == IDC_SKIRMISH_AI4 || id == IDC_SKIRMISH_AI5 || id == IDC_SKIRMISH_AI6 || id == IDC_SKIRMISH_AI7) {
					int level = request->Index;
					if (level == -1) {
						level = SendDlgItemMessage(window, id, CB_GETCURSEL, 0, 0);
					}
					level = SendDlgItemMessage(window, id, CB_GETITEMDATA, level, 0);
					wchar_t const * text;
					if (level == SKIRMISH_AI_NONE) {
						text = StringTable::LoadString("STT:PlayerNone", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x87);
					} else if (level == SKIRMISH_AI_EASY) {
						text = StringTable::LoadString("STT:PlayerDumbAI", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x89);
					} else if (level == SKIRMISH_AI_NORMAL) {
						text = StringTable::LoadString("STT:PlayerSmartAI", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x8b);
					} else if (level == SKIRMISH_AI_HARD) {
						text = StringTable::LoadString("STT:PlayerGeniusAI", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x8d);
					} else {
						text = NULL;
					}
					request->Text = text;
				} else if (Side_Combo_Player(id) == -1) {
					if (Color_Combo_Player(id) == -1) {
						if (Start_Combo_Player(id) != -1) {
							request->Text = Start_Combo_Text(Start_Combo_Data(window, id, request->Index));
						}
					} else {
						request->Text = Color_Name(Color_Combo_Data(window, id, request->Index));
					}
				} else {
					int side = Side_Combo_Data(window, id, request->Index);
					if (side != -1) {
						request->Text = Side_Name(side);
					}
				}
			}
			return TRUE;
		}
	}
	return FALSE;
}

void Clear_Vector(DynamicVectorClass<NodeNameType *> * vector);
void Fill_Side_Combos(HWND dialog);
void Init_Color_Entries(void);
void __fastcall Fill_Color_Combos(HWND dialog);
void Init_Start_Entries(void);
void __fastcall Fill_Start_Combos(HWND dialog);
void Init_Team_Entries(void);
void __fastcall Fill_Team_Combos(HWND dialog);
void __fastcall Select_Player_Side(HWND dialog, int side);
void Reserve_Skirmish_Color(int slot, int wanted);
void __fastcall Set_Start_Entry_Count(int count);
void __fastcall Set_Game_Mode_Item_Text(HWND dialog, MultiplayerGameMode * mode);
void __fastcall Set_Skirmish_Dialog_Text(HWND dialog);
void Set_Scenario_Preview_Info(void);

// Avoid resizing the native drop list and its scrollbar on every
// CB_ADDSTRING. Only touch player controls while creating the lobby.
// Restore redraw before applying the map's per-slot visibility.
static void Set_Player_Combo_Redraw(HWND dialog, BOOL enable)
{
	for (int i = 0; i < MAX_PLAYERS; ++i) {
		if (i) SendDlgItemMessage(dialog, AI_Combo_ID(i - 1), WM_SETREDRAW, enable, 0);
		SendDlgItemMessage(dialog, Player_Side_Combo_ID(i), WM_SETREDRAW, enable, 0);
		SendDlgItemMessage(dialog, Player_Color_Combo_ID(i), WM_SETREDRAW, enable, 0);
		if (!Edition::IsRA2()) {
			SendDlgItemMessage(dialog, Player_Start_Combo_ID(i), WM_SETREDRAW, enable, 0);
			SendDlgItemMessage(dialog, Player_Team_Combo_ID(i), WM_SETREDRAW, enable, 0);
		}
	}
}

// FUNCTION: GAMEMD 0x006AE6E0
int __fastcall Skirmish_On_WM_INITDIALOG(HWND window, WPARAM wparam, LPARAM lparam)
{
	Session.Options.Reset_AI();

	HWND handle = GetDlgItem(window, IDC_PLAYER_NAME);
	if (handle) {
		SendMessage(handle, EM_LIMITTEXT, MPLAYER_NAME_MAX - 1, 0);
		SendMessage(handle, OD_SETTEXTW, 0, (LPARAM)Narrow_To_Wide(Session.Handle));
		SendMessage(handle, OD_SETASCIIONLY, TRUE, 0);
	}

	Set_Player_Combo_Redraw(window, FALSE);
	for (int slot = 0; slot < MAX_PLAYERS - 1; slot++) {
		HWND combo = GetDlgItem(window, AI_Combo_ID(slot));
		SendMessage(combo, CB_RESETCONTENT, 0, 0);
		int index;
		index = SendMessage(combo, OD_COMBOADDSTRINGW, 0, (LPARAM)StringTable::LoadString("GUI:None", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0x9e));
		SendMessage(combo, CB_SETITEMDATA, index, SKIRMISH_AI_NONE);
		index = SendMessage(combo, OD_COMBOADDSTRINGW, 0, (LPARAM)StringTable::LoadString("GUI:AIEasy", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0xa1));
		SendMessage(combo, CB_SETITEMDATA, index, SKIRMISH_AI_EASY);
		index = SendMessage(combo, OD_COMBOADDSTRINGW, 0, (LPARAM)StringTable::LoadString("GUI:AINormal", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0xa4));
		SendMessage(combo, CB_SETITEMDATA, index, SKIRMISH_AI_NORMAL);
		index = SendMessage(combo, OD_COMBOADDSTRINGW, 0, (LPARAM)StringTable::LoadString("GUI:AIHard", NULL, "D:\\ra2mdpost\\Skirmish.cpp", 0xa7));
		SendMessage(combo, CB_SETITEMDATA, index, SKIRMISH_AI_HARD);
		SendMessage(combo, CB_SETCURSEL, 0, 0);
	}

	MultiplayerGameMode *mode = Session.MPGameMode;
	MultiMission *map = Session.Scenarios[Session.Options.ScenarioIndex];
	// Reserve the occupied colors in player order, then build each list
	// once. Selecting through the interactive handlers here would rebuild
	// all eight lists even when clearing an already empty slot.
	const int spots = RandomMapWaypointCount(Session.Options.ScenarioIndex);
	Fill_Side_Combos(window);
	Select_Player_Side(window, 0);
	Init_Color_Entries();
	Reserve_Skirmish_Color(0, Session.Color2 == LOBBY_RANDOM ? LOBBY_RANDOM : Session.Color);
	Init_Start_Entries();
	Set_Start_Entry_Count(Skirmish_Spot_Limit(spots));
	Fill_Start_Combos(window);
	Init_Team_Entries();
	Fill_Team_Combos(window);

	for (int i = 1; i < ARRAY_SIZE(Session.Skirmish.SlotData); i++) {
		int id = AI_Combo_ID(i - 1);
		int type = i < spots ? Session.Skirmish.SlotData[i][0] : SKIRMISH_SLOT_EMPTY;
		int level;
		if (type == SKIRMISH_SLOT_EMPTY) {
			level = SKIRMISH_AI_NONE;
		} else if (type == SKIRMISH_SLOT_HARD_AI) {
			level = SKIRMISH_AI_HARD;
		} else if (type == SKIRMISH_SLOT_NORMAL_AI) {
			level = SKIRMISH_AI_NORMAL;
		} else if (type == SKIRMISH_SLOT_EASY_AI) {
			level = SKIRMISH_AI_EASY;
		} else {
			level = SKIRMISH_AI_NONE;
		}
		int count = SendDlgItemMessage(window, id, CB_GETCOUNT, 0, 0);
		for (int k = 0; k < count; k++) {
			if (SendDlgItemMessage(window, id, CB_GETITEMDATA, k, 0) == level) {
				SendDlgItemMessage(window, id, CB_SETCURSEL, k, 0);
				break;
			}
		}
		int country = Player_Side_Combo_ID(i);
		int color = Player_Color_Combo_ID(i);
		int start = Player_Start_Combo_ID(i);
		int team = Player_Team_Combo_ID(i);
		if (level == SKIRMISH_AI_NONE) {
			Select_Side_Combo(window, country, LOBBY_RANDOM);
			HWND countryItem = GetDlgItem(window, country);
			HWND colorItem = GetDlgItem(window, color);
			EnableWindow(countryItem, FALSE);
			EnableWindow(colorItem, FALSE);
			if (!Edition::IsRA2()) {
				EnableWindow(GetDlgItem(window, start), FALSE);
				EnableWindow(GetDlgItem(window, team), FALSE);
			}
		} else {
			Select_Side_Combo(window, country, Session.Skirmish.SlotData[i][1]);
			Reserve_Skirmish_Color(i, Session.Skirmish.SlotData[i][2]);
		}
	}

	Fill_Color_Combos(window);
	Set_Player_Combo_Redraw(window, TRUE);
	Skirmish_Update_Player_Count(window, -1, Session.Options.ScenarioIndex);
	mode->ActivateMode();
	Skirmish_Enable_Team_Combos(window);
	Set_Game_Mode_Item_Text(window, mode);
	Set_Skirmish_Dialog_Text(window);
	Clear_Vector(&Session.Players);

	Session.Options.GameSpeed = Session.Skirmish.GameSpeed;
	Session.Options.Credits = Session.Skirmish.Credits;
	Session.Options.UnitCount = Session.Skirmish.UnitCount;

	handle = GetDlgItem(window, IDC_GAME_SPEED_SLIDER);
	if (handle) {
		int speed = (OptionsClass::MAX_SPEED_SETTING - 1) - Session.Options.GameSpeed;
		SendMessage(handle, TBM_SETRANGE, TRUE, MAKELONG(0, OptionsClass::MAX_SPEED_SETTING - 1));
		SendMessage(handle, TBM_SETPOS, TRUE, speed);
	}

	handle = GetDlgItem(window, IDC_SKIRMISH_CREDITS);
	if (handle) {
		SendMessage(handle, TBM_SETRANGE, TRUE, MAKELONG(Rule->MinMoney, Rule->MPMaxMoney));
		SendMessage(handle, TBM_SETPOS, TRUE, Session.Options.Credits);
		SendMessage(handle, OD_SETTRACKSTEP, 0, Rule->MoneyIncrement);
	}

	handle = GetDlgItem(window, IDC_SKIRMISH_UNITCOUNT);
	if (handle) {
		SendMessage(handle, TBM_SETRANGE, TRUE, MAKELONG(Rule->MinUnitCount, Rule->MaxUnitCount));
		SendMessage(handle, TBM_SETPOS, TRUE, Session.Options.UnitCount);
	}

	Session.Options.ShortGame = Session.Skirmish.ShortGame;
	Session.Options.SWAllowed = Session.Skirmish.SuperWeaponsAllowed;
	Session.Options.BuildOffAlly = Session.Skirmish.BuildOffAlly;
	Session.Options.MCVRedeploy = Session.Skirmish.MCVRepacks;
	Session.Options.Goodies = Session.Skirmish.CratesAppear;

	handle = GetDlgItem(window, IDC_SHORT_GAME);
	if (handle) SendMessage(handle, BM_SETCHECK, Session.Options.ShortGame ? BST_CHECKED : BST_UNCHECKED, 0);

	handle = GetDlgItem(window, IDC_SUPER_WEAPONS);
	if (handle) SendMessage(handle, BM_SETCHECK, Session.Options.SWAllowed ? BST_CHECKED : BST_UNCHECKED, 0);

	handle = GetDlgItem(window, IDC_BUILD_OFF_ALLY);
	if (handle) SendMessage(handle, BM_SETCHECK, Session.Options.BuildOffAlly ? BST_CHECKED : BST_UNCHECKED, 0);

	handle = GetDlgItem(window, IDC_MCV_REPACKS);
	if (handle) SendMessage(handle, BM_SETCHECK, Session.Options.MCVRedeploy ? BST_CHECKED : BST_UNCHECKED, 0);

	handle = GetDlgItem(window, IDC_CRATES_APPEAR);
	if (handle) SendMessage(handle, BM_SETCHECK, Session.Options.Goodies ? BST_CHECKED : BST_UNCHECKED, 0);

	if (map->Is_Random_Map()) {
		Set_Scenario_Preview_Info();
		delete MultiplayerMapPreview;
		MultiplayerMapPreview = new MapPreviewClass;
		MultiplayerMapPreview->Read_PCX_Preview("RandMap.img");
		if (MultiplayerMapPreview->Get_Preview_Surface() != NULL) {
			return FALSE;
		}
	}
	Update_Network_Dialog_Preview(window);
	return FALSE;
}
