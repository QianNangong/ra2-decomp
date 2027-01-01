// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "geometry.h"
#include "rect.h"
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <wchar.h>
#include <windows.h>
#undef LoadString
#include "csf_reader.h"
#include "stringtable.h"
#include <vector>

namespace {
CsfText::Table strings;
std::map<std::string, std::wstring> missing;
std::string loadedName;
}

int StrOption = 0;
int JabberOption = 0;

// SYNTHETIC: GAMEMD 0x00734430 SYMBOL
// _$E2
// SYNTHETIC: GAMEMD 0x00734460 SYMBOL
// _$E5
// SYNTHETIC: GAMEMD 0x00734480 SYMBOL
// _$E8
// SYNTHETIC: GAMEMD 0x007344A0 SYMBOL
// _$E11
// SYNTHETIC: GAMEMD 0x007344C0 SYMBOL
// _$E14
// SYNTHETIC: GAMEMD 0x007344E0 SYMBOL
// _$E17
// SYNTHETIC: GAMEMD 0x00734500 SYMBOL
// _$E20
// SYNTHETIC: GAMEMD 0x00734540 SYMBOL
// _$E23
// SYNTHETIC: GAMEMD 0x00734570 SYMBOL
// _$E26
// SYNTHETIC: GAMEMD 0x007345A0 SYMBOL
// _$E29
// SYNTHETIC: GAMEMD 0x007345D0 SYMBOL
// _$E32
// SYNTHETIC: GAMEMD 0x007345E0 SYMBOL
// _$E35
// SYNTHETIC: GAMEMD 0x00734600 SYMBOL
// _$E38
// SYNTHETIC: GAMEMD 0x00734620 SYMBOL
// _$E41

CSFLanguage Languages[] = {
	{CSF_US, "US", "us", "e"},
	{CSF_UK, "UK", "uk", "e"},
	{CSF_GERMAN, "German", "ge", "g"},
	{CSF_FRENCH, "French", "fr", "f"},
	{CSF_SPANISH, "Spanish", "sp", "s"},
	{CSF_ITALIAN, "Italian", "it", "i"},
	{CSF_JAPANESE, "Japanese", "ja", "j"},
	{CSF_JABBERWOCKIE, "Jabberwockie", "jb", "e"},
	{CSF_KOREAN, "Korean", "ko", "k"},
	{CSF_CHINESE, "Chinese", "ch", "c"},
	{CSF_UNKNOWN, "Unknown", NULL, NULL},
};

// FUNCTION: GAMEMD 0x00734640
static CSFLanguage const *GetLanguage(CSFLanguages language)
{
	for (CSFLanguage const * entry = Languages; entry->Index != CSF_UNKNOWN; entry++) {
		if (entry->Index == language) {
			return entry;
		}
	}
	return NULL;
}

// FUNCTION: GAMEMD 0x00734670
static char const *GetLanguageName(CSFLanguages language)
{
	CSFLanguage const * entry = GetLanguage(language);
	if (entry) {
		return entry->Name;
	}
	return "unknown";
}

#include "ccfile.h"
#include "session.h"
#include "mapgen.h"

#include "dbgprint.h"

// FUNCTION: GAMEMD 0x007346A0
int __fastcall StringTable::LoadFile(char const * filename)
{
	if (strings.LabelCount) return 1;
	if (!filename || !*filename) return 0;

	std::string original(filename);
	std::string name(original);
	const size_t ext = name.find_last_of('.');
	const size_t dir = name.find_last_of("/\\");
	if (ext != std::string::npos && (dir == std::string::npos || ext > dir)) name.resize(ext);
	name += ".csf";

	CCFileClass file(name.c_str());
	if (!file.Is_Available(true) || !file.Open()) return 0;
	const int length = file.Size();
	if (length < static_cast<int>(sizeof(CSFHeader))) return 0;

	// One read avoids repeated small reads from MIX archives. Publish only
	// a complete table so a failed load may be retried.
	std::vector<char> bytes(length);
	if (file.Read(bytes.data(), length) != length) return 0;
	file.Close();
	if (!CsfText::Reader(bytes.data(), bytes.size()).Parse(strings)) return 0;
	loadedName = std::move(original);
	DebugString("Language: %s\n", GetLanguageName(strings.Language));
	Session.Load_Call_Wait_Strings();
	RandomMapGen.SeedData.Reload_Description();
	return 1;
}

// FUNCTION: GAMEMD 0x00734D30
void StringTable::Unload(void)
{
	strings = CsfText::Table{};
	missing.clear();
}

