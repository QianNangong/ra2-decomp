// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
#pragma once

#include "pixel32.h"
#include "frame_profile.h"
#include <windows.h>
#ifdef RA2_LAN_TESTS
#include "game_lan.h"
#endif

namespace OwnerDraw {
bool Text_Revealed(HWND window);
bool Wait_For_Dialog_Text(HWND dialog);
}

namespace GameTest {
inline bool FullMovies, Save, Load, Selected, Soviet, Tutorial, Skirmish, Extended, Logic, Endurance;
inline int Save_Frame() { return Endurance ? 5400 : Extended ? 240 : 30; }
inline int Continue_Frames() { return Endurance ? 1800 : Extended ? 360 : 45; }
inline bool Menus, Focus, Finished, RandomMap, TitleLooped;
inline const char *Opponent;
inline bool DeleteSave, CampaignRun, ReloadAutosaves;
inline int ReadyDialog;
bool Advance_Campaign();
bool Begin_Delete_Test(const char *desktop_name);
void Menu_Event(const char *event, int id = 0, int step = 0);
bool Check_Map_Choice(HWND dialog);
bool Check_Random_Map(HWND dialog);
bool Check_Open_Menu_Focus(HWND dialog);
void Begin_Focus_Check();
void Finish_Focus_Check();
void Begin_Menu_Check();
bool Check_Version_Text(HWND dialog);
bool Begin_Shell_Check();
bool Check_Sliders(HWND dialog);
bool Select_Load_Game(HWND dialog);
bool Post_Click_Control(int id);
bool Click_Control(int id);
bool Validate_Logic();
bool Validate_Models();
bool Validate_Bad_Saves();
void Capture(const wchar_t *file);
inline constexpr char Filename[] = "smoke.sav";
void Start_Random_Trace();
void Trace_Random(const void *generator);
void Snapshot(const char *filename);
bool Validate_IO();
void Present(const Pixel32 *data, int width, int height, int stride);
}
