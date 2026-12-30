// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "savever.h"
#include "saveload.h"
#include "dbgprint.h"
#include <comdef.h>
#include <cstring>
#include <cwchar>

// FUNCTION: GAMEMD 0x00680FF0
SaveVersionInfo::SaveVersionInfo(void)
{
	InternalVersion = 0;
	Version = 0;
	CampaignNumber = -1;
	ScenarioNumber = 0;
	GameType = 0;
	ScenarioDescription[0] = 0;
	PlayerHouse[0] = 0;
	UnknownString[0] = 0;
	PlayerName[0] = 0;
	ExecutableName[0] = 0;
	StartTime.dwLowDateTime = 0;
	StartTime.dwHighDateTime = 0;
	PlayTime.dwLowDateTime = 0;
	PlayTime.dwHighDateTime = 0;
	LastSaveTime.dwLowDateTime = 0;
	LastSaveTime.dwHighDateTime = 0;
}

// FUNCTION: GAMEMD 0x00681060
void SaveVersionInfo::Set_Version(int num)
{
	Version = num;
}

// FUNCTION: GAMEMD 0x00681070
int SaveVersionInfo::Get_Version(void)
{
	return Version;
}

// FUNCTION: GAMEMD 0x00681080
void SaveVersionInfo::Set_Internal_Version(int num)
{
	InternalVersion = num;
}

// FUNCTION: GAMEMD 0x00681090
int SaveVersionInfo::Get_Internal_Version(void)
{
	return InternalVersion;
}

// FUNCTION: GAMEMD 0x006810A0
void SaveVersionInfo::Set_Scenario_Description(const wchar_t * desc)
{
	ScenarioDescription[ARRAY_SIZE(ScenarioDescription) - 1] = 0;
	wcsncpy(ScenarioDescription, desc, ARRAY_SIZE(ScenarioDescription) - 1);
}

// FUNCTION: GAMEMD 0x006810C0
const wchar_t * SaveVersionInfo::Get_Scenario_Description(void)
{
	return ScenarioDescription;
}

// FUNCTION: GAMEMD 0x006810D0
void SaveVersionInfo::Set_Player_House(const wchar_t * name)
{
	PlayerHouse[ARRAY_SIZE(PlayerHouse) - 1] = 0;
	wcsncpy(PlayerHouse, name ? name : L"", ARRAY_SIZE(PlayerHouse) - 1);
}

// FUNCTION: GAMEMD 0x00681100
const wchar_t * SaveVersionInfo::Get_Player_House(void)
{
	return PlayerHouse;
}

// FUNCTION: GAMEMD 0x00681110
void SaveVersionInfo::Set_Campaign_Number(int num)
{
	CampaignNumber = num;
}

// FUNCTION: GAMEMD 0x00681120
int SaveVersionInfo::Get_Campaign_Number(void)
{
	return CampaignNumber;
}

// FUNCTION: GAMEMD 0x00681130
void SaveVersionInfo::Set_Scenario_Number(int num)
{
	ScenarioNumber = num;
}

// FUNCTION: GAMEMD 0x00681140
int SaveVersionInfo::Get_Scenario_Number(void)
{
	return ScenarioNumber;
}

// FUNCTION: GAMEMD 0x00681150
void SaveVersionInfo::Set_Unknown_String(const char * name)
{
	UnknownString[ARRAY_SIZE(UnknownString) - 1] = 0;
	strncpy(UnknownString, name, ARRAY_SIZE(UnknownString) - 1);
}

// FUNCTION: GAMEMD 0x00681180
const char * SaveVersionInfo::Get_Unknown_String(void)
{
	return UnknownString;
}

// FUNCTION: GAMEMD 0x00681190
void SaveVersionInfo::Set_Player_Name(const char * name)
{
	PlayerName[ARRAY_SIZE(PlayerName) - 1] = 0;
	strncpy(PlayerName, name, ARRAY_SIZE(PlayerName) - 1);
}

// FUNCTION: GAMEMD 0x006811B0
const char * SaveVersionInfo::Get_Player_Name(void)
{
	return PlayerName;
}

// FUNCTION: GAMEMD 0x006811C0
void SaveVersionInfo::Set_Executable_Name(const char * name)
{
	ExecutableName[ARRAY_SIZE(ExecutableName) - 1] = 0;
	strncpy(ExecutableName, name, ARRAY_SIZE(ExecutableName) - 1);
}

// FUNCTION: GAMEMD 0x006811F0
const char * SaveVersionInfo::Get_Executable_Name(void)
{
	return ExecutableName;
}

// FUNCTION: GAMEMD 0x00681200
void SaveVersionInfo::Set_Start_Time(FILETIME &time)
{
	StartTime = time;
}

// FUNCTION: GAMEMD 0x00681220
FILETIME SaveVersionInfo::Get_Start_Time(void)
{
	return StartTime;
}

// FUNCTION: GAMEMD 0x00681240
void SaveVersionInfo::Set_Play_Time(FILETIME &time)
{
	PlayTime = time;
}

// FUNCTION: GAMEMD 0x00681260
FILETIME SaveVersionInfo::Get_Play_Time(void)
{
	return PlayTime;
}

// FUNCTION: GAMEMD 0x00681280
void SaveVersionInfo::Set_Last_Time(FILETIME &time)
{
	LastSaveTime = time;
}

// FUNCTION: GAMEMD 0x006812a0
FILETIME SaveVersionInfo::Get_Last_Time(void)
{
	return LastSaveTime;
}

// FUNCTION: GAMEMD 0x006812C0
void SaveVersionInfo::Set_Game_Type(int id)
{
	GameType = id;
}

// FUNCTION: GAMEMD 0x006812D0
int SaveVersionInfo::Get_Game_Type(void)
{
	return GameType;
}
