// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include <math.h>
#include "ccini.h"
#include "ccfile.h"
#include "geometry.h"
#include "house.h"
#include "session.h"
#include "coopcamp.h"
#include "ini_text.h"
#include "saveaux.h"
#include "lobby_edition.h"
#include "houstype.h"
#include "mplayerscore.h"
#include <climits>
#include <cstring>
#include <cctype>

char QPEncodedOutputBuffer[1024];
char QPDecodedOutputBuffer[1024];
char * __fastcall Wide_To_Narrow(wchar_t const * text);
#include "dbgprint.h"
#include "wolopt.h"
void __fastcall SendPublicGameopts(char const * text);
char CampaignIniBuffer[128];

char __fastcall Hex_Digit(int nibble);
void __fastcall Fill_Coop_Score(MPlayerScoreType * stats, bool second);

static inline int HexValue(char c)
{
	if (c <= '9' && c >= '0') {
		return c - '0';
	}
	if (c <= 'f' && c >= 'a') {
		return c - 'a' + 10;
	}
	if (c <= 'F' && c >= 'A') {
		return c - 'A' + 10;
	}
	return 0;
}
// SYNTHETIC: GAMEMD 0x0049B180 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x0049B1B0 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x0049B1D0 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x0049B1F0 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x0049B210 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x0049B230 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x0049B250 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x0049B290 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x0049B2C0 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x0049B2F0 SYMBOL
// _$E41
// SYNTHETIC: GAMEMD 0x0049B320 SYMBOL
// _$E44
// SYNTHETIC: GAMEMD 0x0049B330 SYMBOL
// _$E47
// SYNTHETIC: GAMEMD 0x0049B350 SYMBOL
// _$E50
// SYNTHETIC: GAMEMD 0x0049B370 SYMBOL
// _$E53

// SYNTHETIC: GAMEMD 0x0049B390 SYMBOL
// _$E71
// SYNTHETIC: GAMEMD 0x0049B420 SYMBOL
// _$E69
CoopCampListClass CoopCampaignList;

#include "stringtable.h"
#include "scenario.h"
#include "ccrand.h"
#include "coopmaps.hh"

// FUNCTION: GAMEMD 0x0049B430
char __fastcall Hex_Digit(int nibble)
{
	if (nibble < 0 || nibble > 0xf) {
		return 0;
	}
	if (nibble < 10) {
		return (char)('0' + nibble);
	}
	return (char)('7' + nibble);
}

// FUNCTION: GAMEMD 0x0049B450
int __fastcall Hex_Value(char c)
{
	return HexValue(c);
}

// FUNCTION: GAMEMD 0x0049B490
char * __fastcall Quoted_Printable_Encode(char const * text)
{
	char const * p = text;
	int i = 0;
	for (; *p && i < (int)sizeof(QPEncodedOutputBuffer) - 3; i++, p++) {
		if (!isalnum(static_cast<unsigned char>(*p))) {
			QPEncodedOutputBuffer[i++] = '=';
			int hi = static_cast<unsigned char>(*p) >> 4;
			QPEncodedOutputBuffer[i++] = Hex_Digit(hi);
			QPEncodedOutputBuffer[i] = Hex_Digit(*p & 0xf);
		} else {
			QPEncodedOutputBuffer[i] = *p;
		}
	}
	QPEncodedOutputBuffer[i] = 0;
	return QPEncodedOutputBuffer;
}

// FUNCTION: GAMEMD 0x0049B540
char * __fastcall Quoted_Printable_Decode(char const * text)
{
	char * out = QPDecodedOutputBuffer;
	for (; *text && out < QPDecodedOutputBuffer + sizeof(QPDecodedOutputBuffer) - 1; text++, out++) {
		if (*text == '=') {
			if (!text[1]) {
				break;
			}
			int v = HexValue(text[1]);
			text++;
			*out = (char)v;
			if (text[1]) {
				*out = (char)(*out << 4);
				*out |= HexValue(text[1]);
				text++;
			}
		} else {
			*out = *text;
		}
	}
	*out = 0;
	return QPDecodedOutputBuffer;
}

// FUNCTION: GAMEMD 0x0049B610
CoopCampaignClass * CoopCampaignClass::Init_Empty(void)
{
	Name[0] = 0;
	Map[0] = 0;
	House1 = LOBBY_RANDOM;
	House2 = LOBBY_RANDOM;
	Color1 = LOBBY_RANDOM;
	Color2 = LOBBY_RANDOM;
	Items = NULL;
	CampaignType = -1;
	IsActive = false;
	ItemCount = 0;
	CurrentMap = -1;
	Kills[0] = 0;
	Kills[1] = 0;
	Built[0] = 0;
	Built[1] = 0;
	Lost[0] = 0;
	Lost[1] = 0;
	Time = 0;
	Score[0] = 0;
	Score[1] = 0;
	return this;
}

