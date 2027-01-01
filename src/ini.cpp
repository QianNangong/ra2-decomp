// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).

#include "always.h"
#include "rule_math.h"
#include "widewstring.h"
#include "ini.h"
#include "b64pipe.h"
#include "b64straw.h"
#include "cstraw.h"
#include "pk.h"
#include "rect.h"
#undef LoadString
#include "stringtable.h"
#include "trim.h"
#include "xpipe.h"
#include "wstring.h"
#include "xstraw.h"
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// SYNTHETIC: GAMEMD 0x005256D0 SYMBOL
// _$E7

// FUNCTION: GAMEMD 0x00526A30
int INIClass::Entry_Count(Wstring const & section) const
{
	return(Entry_Count(section.text()));
}

// FUNCTION: GAMEMD 0x00526D90
Wstring INIClass::Get_Entry(Wstring const & section, int index) const
{
	return Wstring(Get_Entry(section.text(), index));
}

// FUNCTION: GAMEMD 0x00526E80
bool INIClass::Put_UUBlock(char const * section, void const * block, int len)
{
	if (section == NULL || block == NULL || len < 1) return(false);

	Clear(section);

	BufferStraw straw(block, len);
	Base64Straw bstraw(Base64Straw::ENCODE);
	bstraw.Get_From(straw);

	int counter = 1;

	for (;;) {
		char buffer[71];
		char sbuffer[32];

		int length = bstraw.Get(buffer, sizeof(buffer)-1);
		buffer[length] = '\0';
		if (length == 0) break;

		sprintf(sbuffer, "%d", counter);
		Put_String(section, sbuffer, buffer);
		counter++;
	}
	return(true);
}

// FUNCTION: GAMEMD 0x00526FB0
int INIClass::Get_UUBlock(char const * section, void * block, int len) const
{
	if (section == NULL) return(0);

	Base64Pipe b64pipe(Base64Pipe::DECODE);
	BufferPipe bpipe(block, len);

	b64pipe.Put_To(&bpipe);

	int total = 0;
	int counter = Entry_Count(section);
	for (int index = 0; index < counter; index++) {
		const std::string bytes = Get_Value(section, Get_Entry(section, index), "=");
		total += b64pipe.Put(bytes.data(), static_cast<int>(bytes.size()));
	}
	total += b64pipe.End();
	return(total);
}