// FUNCTION: GAMEMD 0x00734E30
int __fastcall Is_Narrow_Text(wchar_t const * text)
{
	while (*text) {
		if (*text++ > 0xFF) {
			return 0;
		}
	}
	return 1;
}

// FUNCTION: GAMEMD 0x00734E60
wchar_t const * StringTable::LoadString(char const * label, char ** extra, char const * file, int line)
{
	if (extra) *extra = nullptr;
	if (!strings.LabelCount) return L"***FATAL*** String Manager failed to initialize properly";
	if (!label) label = "";
	auto found = strings.Values.find(label);
	if (found != strings.Values.end()) {
		if (extra && !found->second.Extra.empty()) *extra = found->second.Extra.data();
		return found->second.Text.c_str();
	}

	auto &message = missing[label];
	if (message.empty()) {
		message = L"MISSING:'";
		for (const unsigned char *p = reinterpret_cast<const unsigned char *>(label); *p; ++p) {
			message += *p;
		}
		message += L'\'';
		DebugString("***NO_STRING*** '%.128s' -> file:%.128s line:%d\n", label, file ? file : "", line);
	}
	return message.c_str();
}

// FUNCTION: GAMEMD 0x00734F20
int Is_Language_English(void)
{
	char const * letter = Languages[strings.Language].Letter;
	if (!letter) {
		return 1;
	}
	return stricmp(letter, "e") == 0;
}

// FUNCTION: GAMEMD 0x00734F50
void __fastcall Set_Jabber_Option(int value)
{
	if (JabberOption != value) {
		StringTable::Unload();
		JabberOption = value;
		StringTable::LoadFile(loadedName.c_str());
	}
}

// FUNCTION: GAMEMD 0x00734F80
void __fastcall Set_Str_Option(int value)
{
	if (StrOption != value) {
		StringTable::Unload();
		StrOption = value;
		StringTable::LoadFile(loadedName.c_str());
	}
}

// FUNCTION: GAMEMD 0x00734FB0
int Get_Jabber_Option(void)
{
	return JabberOption;
}

// FUNCTION: GAMEMD 0x00734FC0
int Get_Str_Option(void)
{
	return StrOption;
}

// FUNCTION: GAMEMD 0x00734FD0
int Is_String_Table_Loaded(void)
{
	return strings.LabelCount != 0;
}

// FUNCTION: GAMEMD 0x00734FE0
int __fastcall Wide_Message_Box(HWND window, wchar_t const * text, wchar_t const * caption, UINT type)
{
	return MessageBoxW(window, text, caption, type);
}

// FUNCTION: GAMEMD 0x00735060
void __fastcall Char_To_Wide(wchar_t * dest, char const * src, int max)
{
	if (!dest || max == 0) return;
	if (!src) {
		*dest = 0;
		return;
	}
	while (*src && (max == -1 || max > 1)) {
		*dest++ = (unsigned char)*src++;
		if (max != -1) {
			max--;
		}
	}
	*dest = 0;
}

// FUNCTION: GAMEMD 0x00735090
void __fastcall WideToCharString(char * dest, wchar_t const * src, int max)
{
	if (!dest || max == 0) return;
	if (!src) {
		*dest = 0;
		return;
	}
	while (*src && (max == -1 || max > 1)) {
		*dest++ = (char)*src++;
		if (max != -1) {
			max--;
		}
	}
	*dest = 0;
}

char WideToNarrowTextBuffers[8][0x400];
wchar_t NarrowToWideTextBuffers[8][0x400];
int NarrowIndex = 0;
int WideIndex = 0;

// FUNCTION: GAMEMD 0x007350C0
char * __fastcall Wide_To_Narrow(wchar_t const * text)
{
	if (!text) {
		return NULL;
	}
	char * buffer = WideToNarrowTextBuffers[NarrowIndex];
	WideToCharString(buffer, text, sizeof(WideToNarrowTextBuffers[0]));
	buffer[sizeof(WideToNarrowTextBuffers[0]) - 1] = 0;
	NarrowIndex = (NarrowIndex + 1) & (ARRAY_SIZE(WideToNarrowTextBuffers) - 1);
	return buffer;
}

// FUNCTION: GAMEMD 0x00735120
wchar_t * __fastcall Narrow_To_Wide(char const * text)
{
	if (!text) {
		return NULL;
	}
	wchar_t * buffer = NarrowToWideTextBuffers[WideIndex];
	Char_To_Wide(buffer, text, ARRAY_SIZE(NarrowToWideTextBuffers[0]));
	buffer[ARRAY_SIZE(NarrowToWideTextBuffers[0]) - 1] = 0;
	WideIndex = (WideIndex + 1) & (ARRAY_SIZE(NarrowToWideTextBuffers) - 1);
	return buffer;
}