// FUNCTION: GAMEMD 0x0049B660
CoopCampaignClass * CoopCampaignClass::Init_For_Players(wchar_t const * name, wchar_t const * map)
{
	Set_Players(name, map);
	House1 = LOBBY_RANDOM;
	House2 = LOBBY_RANDOM;
	Color1 = LOBBY_RANDOM;
	Color2 = LOBBY_RANDOM;
	Items = NULL;
	CampaignType = -1;
	CurrentMap = -1;
	IsActive = false;
	ItemCount = 0;
	Kills[0] = 0;
	Kills[1] = 0;
	Built[0] = 0;
	Built[1] = 0;
	Lost[0] = 0;
	Lost[1] = 0;
	Time = 0;
	Score[0] = 0;
	Score[1] = 0;
	return this;
}

// FUNCTION: GAMEMD 0x0049B720
void CoopCampaignClass::Free_Maps(void)
{
	if (Items) {
		for (int i = 0; i < ItemCount; i++) {
			if (Items[i]) {
				delete[] static_cast<char *>(Items[i]);
			}
		}
		delete[] Items;
		Items = nullptr;
		ItemCount = 0;
	}
}

// FUNCTION: GAMEMD 0x0049B760
void CoopCampaignClass::Set_Players(wchar_t const * name, wchar_t const * map)
{
	if (name) {
		strncpy_s(Name, Wide_To_Narrow(name), _TRUNCATE);
	} else {
		Name[0] = 0;
	}
	if (map) {
		strncpy_s(Map, Wide_To_Narrow(map), _TRUNCATE);
	} else {
		Map[0] = 0;
	}
}

// FUNCTION: GAMEMD 0x0049B7E0
void __fastcall Fill_Coop_Score(MPlayerScoreType * stats, bool second)
{
	*stats = {};
	int count = Houses.Count();
	for (int i = 0; i < count; i++) {
		HouseClass * house = Houses[i];
		if (house && house->Class->IsMultiplayPassive != true && house->IsHuman) {
			if (!second) {
				stats->Wins = 0;
				wcsncpy_s(stats->Name, house->UIName, _TRUNCATE);
				stats->Lost[0] = 0;
				stats->Kills[0] = 0;
				stats->Built[0] = 0;
				stats->Score[0] = 0;
				stats->Scheme = house->Scheme;
				if (!house->IsDefeated) {
					stats->Wins++;
				}
				int kills = 0;
				for (int k = 0; k < ARRAY_SIZE(house->UnitsKilled); k++) {
					kills += house->UnitsKilled[k];
				}
				for (int m = 0; m < count; m++) {
					kills += house->BuildingsKilled[m];
				}
				stats->Kills[0] = kills;
				stats->Lost[0] = house->UnitsLost + house->BuildingsLost;
				int built = house->ABQuantity.Total();
				built += house->AUQuantity.Total();
				built += house->AIQuantity.Total();
				built += house->AAQuantity.Total();
				stats->Built[0] = house->UnitsLost + house->BuildingsLost + built;
				if (house->PointTotal > 0) {
					stats->Score[0] += house->PointTotal;
				}
				char const * result = "Winner";
				if (stats->Wins <= 0) {
					result = "Loser";
				}
				char * name = Wide_To_Narrow(stats->Name);
				DebugString("@@@@ %s: %s\n Scheme: %d\n Lost = %d\n Kills = %d\n Built = %d\n Score = %d\n",
					name, result, stats->Scheme, stats->Lost[0], stats->Kills[0], stats->Built[0], stats->Score[0]);
				return;
			}
			second = false;
		}
	}
}

inline void Format_Time(char * buffer, int time)
{
	if (buffer != NULL) {
		if (time / 3600 > 99) time = 100 * 3600 - 1;
		int hours = time / 3600;
		time -= hours * 3600;
		int minutes = time / 60;
		time -= minutes * 60;
		sprintf(buffer, "%02d:%02d:%02d", hours, minutes, time);
	}
}

// FUNCTION: GAMEMD 0x0049B930
bool CoopCampaignClass::Next_Map(void)
{
	if (!IsActive || CurrentMap < 0 || CurrentMap >= ItemCount) return false;
	MPlayerScoreType first;
	MPlayerScoreType second;
	char gameTime[256];
	char totalTime[256];
	DebugString("@@@@ NextMap\n");
	Fill_Coop_Score(&first, false);
	Fill_Coop_Score(&second, true);
	if (!strcmp(Name, Wide_To_Narrow(first.Name))) {
		DebugString("@@@@ %s is local\n", Wide_To_Narrow(first.Name));
		Kills[0] += first.Kills[0];
		Kills[1] += second.Kills[0];
		Built[0] += first.Built[0];
		Built[1] += second.Built[0];
		Lost[0] += first.Lost[0];
		Lost[1] += second.Lost[0];
		Score[0] += first.Score[0];
		Score[1] += second.Score[0];
	} else {
		DebugString("@@@@ Assuming %s is local\n", Wide_To_Narrow(second.Name));
		Kills[1] += first.Kills[0];
		Kills[0] += second.Kills[0];
		Built[1] += first.Built[0];
		Built[0] += second.Built[0];
		Lost[1] += first.Lost[0];
		Lost[0] += second.Lost[0];
		Score[1] += first.Score[0];
		Score[0] += second.Score[0];
	}
	Format_Time(gameTime, Scen->ElapsedTimer / TIMER_SECOND);
	Time += Scen->ElapsedTimer;
	Format_Time(totalTime, Time);
	DebugString("@@@@ Game Time: %s, Total Time: %s\n", gameTime, totalTime);
	CurrentMap++;
	return true;
}