// FUNCTION: GAMEMD 0x005275C0
bool INIClass::Put_Int(char const * section, char const * entry, int number, int format)
{
	char buffer[MAX_LINE_LENGTH];

	switch (format) {
		default:
		case 0:
			sprintf(buffer, "%d", number);
			break;

		case 1:
			sprintf(buffer, "%Xh", number);
			break;

		case 2:
			sprintf(buffer, "$%X", number);
			break;
	}
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x00527640
bool INIClass::Put_Int(Wstring const & section, Wstring const & entry, int number, int format)
{
	char buffer[MAX_LINE_LENGTH];
	char * entrystr = entry.text();
	char * sectionstr = section.text();

	switch (format) {
		default:
		case 0:
			sprintf(buffer, "%d", number);
			break;

		case 1:
			sprintf(buffer, "%Xh", number);
			break;

		case 2:
			sprintf(buffer, "$%X", number);
			break;
	}
	return(Put_String(sectionstr, entrystr, buffer));
}

int INIClass::Get_Gameplay_Int(char const *section, char const *entry, int defvalue) const
{
	const auto *found = section && entry ? Find_Entry(section, entry) : nullptr;
	const char *text = found ? found->Value : nullptr;
	if (!text || !*text) return defvalue;
	const char last = text[strlen(text) - 1];
	if (*text == '$' || last == 'h' || last == 'H') return Get_Int(section, entry, defvalue);
	return RuleMath::Decimal(text);
}

// FUNCTION: GAMEMD 0x005276D0
int INIClass::Get_Int(char const * section, char const * entry, int defvalue) const
{
	if (section == NULL || entry == NULL) return(defvalue);

	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr != NULL && entryptr->Value != NULL && *entryptr->Value) {
		if (*entryptr->Value == '$') {
			sscanf(entryptr->Value, "$%x", &defvalue);
		} else {
			if (tolower(entryptr->Value[strlen(entryptr->Value)-1]) == 'h') {
				sscanf(entryptr->Value, "%xh", &defvalue);
			} else {
				defvalue = atoi(entryptr->Value);
			}
		}
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x005278F0
int INIClass::Get_Int(Wstring const & section, Wstring const & entry, int defvalue) const
{
	return(Get_Int(section.text(), entry.text(), defvalue));
}

// FUNCTION: GAMEMD 0x00527920
CLSID const INIClass::Get_CLSID(char const * section, char const * entry, CLSID defvalue) const
{
	char buffer[128];

	if (Get_String(section, entry, "", buffer, sizeof(buffer))) {
		wchar_t olestr[128];
		MultiByteToWideChar(CP_ACP, MB_PRECOMPOSED, buffer, -1, olestr, sizeof(olestr) / sizeof(olestr[0]));
		CLSID clsid;
		if (SUCCEEDED(CLSIDFromString(olestr, &clsid))) {
			return(clsid);
		}
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x00527B90
bool INIClass::Put_CLSID(char const * section, char const * entry, CLSID const & value)
{
	char buffer[128];
	LPOLESTR olestr = NULL;

	StringFromCLSID(value, &olestr);
	if (WideCharToMultiByte(CP_ACP, 0, olestr, -1, buffer, sizeof(buffer), NULL, NULL) == 0) {
		GetLastError();
	}
	SysFreeString(olestr);
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x00527C10
bool INIClass::Put_Rect(char const * section, char const * entry, Rect const & value)
{
	char buffer[64];

	sprintf(buffer, "%d,%d,%d,%d", value.X, value.Y, value.Width, value.Height);
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x00527C60
bool INIClass::Put_Rect(Wstring const & section, Wstring const & entry, Rect const & value)
{
	char buffer[64];
	char * entrystr = entry.text();
	char * sectionstr = section.text();

	sprintf(buffer, "%d,%d,%d,%d", value.X, value.Y, value.Width, value.Height);
	return(Put_String(sectionstr, entrystr, buffer));
}

// FUNCTION: GAMEMD 0x00527CC0
Rect const INIClass::Get_Rect(char const * section, char const * entry, Rect const & defvalue) const
{
	char buffer[64];

	if (Get_String(section, entry, "0,0,0,0", buffer, sizeof(buffer))) {
		Rect retval = defvalue;
		sscanf(buffer, "%d,%d,%d,%d", &retval.X, &retval.Y, &retval.Width, &retval.Height);
		return(retval);
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x00527F20
Rect const INIClass::Get_Rect(Wstring const & section, Wstring const & entry, Rect const & defvalue) const
{
	return(Get_Rect(section.text(), entry.text(), defvalue));
}

// FUNCTION: GAMEMD 0x00528170
bool INIClass::Put_Hex(char const * section, char const * entry, int number)
{
	char buffer[MAX_LINE_LENGTH];

	sprintf(buffer, "%X", number);
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x005281C0
bool INIClass::Put_Hex(Wstring const & section, Wstring const & entry, int number)
{
	char buffer[MAX_LINE_LENGTH];
	char * entrystr = entry.text();
	char * sectionstr = section.text();

	sprintf(buffer, "%X", number);
	return(Put_String(sectionstr, entrystr, buffer));
}

// FUNCTION: GAMEMD 0x00528220
int INIClass::Get_Hex(char const * section, char const * entry, int defvalue) const
{
	if (section == NULL || entry == NULL) return(defvalue);

	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr != NULL && entryptr->Value != NULL) {
		sscanf(entryptr->Value, "%x", &defvalue);
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x005283D0
double INIClass::Get_Float(char const * section, char const * entry, double defvalue) const
{
	if (section == NULL || entry == NULL) return(defvalue);

	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr != NULL && entryptr->Value != NULL) {
		float val;
		if (sscanf(entryptr->Value, "%f", &val) != 1) return defvalue;
		defvalue = val;
		if (strchr(entryptr->Value, '%%') != NULL) {
			defvalue /= 100.0;
		}
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x005285B0
bool INIClass::Put_Float(char const * section, char const * entry, double number)
{
	char buffer[MAX_LINE_LENGTH];

	sprintf(buffer, "%f", (float)number);
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x00528600
bool INIClass::Put_Float(Wstring const & section, Wstring const & entry, double number)
{
	char buffer[MAX_LINE_LENGTH];
	char * entrystr = entry.text();
	char * sectionstr = section.text();

	sprintf(buffer, "%f", (double)(float)number);
	return(Put_String(sectionstr, entrystr, buffer));
}

// FUNCTION: GAMEMD 0x005289E0
bool INIClass::Put_String(Wstring const & section, Wstring const & entry, Wstring const & string)
{
	return(Put_String(section.text(), entry.text(), string.text()));
}

// FUNCTION: GAMEMD 0x00528C00
int INIClass::Get_String(Wstring const & section, Wstring const & entry, Wstring const & defvalue, Wstring & result) const
{
	const auto value = Get_Value(section.text(), entry.text(), defvalue.text());
	result = value.c_str();
	return static_cast<int>(value.size());
}

// FUNCTION: GAMEMD 0x00528ED0
bool INIClass::Put_UnicodeString(Wstring const & section, Wstring const & entry, WideWstring const & string)
{
	return(Put_UnicodeString(section.text(), entry.text(), string.text()));
}

// FUNCTION: GAMEMD 0x00529160
int INIClass::ReadStringtableEntry(char const * section, char const * entry, wchar_t * buffer, int size) const
{
	return ReadStringtableEntry(section, entry, buffer, "", size);
}

// FUNCTION: GAMEMD 0x00529350
int INIClass::ReadStringtableEntry(char const * section, char const * entry, wchar_t * buffer, char const * deflabel, int size) const
{
	if (!buffer || size <= 0) return 0;
	auto label = Get_Value(section, entry);
	const char *name = label.empty() && deflabel ? deflabel : label.c_str();
	const wchar_t *text = StringTable::LoadString(name, NULL, __FILE__, __LINE__);
	const size_t length = text ? wcsnlen(text, size - 1) : 0;
	if (length) memmove(buffer, text, length * sizeof(wchar_t));
	buffer[length] = L'\0';
	return static_cast<int>(length);
}

// FUNCTION: GAMEMD 0x00529560
bool INIClass::Put_Bool(char const * section, char const * entry, bool value)
{
	if (value) {
		return(Put_String(section, entry, "yes"));
	} else {
		return(Put_String(section, entry, "no"));
	}
}

// FUNCTION: GAMEMD 0x005295A0
bool INIClass::Put_Bool(Wstring const & section, Wstring const & entry, bool value)
{
	char * entrystr = entry.text();
	char * sectionstr = section.text();

	if (value) {
		return(Put_String(sectionstr, entrystr, "yes"));
	} else {
		return(Put_String(sectionstr, entrystr, "no"));
	}
}

// FUNCTION: GAMEMD 0x005295F0
bool INIClass::Get_Bool(char const * section, char const * entry, bool defvalue) const
{
	if (section == NULL || entry == NULL) return(defvalue);

	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr != NULL && entryptr->Value != NULL) {
		switch (toupper(*entryptr->Value)) {
			case 'Y':
			case 'T':
			case '1':
				return(true);

			case 'N':
			case 'F':
			case '0':
				return(false);
		}
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x005297E0
bool INIClass::Put_Point(char const * section, char const * entry, TPoint2D<int> const & value)
{
	char buffer[54];
	sprintf(buffer, "%d,%d", value.X, value.Y);
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x00529820
bool INIClass::Put_Point(Wstring const & section, Wstring const & entry, TPoint2D<int> const & value)
{
	char buffer[54];
	char * entrystr = entry.text();
	char * sectionstr = section.text();

	sprintf(buffer, "%d,%d", value.X, value.Y);
	return(Put_String(sectionstr, entrystr, buffer));
}

// FUNCTION: GAMEMD 0x00529880
TPoint2D<int> const INIClass::Get_Point(char const * section, char const * entry, TPoint2D<int> const & defvalue) const
{
	char buffer[64];
	if (Get_String(section, entry, "", buffer, sizeof(buffer))) {
		int x,y;
		sscanf(buffer, "%d,%d", &x, &y);
		return(TPoint2D<int>(x, y));
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x00529A30
TPoint2D<int> const INIClass::Get_Point(Wstring const & section, Wstring const & entry, TPoint2D<int> const & defvalue) const
{
	return(Get_Point(section.text(), entry.text(), defvalue));
}

// FUNCTION: GAMEMD 0x00529BF0
bool INIClass::Put_Point(char const * section, char const * entry, TPoint3D<int> const & value)
{
	char buffer[54];
	sprintf(buffer, "%d,%d,%d", value.X, value.Y, value.Z);
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x00529C40
bool INIClass::Put_Point(Wstring const & section, Wstring const & entry, TPoint3D<int> const & value)
{
	char buffer[54];
	char * entrystr = entry.text();
	char * sectionstr = section.text();

	sprintf(buffer, "%d,%d,%d", value.X, value.Y, value.Z);
	return(Put_String(sectionstr, entrystr, buffer));
}

// FUNCTION: GAMEMD 0x00529CA0
TPoint3D<int> const INIClass::Get_Point(char const * section, char const * entry, TPoint3D<int> const & defvalue) const
{
	char buffer[64];
	if (Get_String(section, entry, "", buffer, sizeof(buffer))) {
		int x,y,z;
		sscanf(buffer, "%d,%d,%d", &x, &y, &z);
		return(TPoint3D<int>(x, y, z));
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x00529E70
TPoint3D<int> const INIClass::Get_Point(Wstring const & section, Wstring const & entry, TPoint3D<int> const & defvalue) const
{
	return(Get_Point(section.text(), entry.text(), defvalue));
}

// FUNCTION: GAMEMD 0x0052A040
bool INIClass::Put_Point(char const * section, char const * entry, TPoint3D<float> const & value)
{
	char buffer[54];
	sprintf(buffer, "%f,%f,%f", (float)value.X, (float)value.Y, (float)value.Z);
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x0052A0A0
bool INIClass::Put_Point(Wstring const & section, Wstring const & entry, TPoint3D<float> const & value)
{
	char buffer[54];
	char * entrystr = entry.text();
	char * sectionstr = section.text();

	sprintf(buffer, "%f,%f,%f", (float)value.X, (float)value.Y, (float)value.Z);
	return(Put_String(sectionstr, entrystr, buffer));
}

// FUNCTION: GAMEMD 0x0052A110
TPoint3D<float> const INIClass::Get_Point(char const * section, char const * entry, TPoint3D<float> const & defvalue) const
{
	char buffer[64];
	if (Get_String(section, entry, "", buffer, sizeof(buffer))) {
		float x,y,z;
		sscanf(buffer, "%f,%f,%f", &x, &y, &z);
		return(TPoint3D<float>(x, y, z));
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x0052A2F0
TPoint3D<float> const INIClass::Get_Point(Wstring const & section, Wstring const & entry, TPoint3D<float> const & defvalue) const
{
	return(Get_Point(section.text(), entry.text(), defvalue));
}

// FUNCTION: GAMEMD 0x0052A610
bool INIClass::Put_PKey(PKey const & key)
{
	char buffer[MAX_LINE_LENGTH];

	int len = key.Encode_Modulus(buffer);
	Put_UUBlock("PublicKey", buffer, len);

	len = key.Encode_Exponent(buffer);
	Put_UUBlock("PrivateKey", buffer, len);
	return(true);
}

// FUNCTION: GAMEMD 0x0052A670
PKey INIClass::Get_PKey(bool fast) const
{
	PKey key;
	char buffer[MAX_LINE_LENGTH];

	if (fast) {
		BigInt exp = PKey::Fast_Exponent();
		exp.DEREncode((unsigned char *)buffer);
		key.Decode_Exponent(buffer);
	} else {
		Get_UUBlock("PrivateKey", buffer, sizeof(buffer));
		key.Decode_Exponent(buffer);
	}

	Get_UUBlock("PublicKey", buffer, sizeof(buffer));
	key.Decode_Modulus(buffer);

	return(key);
}

// FUNCTION: GAMEMD 0x0052A760
int INIClass::Get_Time(char const * section, char const * entry, int defvalue) const
{
	if (section == NULL || entry == NULL) return(defvalue);
	INIEntry * entptr = Find_Entry(section, entry);
	if (entptr != NULL && entptr->Value != NULL) {
		int hours = 0;
		int minutes = 0;
		int seconds = 0;
		sscanf(entptr->Value, "%02d:%02d:%02d", &hours, &minutes, &seconds);
		return(((hours * 60 + minutes) * 60 + seconds) * 60);
	}
	return(defvalue);
}

// FUNCTION: GAMEMD 0x0052A940
bool INIClass::Put_Time(char const * section, char const * entry, int value)
{
	char buffer[32];
	int seconds = value / 60;
	int minutes = seconds / 60;
	int hours = minutes / 60;
	sprintf(buffer, "%02d:%02d:%02d", hours, minutes - hours * 60, seconds - minutes * 60);
	return(Put_String(section, entry, buffer));
}

// FUNCTION: GAMEMD 0x0052ACE0
// GenericList::GenericList

// SYNTHETIC: GAMEMD 0x0052AD50
// ??_GINIEntry@INIClass@@UAEPAXI@Z

// SYNTHETIC: GAMEMD 0x0052AE00
// ??_GINISection@INIClass@@UAEPAXI@Z

// SYNTHETIC: GAMEMD 0x0052AE20
// ??_G?$Node@PAUINISection@INIClass@@@@UAEPAXI@Z

// SYNTHETIC: GAMEMD 0x0052AE70
// ??_GCacheStraw@@UAEPAXI@Z

// SYNTHETIC: GAMEMD 0x0052AEA0
// ??_GBase64Straw@@UAEPAXI@Z

// FUNCTION: GAMEMD 0x0052AEC0
// CRCEngine::CRCEngine

// SYNTHETIC: GAMEMD 0x0052AEE0
// ??_GBase64Pipe@@UAEPAXI@Z

// FUNCTION: GAMEMD 0x0052AF00
// INIClass::INIEntry::INIEntry

// TEMPLATE: GAMEMD 0x0052AF50
// ??0?$List@PAUINIEntry@INIClass@@@@QAE@XZ

// SYNTHETIC: GAMEMD 0x0052AFC0
// ??_G?$List@PAUINIEntry@INIClass@@@@UAEPAXI@Z

// TEMPLATE: GAMEMD 0x0052B080
// ??0?$IndexClass@HPAUINIEntry@INIClass@@@@QAE@XZ

// TEMPLATE: GAMEMD 0x0052B0A0
// ?Add_Index@?$IndexClass@HPAUINIEntry@INIClass@@@@QAE_NABHABQAUINIEntry@INIClass@@@Z

// TEMPLATE: GAMEMD 0x0052B170
// ?Is_Present@?$IndexClass@HPAUINIEntry@INIClass@@@@QBE_NABH@Z

// TEMPLATE: GAMEMD 0x0052B210
// ??A?$IndexClass@HPAUINIEntry@INIClass@@@@QBEABQAUINIEntry@INIClass@@ABH@Z

// TEMPLATE: GAMEMD 0x0052B2B0
// ?Remove_Index@?$IndexClass@HPAUINISection@INIClass@@@@QAE_NABH@Z

// TEMPLATE: GAMEMD 0x0052B390
// ?Is_Present@?$IndexClass@HPAUINISection@INIClass@@@@QBE_NABH@Z

// TEMPLATE: GAMEMD 0x0052B430
// ??A?$IndexClass@HPAUINISection@INIClass@@@@QBEABQAUINISection@INIClass@@ABH@Z

// TEMPLATE: GAMEMD 0x0052B4D0
// ?Is_Archive_Same@?$IndexClass@HPAUINIEntry@INIClass@@@@ABE_NABH@Z

// TEMPLATE: GAMEMD 0x0052B4F0
// ?Search_For_Node@?$IndexClass@HPAUINIEntry@INIClass@@@@ABEPBUNodeElement@1@ABH@Z

// TEMPLATE: GAMEMD 0x0052B570
// ?Increase_Table_Size@?$IndexClass@HPAUINISection@INIClass@@@@AAE_NH@Z

// TEMPLATE: GAMEMD 0x0052B600
// ?Is_Archive_Same@?$IndexClass@HPAUINISection@INIClass@@@@ABE_NABH@Z

// TEMPLATE: GAMEMD 0x0052B620
// ?Search_For_Node@?$IndexClass@HPAUINISection@INIClass@@@@ABEPBUNodeElement@1@ABH@Z

// TEMPLATE: GAMEMD 0x0052B6A0
// ?search_compfunc@?$IndexClass@HPAUINIEntry@INIClass@@@@CAHPBX0@Z

// TEMPLATE: GAMEMD 0x0052B6D0
// ?Binary_Search@@YIPAUNodeElement@?$IndexClass@HPAUINIEntry@INIClass@@@@PAU12@HABU12@@Z

// TEMPLATE: GAMEMD 0x0052B720
// ?search_compfunc@?$IndexClass@HPAUINISection@INIClass@@@@CAHPBX0@Z

// TEMPLATE: GAMEMD 0x0052B750
// ?Binary_Search@@YIPAUNodeElement@?$IndexClass@HPAUINISection@INIClass@@@@PAU12@HABU12@@Z