// FUNCTION: GAMEMD 0x0049BC80
bool CoopCampaignClass::Get_Campaign_Type(int * out)
{
	if (!IsActive) {
		return false;
	}
	*out = CampaignType;
	return true;
}

// FUNCTION: GAMEMD 0x0049BCA0
bool CoopCampaignClass::Get_Map_Count(int * out)
{
	if (!IsActive) {
		return false;
	}
	*out = ItemCount;
	return true;
}

// FUNCTION: GAMEMD 0x0049BCC0
bool CoopCampaignClass::Get_Current_Map(int * out)
{
	if (!IsActive) {
		return false;
	}
	*out = CurrentMap;
	return true;
}

// FUNCTION: GAMEMD 0x0049BCE0
bool CoopCampaignClass::Get_Scores(DynamicVectorClass<MPlayerScoreType *> * list, int * out)
{
	if (!IsActive) {
		return false;
	}
	while (list->Count()) {
		operator delete((*list)[0]);
		list->Delete_Index(0);
	}
	MPlayerScoreType * a = (MPlayerScoreType *)operator new(sizeof(MPlayerScoreType));
	Fill_Coop_Score(a, false);
	MPlayerScoreType * b = (MPlayerScoreType *)operator new(sizeof(MPlayerScoreType));
	Fill_Coop_Score(b, true);
	if (strcmp(Name, Wide_To_Narrow(a->Name)) != 0) {
		MPlayerScoreType * t = a;
		a = b;
		b = t;
	}
	for (int i = 0; i < ARRAY_SIZE(Kills); i++) {
		MPlayerScoreType * s = (i == 0) ? a : b;
		s->Kills[0] = Kills[i];
		s->Built[0] = Built[i];
		s->Lost[0] = Lost[i];
		s->Wins = CurrentMap;
		s->Score[0] = Score[i];
		list->Add(s);
	}
	*out = Time;
	return true;
}

int CoopCampEntry::Map_Variant(int stage, const char *name) const
{
	if (!Maps || stage < 0 || stage >= MapCount || !name || !*name) return -1;
	const char *variants = Maps + stage * COOP_STAGE_NAMES_SIZE;
	for (int i = 0; i < COOP_MAPS_PER_STAGE; ++i) {
		const char *base = variants + i * _MAX_PATH;
		const size_t length = strlen(base);
		if (length && !strnicmp(name, base, length) &&
			(!name[length] || !stricmp(name + length, ".MAP"))) return i;
	}
	return -1;
}

namespace {
bool ReadCoopSave(CCINIClass &ini, bool allowMissing = false)
{
	const save::Path path("coopsave.ini");
	if (!path.Available()) {
		const DWORD error = GetLastError();
		return allowMissing && (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND);
	}
	RawFileClass file(path.c_str());
	return file.Open(FileClass::READ) && (file.Size() == 0 ? allowMissing : !!ini.Load(file, false, false));
}

bool WriteCoopSave(CCINIClass &ini)
{
	return save::PublishAuxiliary("coopsave.ini", [&](FileClass &out) {
		return ini.Save(out, false) > 0 || !ini.Section_Count();
	});
}

// An older progress file may have no edition field. In either case, validate
// every stage against the loaded campaign before replacing the current game.
struct CoopProgress {
	int campaign;
	int stage;
	const char *maps[CHAR_MAX];

	bool Read(CCINIClass &ini, const char *section)
	{
		if (!ReadCoopSave(ini)) return false;
		const int edition = save::EditionID();
		if (ini.Get_Int(section, "GameEdition", edition) != edition) return false;
		campaign = ini.Get_Int(section, "CampaignType", -1);
		stage = ini.Get_Int(section, "CurrentMap", 0);
		CoopCampEntry *entry = nullptr;
		if (!CoopCampaignList.Get_Campaign(campaign, &entry) || stage < 0 || stage >= entry->MapCount) return false;
		for (int i = 0; i < entry->MapCount; ++i) {
			char key[32], name[_MAX_PATH];
			sprintf_s(key, "Map%d", i + 1);
			if (!ini.Get_String(section, key, "", name, sizeof(name))) return false;
			const int variant = entry->Map_Variant(i, name);
			if (variant < 0) return false;
			maps[i] = entry->Maps + i * COOP_STAGE_NAMES_SIZE + variant * _MAX_PATH;
		}
		return true;
	}
};
}

// FUNCTION: GAMEMD 0x0049BE40
bool CoopCampaignClass::Clear_Saved_Campaign(void)
{
	if (!Name[0] || !Map[0]) {
		return true;
	}
	char section[3 * (sizeof(Name) + sizeof(Map))];
	CCINIClass ini;
	if (!ReadCoopSave(ini, true)) return false;
	strcpy(section, Quoted_Printable_Encode(Name));
	strcat(section, Quoted_Printable_Encode(Map));

	ini.Clear(section, NULL);
	return WriteCoopSave(ini);
}

// FUNCTION: GAMEMD 0x0049C0D0
bool CoopCampaignClass::Load_Saved_Campaign(void)
{
	if (!Name[0] || !Map[0]) {
		return false;
	}
	char section[3 * (sizeof(Name) + sizeof(Map))];
	strcpy(section, Quoted_Printable_Encode(Name));
	strcat(section, Quoted_Printable_Encode(Map));

	CCINIClass ini;
	CoopProgress progress;
	if (!progress.Read(ini, section)) return false;

	Free_Maps();
	CurrentMap = progress.stage;
	CampaignType = progress.campaign;
	House1 = ini.Get_HousesType(section, "House1", (HousesType)LOBBY_RANDOM);
	Color1 = ini.Get_Int(section, "Color1", LOBBY_RANDOM);
	House2 = ini.Get_HousesType(section, "House2", (HousesType)LOBBY_RANDOM);
	Color2 = ini.Get_Int(section, "Color2", LOBBY_RANDOM);
	Kills[0] = ini.Get_Int(section, "Kills1", 0);
	Kills[1] = ini.Get_Int(section, "Kills2", 0);
	Built[0] = ini.Get_Int(section, "Built1", 0);
	Built[1] = ini.Get_Int(section, "Built2", 0);
	Lost[0] = ini.Get_Int(section, "Lost1", 0);
	Lost[1] = ini.Get_Int(section, "Lost2", 0);
	Score[0] = ini.Get_Int(section, "Score1", 0);
	Score[1] = ini.Get_Int(section, "Score2", 0);
	Time = ini.Get_Int(section, "Time", 0);
	ItemCount = CoopCampaignList.Entries[CampaignType].MapCount;
	Items = new void *[ItemCount];
	for (int n = 0; n < ItemCount; n++) {
		Items[n] = new char[_MAX_PATH];
		strcpy_s(static_cast<char *>(Items[n]), _MAX_PATH, progress.maps[n]);
	}
	IsActive = true;
	return true;
}

// FUNCTION: GAMEMD 0x0049C5A0
bool CoopCampaignClass::Save_Campaign(void)
{
	if (!IsActive || !Name[0] || !Map[0]) return false;
	CoopCampEntry * entry;
	if (!CoopCampaignList.Get_Campaign(CampaignType, &entry)) return false;
	if (!Items || ItemCount <= 0 || ItemCount != entry->MapCount || CurrentMap < 0 || CurrentMap > ItemCount) return false;
	if (ItemCount == CurrentMap) return true;
	for (int i = 0; i < ItemCount; ++i) {
		if (entry->Map_Variant(i, static_cast<const char *>(Items[i])) < 0) return false;
	}
	{
		char section[3 * (sizeof(Name) + sizeof(Map))];
		char key[32];
		CCINIClass ini;
		if (!ReadCoopSave(ini, true)) return false;
		strcpy(section, Quoted_Printable_Encode(Name));
		strcat(section, Quoted_Printable_Encode(Map));

		ini.Clear(section, NULL);

		ini.Put_Int(section, "GameEdition", save::EditionID());
		ini.Put_Int(section, "CurrentMap", CurrentMap);
		ini.Put_Int(section, "CampaignType", CampaignType);
		for (int map = 0; map < entry->MapCount; map++) {
			sprintf(key, "Map%d", map + 1);
			ini.Put_String(section, key, (char const *)Items[map]);
		}
		if (Session.Players.Count()) {
			ini.Put_HousesType(section, "House1", (HousesType)Session.Players[0]->Get_Country());
			ini.Put_Int(section, "Color1", Session.Players[0]->Get_Color());
		}
		for (int player = 1; player < Session.Players.Count(); player++) {
			if (Session.Options.AISlots.Countries[player] == -1) {
				ini.Put_HousesType(section, "House2", (HousesType)Session.Players[player]->Get_Country());
				ini.Put_Int(section, "Color2", Session.Players[player]->Get_Color());
				break;
			}
		}
		ini.Put_Int(section, "Time", Time);
		ini.Put_Int(section, "Kills1", Kills[0]);
		ini.Put_Int(section, "Kills2", Kills[1]);
		ini.Put_Int(section, "Built1", Built[0]);
		ini.Put_Int(section, "Built2", Built[1]);
		ini.Put_Int(section, "Lost1", Lost[0]);
		ini.Put_Int(section, "Lost2", Lost[1]);
		ini.Put_Int(section, "Score1", Score[0]);
		ini.Put_Int(section, "Score2", Score[1]);
		if (!WriteCoopSave(ini)) return false;
	}
	IsActive = true;
	return true;
}

// FUNCTION: GAMEMD 0x0049CAF0
bool CoopCampaignClass::Load_Campaign(int index)
{
	if (!CoopCampaignList.Loaded) CoopCampaignList.Load_Campaign_List();
	if (index < 0 || index >= CoopCampaignList.EntryCount) return false;
	CoopCampEntry * entry = &CoopCampaignList.Entries[index];
	if (entry->MapCount <= 0) return false;
	IsActive = true;
	Kills[0] = 0;
	Kills[1] = 0;
	Built[0] = 0;
	Built[1] = 0;
	Score[0] = 0;
	Score[1] = 0;
	Lost[0] = 0;
	Lost[1] = 0;
	Time = 0;

	if (CampaignType != index || !Items || ItemCount != entry->MapCount) {
		Free_Maps();
		Items = NULL;
		ItemCount = 0;
		Items = new void *[entry->MapCount];
		for (int i = 0; i < entry->MapCount; i++) {
			int choice = Random_Pick(0, COOP_MAPS_PER_STAGE - 1);
			Items[i] = new char[_MAX_PATH]{};
			strncpy((char *)Items[i], entry->Maps + (i * COOP_MAPS_PER_STAGE + choice) * _MAX_PATH, _MAX_PATH - 1);
		}
		ItemCount = entry->MapCount;
	}
	CurrentMap = 0;
	CampaignType = index;
	return true;
}

// FUNCTION: GAMEMD 0x0049CC50
bool CoopCampaignClass::Add_Score(int index, int time, MPlayerScoreType first, MPlayerScoreType second)
{
	if (index >= 0 && index < ItemCount) {
		Kills[0] += first.Kills[0];
		Kills[1] += second.Kills[0];
		Built[0] += first.Built[0];
		Built[1] += second.Built[0];
		Lost[0] += first.Lost[0];
		Lost[1] += second.Lost[0];
		Score[0] += first.Score[0];
		Score[1] += second.Score[0];
		Time = time;
		CurrentMap = index;
		return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x0049CCF0
bool CoopCampaignClass::Set_Campaign_Info(int index, DynamicVectorClass<int> picks, char const * map, char const * name)
{
	if (!CoopCampaignList.Loaded) CoopCampaignList.Load_Campaign_List();
	if (index >= 0 && index < CoopCampaignList.EntryCount) {
		CoopCampEntry * entry = &CoopCampaignList.Entries[index];
		if (entry->MapCount <= 0 || entry->MapCount != picks.Count()) return false;
		for (int i = 0; i < picks.Count(); ++i) {
			if (picks[i] < 0 || picks[i] >= COOP_MAPS_PER_STAGE) return false;
		}
		CurrentMap = -1;
		Kills[0] = 0;
		Kills[1] = 0;
		Built[0] = 0;
		Built[1] = 0;
		Lost[0] = 0;
		Lost[1] = 0;
		Score[0] = 0;
		Score[1] = 0;
		Time = 0;
		CampaignType = index;
		IsActive = true;
		Free_Maps();
		Items = NULL;
		ItemCount = 0;
		Items = new void *[picks.Count()];
		for (int i = 0; i < picks.Count(); i++) {
			Items[i] = new char[_MAX_PATH]{};
			strncpy((char *)Items[i], entry->Maps + (i * COOP_MAPS_PER_STAGE + picks[i]) * _MAX_PATH, _MAX_PATH - 1);
		}
		ItemCount = picks.Count();
		CurrentMap = 0;
		strncpy_s(Name, name ? Quoted_Printable_Decode(name) : "", _TRUNCATE);
		strncpy_s(Map, map ? Quoted_Printable_Decode(map) : "", _TRUNCATE);
		DebugString("@@@@ SetCampaignInfo saw campaign_type %d\n", CampaignType);
		return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x0049D070
bool CoopCampaignClass::Get_Map(void ** out, int index)
{
	*out = nullptr;
	if (index == -1) index = CurrentMap;
	if (!IsActive || !Items || index < 0 || index >= ItemCount || !Items[index] ||
		!*static_cast<const char *>(Items[index])) return false;
	*out = Items[index];
	return true;
}

// FUNCTION: GAMEMD 0x0049D0C0
bool CoopCampaignClass::Get_Player1(int * house, int * color)
{
	if (IsActive) {
		*house = House1;
		*color = Color1;
		return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x0049D0F0
bool CoopCampaignClass::Get_Player2(int * house, int * color)
{
	if (IsActive) {
		*house = House2;
		*color = Color2;
		return true;
	}
	return false;
}

// FUNCTION: GAMEMD 0x0049D120
bool CoopCampaignClass::Has_Saved_Campaign(char *currentMap)
{
	if (!Name[0] || !Map[0]) {
		return false;
	}
	char section[3 * (sizeof(Name) + sizeof(Map))];
	CCINIClass ini;
	strcpy(section, Quoted_Printable_Encode(Name));
	strcat(section, Quoted_Printable_Encode(Map));
	CoopProgress progress;
	if (!progress.Read(ini, section)) return false;
	if (currentMap) strcpy_s(currentMap, _MAX_PATH, progress.maps[progress.stage]);
	return true;
}

// FUNCTION: GAMEMD 0x0049D680
bool CoopCampaignClass::Send_Campaign_Options(void)
{
	if (!IsActive) {
		return false;
	}
	CoopCampEntry * entry;
	if (!CoopCampaignList.Get_Campaign(CampaignType, &entry)) {
		return false;
	}
	if (!Items || ItemCount != entry->MapCount || CurrentMap < 0 || CurrentMap >= ItemCount) return false;
	std::string line;
	IniText::Append(line, "C0,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", CampaignType, CurrentMap, Time, Kills[0], Built[0], Lost[0], Score[0], Kills[1], Built[1], Lost[1], Score[1]);
	for (int k = 0; k < ItemCount; k++) {
		const int found = entry->Map_Variant(k, static_cast<const char *>(Items[k]));
		if (found < 0) return false;
		IniText::Append(line, ",%d", found);
	}
	line += ",-1,";
	line += Quoted_Printable_Encode(Name);
	line += ',';
	line += Quoted_Printable_Encode(Map);
	if (line.size() >= sizeof(Session.GPacket.Options.Buf)) return false;
	DebugString("@@@@ Sending campaign game option string: %s\n", line.c_str());
	SendPublicGameopts(line.c_str());
	DebugString("@@@@ Sent\n");
	return true;
}

// FUNCTION: GAMEMD 0x0049D9F0
int __fastcall Coop_House_From_Name(char const * name)
{
	if (name && strcmpi(name, "<random>") == 0) {
		return LOBBY_RANDOM;
	}
	if (name) {
		for (int i = 0; i < HouseTypes.Count(); i++) {
			HouseTypeClass * type = HouseTypes[i];
			if (strcmpi(type->Full_Name(), name) == 0 || strcmpi(type->Name(), name) == 0) {
				return i;
			}
		}
	}
	return -1;
}

// FUNCTION: GAMEMD 0x0049DA60
CoopCampListClass::CoopCampListClass(void) : Entries(nullptr), EntryCount(0), Loaded(false)
{
}

// Room for a mission title and its terminator.
#define COOP_TITLE_SIZE	129

static CoopCampNameList *Campaign_Countries(CCINIClass &ini, const char *section, const char *field, int stage)
{
	// 1.006 has one roster for a whole campaign. Present it to the
	// shared lobby as the same roster for each stage.
	char key[48];
	if (Edition::IsRA2()) strcpy_s(key, field);
	else sprintf_s(key, "%s%d", field, stage);
	Wstring value;
	ini.Get_String(section, key, "", value);
	auto *list = new CoopCampNameList;
	IniText::Tokens countries(value.get());
	while (char *country = countries.Next()) {
		char *copy = new char[strlen(country) + 1];
		strcpy(copy, country);
		list->Add(copy);
	}
	return list;
}

// FUNCTION: GAMEMD 0x0049DB00
void CoopCampListClass::Load_Campaign_List(void)
{
	if (Loaded) return;
	CCFileClass file(Edition::Select("CoopCamp.ini", "CoopCampMD.ini"));
	if (!file.Is_Available() || !Ini.Load(file, false, false)) return;
	EntryCount = Ini.Entry_Count("Campaigns");
	Entries = EntryCount ? new CoopCampEntry[EntryCount]{} : nullptr;
	for (int i = 0; i < EntryCount; ++i) {
		CoopCampEntry &entry = Entries[i];
		entry.Index = i;
		entry.Title = new wchar_t[COOP_TITLE_SIZE]{};
		char section[128];
		if (!Ini.Get_String("Campaigns", Ini.Get_Entry("Campaigns", i), "", section, sizeof(section))) continue;
		const int maps = Ini.Get_Int(section, "NumberOfCampaignMaps", 0);
		if (maps <= 0 || maps > CHAR_MAX) continue;
		if (Ini.Get_String(section, "CampaignName", "", CampaignIniBuffer, sizeof(CampaignIniBuffer))) {
			const wchar_t *title = StringTable::LoadString(CampaignIniBuffer, NULL, __FILE__, __LINE__);
			wcsncpy_s(entry.Title, COOP_TITLE_SIZE, title, _TRUNCATE);
		}
		if (!Edition::IsRA2()) {
			Ini.Get_String(section, "CampaignLoadScreen", "", entry.LoadScreenName);
			Ini.Get_String(section, "CampaignLoadScreenPallet", "", entry.LoadScreenPalette);
		}
		Ini.Get_String(section, "CampaignAI", "Easy", CampaignIniBuffer, sizeof(CampaignIniBuffer));
		entry.AIName = new char[strlen(CampaignIniBuffer) + 1];
		strcpy(entry.AIName, CampaignIniBuffer);
		entry.MapCount = static_cast<char>(maps);
		entry.Maps = new char[maps * COOP_STAGE_NAMES_SIZE]{};
		for (int stage = 0; stage < maps; ++stage) {
			char key[48];
			sprintf_s(key, "Map%d", stage + 1);
			Wstring value;
			Ini.Get_String(section, key, "", value);
			IniText::Tokens variants(value.get());
			char *names = entry.Maps + stage * COOP_STAGE_NAMES_SIZE;
			for (int j = 0; j < COOP_MAPS_PER_STAGE; ++j) {
				const char *name = variants.Next();
				if (name || j > 0) {
					strncpy_s(names + j * _MAX_PATH, _MAX_PATH, name ? name : names, _TRUNCATE);
				}
			}
			entry.Players.Add(Campaign_Countries(Ini, section, "CampaignPlayer", stage + 1));
			entry.Enemies.Add(Campaign_Countries(Ini, section, "CampaignEnemy", stage + 1));
		}
	}
	Loaded = true;
}

// FUNCTION: GAMEMD 0x0049E3B0
bool CoopCampListClass::Get_Campaign(int index, CoopCampEntry ** out)
{
	if (!Loaded) {
		Load_Campaign_List();
	}
	if (index >= 0 && index < EntryCount) {
		*out = &Entries[index];
		return true;
	}
	*out = NULL;
	return false;
}

// FUNCTION: GAMEMD 0x0049E400
bool CoopCampListClass::Find_Campaign_By_Map(char const * name, CoopCampEntry ** out)
{
	if (!Loaded) {
		Load_Campaign_List();
	}
	for (int i = 0; i < EntryCount; i++) {
		for (int k = 0; k < Entries[i].MapCount; k++) {
			if (Entries[i].Map_Variant(k, name) >= 0) {
				*out = &Entries[i];
				return true;
			}
		}
	}
	*out = nullptr;
	return false;
}

// FUNCTION: GAMEMD 0x0049E4F0
bool CoopCampListClass::Get_Count(int * count)
{
	if (!Loaded) {
		Load_Campaign_List();
	}
	*count = EntryCount;
	return Loaded;
}

// FUNCTION: GAMEMD 0x0049E510
CoopCampListClass::~CoopCampListClass(void)
{
	if (Entries) {
		for (int i = 0; i < EntryCount; i++) {
			delete[] Entries[i].Title;
			delete[] Entries[i].AIName;
			delete[] Entries[i].Maps;
			for (int a = 0; a < Entries[i].Enemies.Count(); a++) {
				for (int b = 0; b < Entries[i].Enemies[a]->Count(); b++) {
					delete[] (*Entries[i].Enemies[a])[b];
				}
				Entries[i].Enemies[a]->Clear();
				delete Entries[i].Enemies[a];
			}
			Entries[i].Enemies.Clear();
			for (int c = 0; c < Entries[i].Players.Count(); c++) {
				for (int d = 0; d < Entries[i].Players[c]->Count(); d++) {
					delete[] (*Entries[i].Players[c])[d];
				}
				Entries[i].Players[c]->Clear();
				delete Entries[i].Players[c];
			}
			Entries[i].Players.Clear();
		}
		delete[] Entries;
		Entries = NULL;
		Loaded = false;
	}
}

// FUNCTION: GAMEMD 0x0049E740
bool CoopCampListClass::Copy_Description_Names(DynamicVectorClass<wchar_t *> * list)
{
	if (!Loaded) {
		Load_Campaign_List();
	}
	if (Loaded) {
		list->Resize(EntryCount, NULL);
		for (int i = 0; i < EntryCount; i++) {
			(*list)[i] = new wchar_t[COOP_TITLE_SIZE];
			if ((*list)[i]) {
				wcscpy((*list)[i], Entries[i].Title);
			}
		}
		return true;
	}
	return false;
}

// SYNTHETIC: GAMEMD 0x0049E7C0
// ??_ECoopCampEntry@@QAEPAXI@Z

// TEMPLATE: GAMEMD 0x0049E8E0
// ??0?$List@PAUINISection@INIClass@@@@QAE@XZ

// TEMPLATE: GAMEMD 0x0049E950
// ?Clear@?$DynamicVectorClass@PAD@@UAEXXZ
// TEMPLATE: GAMEMD 0x0049E980
// ?ID@?$DynamicVectorClass@PAD@@UAEHPBQAD@Z
// TEMPLATE: GAMEMD 0x0049E9A0
// ?GetItem@?$VectorClass@PAD@@UBEPADH@Z
// TEMPLATE: GAMEMD 0x0049E9B0
// ?Clear@?$DynamicVectorClass@PAV?$DynamicVectorClass@PAD@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x0049E9E0
// ?ID@?$DynamicVectorClass@PAV?$DynamicVectorClass@PAD@@@@UAEHPBQAV?$DynamicVectorClass@PAD@@@Z
// TEMPLATE: GAMEMD 0x0049EA00
// ?GetItem@?$VectorClass@PAV?$DynamicVectorClass@PAD@@@@UBEPAV?$DynamicVectorClass@PAD@@H@Z
// TEMPLATE: GAMEMD 0x0049EA10
// ??0?$IndexClass@HPAUINISection@INIClass@@@@QAE@XZ
// TEMPLATE: GAMEMD 0x0049EA30
// ??8?$VectorClass@PAD@@UBE_NABV0@@Z
// TEMPLATE: GAMEMD 0x0049EA70
// ?Resize@?$DynamicVectorClass@PAD@@UAE_NHPBQAD@Z
// TEMPLATE: GAMEMD 0x0049EB20
// ?ID@?$DynamicVectorClass@PAD@@UAEHABQAD@Z
// TEMPLATE: GAMEMD 0x0049EB50
// ??8?$VectorClass@PAV?$DynamicVectorClass@PAD@@@@UBE_NABV0@@Z
// TEMPLATE: GAMEMD 0x0049EB90
// ?Resize@?$VectorClass@PAV?$DynamicVectorClass@PAD@@@@UAE_NHPBQAV?$DynamicVectorClass@PAD@@@Z
// TEMPLATE: GAMEMD 0x0049EC40
// ?Clear@?$VectorClass@PAV?$DynamicVectorClass@PAD@@@@UAEXXZ
// TEMPLATE: GAMEMD 0x0049EC70
// ?ID@?$VectorClass@PAV?$DynamicVectorClass@PAD@@@@UAEHABQAV?$DynamicVectorClass@PAD@@@Z
// TEMPLATE: GAMEMD 0x0049ECB0
// ?ID@?$VectorClass@PAV?$DynamicVectorClass@PAD@@@@UAEHPBQAV?$DynamicVectorClass@PAD@@@Z
// TEMPLATE: GAMEMD 0x0049ECD0
// ??0?$DynamicVectorClass@PAV?$DynamicVectorClass@PAD@@@@QAE@IPBQAV?$DynamicVectorClass@PAD@@@Z
// TEMPLATE: GAMEMD 0x0049ED30
// ?Resize@?$DynamicVectorClass@PAV?$DynamicVectorClass@PAD@@@@UAE_NHPBQAV?$DynamicVectorClass@PAD@@@Z
// TEMPLATE: GAMEMD 0x0049EDE0
// ?ID@?$DynamicVectorClass@PAV?$DynamicVectorClass@PAD@@@@UAEHABQAV?$DynamicVectorClass@PAD@@@Z
// SYNTHETIC: GAMEMD 0x0049EE10
// ??_G?$DynamicVectorClass@PAD@@UAEPAXI@Z
// TEMPLATE: GAMEMD 0x0049EE60
// ?Resize@?$VectorClass@PAD@@UAE_NHPBQAD@Z
// TEMPLATE: GAMEMD 0x0049EF10
// ?Clear@?$VectorClass@PAD@@UAEXXZ
// TEMPLATE: GAMEMD 0x0049EF40
// ?ID@?$VectorClass@PAD@@UAEHABQAD@Z
// TEMPLATE: GAMEMD 0x0049EF80
// ?ID@?$VectorClass@PAD@@UAEHPBQAD@Z
// SYNTHETIC: GAMEMD 0x0049EFA0
// ??_G?$VectorClass@PAD@@UAEPAXI@Z
// SYNTHETIC: GAMEMD 0x0049EFF0
// ??_G?$VectorClass@PAV?$DynamicVectorClass@PAD@@@@UAEPAXI@Z
// SYNTHETIC: GAMEMD 0x0049F040
// ??_G?$DynamicVectorClass@PAV?$DynamicVectorClass@PAD@@@@UAEPAXI@Z
// TEMPLATE: GAMEMD 0x0049F090
// ??0?$VectorClass@PAV?$DynamicVectorClass@PAD@@@@QAE@HPBQAV?$DynamicVectorClass@PAD@@@Z
